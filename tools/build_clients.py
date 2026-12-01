#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Local client matrix. No Git mutations, version changes, signing accounts or publication."""
from pathlib import Path
import argparse
import datetime
import hashlib
import json
import os
import platform
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))
from release_common import included, private_file

TARGETS = ('macos', 'windows', 'amiga', 'linux-aarch64', 'linux-x86_64', 'tvos-simulator', 'tvos-device')
SOURCE_DIRS = {'src', 'data', 'tools', 'scripts', 'docs', 'packaging', 'third_party', 'cmake', 'tests', 'examples'}
SOURCE_FILES = {'CMakeLists.txt', 'LICENSE', 'README.md', 'CHANGELOG.md', 'CREDITS.md', 'THIRD-PARTY-NOTICES.md', 'server.cfg.example', 'ARCHIVE-README.md'}


def sha(path):
    h = hashlib.sha256()
    with Path(path).open('rb') as f:
        for chunk in iter(lambda: f.read(1048576), b''):
            h.update(chunk)
    return h.hexdigest()


def run(args, *, cwd=ROOT, env=None, log=None):
    if log:
        with Path(log).open('a') as output:
            output.write('$ ' + shlex.join(map(str, args)) + '\n'); output.flush()
            subprocess.run(list(map(str, args)), cwd=cwd, env=env, stdout=output, stderr=subprocess.STDOUT, check=True)
        return ''
    return subprocess.check_output(list(map(str, args)), cwd=cwd, env=env, text=True).strip()


def snapshot(source, destination):
    """Only source/assets; never ship local credentials or mutable game state to a VM."""
    inventory = {}
    for current, dirs, files in os.walk(source):
        base = Path(current)
        dirs[:] = [d for d in dirs if (base != source or d in SOURCE_DIRS) and included((base / d).relative_to(source).as_posix() + '/')]
        for directory in dirs:
            if (base / directory).is_symlink():
                raise ValueError('Symlinked source directory: ' + str(base / directory))
        for name in files:
            p = base / name; rel = p.relative_to(source)
            if (base == source and name not in SOURCE_FILES) or not included(rel.as_posix()) or private_file(rel.as_posix()):
                continue
            if p.is_symlink():
                raise ValueError('Symlinked source file: ' + str(p))
            before = sha(p); out = destination / rel; out.parent.mkdir(parents=True, exist_ok=True); shutil.copy2(p, out)
            if sha(out) != before or sha(p) != before:
                raise ValueError('Source changed while snapshotting: ' + str(rel))
            inventory[rel.as_posix()] = before
    (destination.parent / 'source-snapshot.json').write_text(json.dumps(inventory, indent=2) + '\n')
    return hashlib.sha256(json.dumps(inventory, sort_keys=True).encode()).hexdigest()


def plan(targets, tools, vm):
    result = []
    for target in targets:
        if target == 'macos': command = ['sh', 'tools/package_macos.sh']
        elif target == 'windows': command = ['sh', 'tools/package_windows.sh', '--msi']
        elif target == 'amiga': command = ['sh', 'tools/package_amiga.sh']
        elif target.startswith('tvos-'): command = ['sh', 'tools/package_tvos.sh', target[5:]]
        else: command = ['sh', 'tools/build_clients_linux.sh', target[6:]]
        result.append({'target': target, 'command': command, 'runner': 'Lima:' + vm if target.startswith('linux-') and platform.system() != 'Linux' else 'host'})
    return result


def manifest_tree(path):
    return {p.relative_to(path).as_posix(): ('link:' + os.readlink(p) if p.is_symlink() else sha(p)) for p in path.rglob('*') if p.is_file() or p.is_symlink()}


def install(files, bundles, root, backup):
    """Preflight the complete matrix, then replace files/bundles with rollback."""
    root = root.absolute()
    def check_case(path):
        for candidate in (path, *path.parents):
            if candidate.parent.is_dir():
                for existing in candidate.parent.iterdir():
                    if existing.name.casefold()==candidate.name.casefold() and existing.name!=candidate.name:
                        raise ValueError('Case collision: ' + str(existing) + ' / ' + candidate.name)
            if candidate==root: break
    items, apps = [], []
    for source, rel in files:
        dest = root / rel
        check_case(dest)
        for parent in (dest, *dest.parents):
            if parent.is_symlink(): raise ValueError('Linked build destination: ' + str(parent))
            if parent == root: break
        if dest.exists() and not dest.is_file(): raise ValueError('File/drawer collision: ' + str(dest))
        for parent in dest.parents:
            if parent.exists() and not parent.is_dir(): raise ValueError('File/drawer collision: ' + str(parent))
            if parent == root: break
        items.append((Path(source), dest, sha(dest) if dest.exists() else None))
    for source, rel in bundles:
        dest = root / rel
        check_case(dest)
        for parent in (dest, *dest.parents):
            if parent.is_symlink(): raise ValueError('Linked app destination: ' + str(parent))
            if parent == root: break
        if dest.exists() and not dest.is_dir(): raise ValueError('App/file collision: ' + str(dest))
        apps.append((Path(source), dest, manifest_tree(dest) if dest.exists() else None))
    destinations = [str(d).casefold() for _, d, _ in items + apps]
    if len(set(destinations)) != len(destinations): raise ValueError('Case-colliding outputs')
    backup.mkdir(parents=True, exist_ok=False); backup.chmod(0o700)
    changed = []
    def copy_file(src, dst):
        dst.parent.mkdir(parents=True, exist_ok=True)
        fd, name = tempfile.mkstemp(prefix='.openfp-', dir=dst.parent); os.close(fd)
        try: shutil.copy2(src, name); os.replace(name, dst)
        finally:
            if os.path.exists(name): os.unlink(name)
    try:
        for source, dest, previous in items:
            if (sha(dest) if dest.exists() else None) != previous: raise ValueError('Build destination changed: ' + str(dest))
            old = backup / dest.relative_to(root)
            if previous is not None: old.parent.mkdir(parents=True, exist_ok=True); shutil.copy2(dest, old)
            changed.append((dest, old, previous is not None, False))
            copy_file(source, dest)
            if sha(source) != sha(dest): raise ValueError('Installed checksum mismatch')
        for source, dest, previous in apps:
            if (manifest_tree(dest) if dest.exists() else None) != previous: raise ValueError('Application changed while building')
            dest.parent.mkdir(parents=True, exist_ok=True)
            temp = Path(tempfile.mkdtemp(prefix='.openfp-app-', dir=dest.parent)) / dest.name
            try:
                shutil.copytree(source, temp, symlinks=True)
                if manifest_tree(temp) != manifest_tree(source): raise ValueError('Application copy mismatch')
                old = backup / dest.relative_to(root); old.parent.mkdir(parents=True, exist_ok=True)
                if previous is not None: os.rename(dest, old)
                changed.append((dest, old, previous is not None, True)); os.replace(temp, dest)
            finally: shutil.rmtree(temp.parent, ignore_errors=True)
        (backup / 'installed.json').write_text(json.dumps({'files': [str(d) for _, d, _ in items], 'apps': [str(d) for _, d, _ in apps]}, indent=2) + '\n')
    except BaseException:
        for dest, old, had, app in reversed(changed):
            if app:
                if dest.exists(): shutil.rmtree(dest)
                if had: os.rename(old, dest)
            elif had: copy_file(old, dest)
            elif dest.exists(): dest.unlink()
        raise


def outputs(work, targets, builds):
    files, bundles = [], []
    def tree(source, rel):
        for p in source.rglob('*'):
            if p.is_file(): files.append((p, Path(rel) / p.relative_to(source)))
    for target in targets:
        ready = work / target / 'ready'; packages = work / target / 'packages'
        if target == 'macos': bundles.append((ready / 'OpenFirePower.app', Path('OpenFirePower/macOS/OpenFirePower.app')))
        elif target.startswith('tvos-'):
            bundles.append((ready / 'OpenFirePower.app', Path('OpenFirePower/tvOS') / target[5:] / 'OpenFirePower.app'))
        elif target == 'amiga':
            tree(ready, 'OpenFirePower/AmigaOS/ECS'); tree(work / target / 'installer', '.')
        elif target == 'windows':
            tree(ready, 'OpenFirePower/Windows')
            if (builds / 'OpenFirePower/Windows/x64').is_dir(): tree(ready / 'OpenFirePower', 'OpenFirePower/Windows/x64')
        else: tree(ready / 'OpenFirePower', Path('OpenFirePower/Linux') / target[6:])
        folder = 'macOS' if target == 'macos' else 'Windows' if target == 'windows' else 'AmigaOS' if target == 'amiga' else Path('tvOS') / target[5:] if target.startswith('tvos-') else Path('Linux') / target[6:]
        tree(packages, Path('OpenFirePower') / folder)
    return files, bundles


def verify_packages(work, targets):
    records = []
    for target in targets:
        packages = work / target / 'packages'
        artifacts = [p for p in packages.iterdir() if p.is_file() and not p.name.endswith(('.sha256', '.readme'))]
        if not artifacts: raise ValueError('No package produced for ' + target)
        for package in artifacts:
            expected = sha(package) + '  ' + package.name + '\n'
            if package.with_name(package.name + '.sha256').read_text() != expected: raise ValueError('Package checksum mismatch: ' + str(package))
            if package.suffix == '.zip':
                with zipfile.ZipFile(package) as z:
                    if z.testzip(): raise ValueError('Corrupt ZIP: ' + str(package))
            records.append({'target': target, 'name': package.name, 'sha256': sha(package), 'bytes': package.stat().st_size})
    return records


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--targets', nargs='+', choices=TARGETS, default=list(TARGETS))
    parser.add_argument('--builds', type=Path, default=Path.home() / 'Development/builds')
    parser.add_argument('--tools', type=Path, default=Path.home() / 'Development/tools')
    parser.add_argument('--linux-vm', default='ofp-build')
    parser.add_argument('--lima-home', type=Path)
    parser.add_argument('--work', type=Path)
    parser.add_argument('--plan', action='store_true', help='Print the matrix without building or changing files')
    args = parser.parse_args()
    if len(set(args.targets)) != len(args.targets) or not re.fullmatch('[A-Za-z0-9_-]+', args.linux_vm): parser.error('Use unique targets and a plain VM name')
    matrix = plan(args.targets, args.tools, args.linux_vm)
    if args.plan:
        print(json.dumps({'builds': str(args.builds.expanduser()), 'matrix': matrix, 'signing': 'ad-hoc macOS; unsigned tvOS device', 'publication': False}, indent=2)); return
    work = args.work.expanduser().absolute() if args.work else Path(tempfile.mkdtemp(prefix='openfp-clients-'))
    work.mkdir(parents=True, exist_ok=True)
    source = work / 'source'
    if source.exists(): raise ValueError('Choose a fresh work directory; this one already contains a source snapshot')
    tools = args.tools.expanduser().absolute(); builds = args.builds.expanduser().absolute()
    if work == ROOT or ROOT in work.parents and work.parts[len(ROOT.parts)] in SOURCE_DIRS: raise ValueError('Work directory must be outside source inputs')
    env = {k: v for k, v in os.environ.items() if k in {'PATH', 'HOME', 'TMPDIR', 'LANG', 'LC_ALL', 'DEVELOPER_DIR'}}
    package_python=tools/'python/bin/python'
    env['PYTHON'] = str(package_python) if package_python.is_file() else sys.executable
    env['SIGN_ID'] = '-'
    env['PATH'] = str(tools / 'amiga/m68k-amigaos-gcc-16.2/bin') + os.pathsep + env.get('PATH', '')
    env['LIMA_HOME'] = str((args.lima_home or tools / 'linux/lima').expanduser())
    vm_started = False
    try:
        if any(t.startswith('linux-') for t in args.targets) and platform.system() != 'Linux':
            info = json.loads(run(['limactl', 'list', args.linux_vm, '--json'], env=env))
            if info.get('status') != 'Running':
                run(['limactl', 'start', args.linux_vm, '--tty=false'], env=env, log=work / 'linux-vm.log'); vm_started = True
        source_id = snapshot(ROOT, source)
        try:
            revision = subprocess.check_output(['git','rev-parse','--short=12','HEAD'],cwd=ROOT,text=True,stderr=subprocess.DEVNULL).strip()
            if run(['git', 'status', '--porcelain']): revision += '-modified'
        except subprocess.CalledProcessError: revision = 'local-' + source_id[:12]
        env['OFP_SOURCE_REVISION'] = revision
        for row in matrix:
            target = row['target']; job = work / target; job.mkdir()
            ready = job / 'ready'; ready.mkdir(); packages = job / 'packages'; packages.mkdir()
            current = dict(env, WORK=str(job / 'work'), OFP_BUILD_DIR=str(ready), OFP_PACKAGE_DIR=str(packages), OFP_INSTALLER_DIR=str(job / 'installer'))
            current['TVOS_TOOLS'] = str(tools / 'tvos'); current['SDL2_CACHE_DIR'] = str(tools / ('macos/SDL2' if target == 'macos' else 'windows/SDL2'))
            if target == 'windows':
                sdk=tools / 'windows/SDL2-2.32.10/x86_64-w64-mingw32'
                if sdk.is_dir():
                    current['SDL2_MINGW_DIR']=str(sdk);current['SDL2_CACHE_DIR']=str(job/'sdk')
            if target == 'amiga': current['AMISSLINC'] = str(tools / 'amiga/m68k-amigaos-gcc-16.2/m68k-amigaos/include')
            print('Building ' + target + ' — log: ' + str(job / 'build.log'), flush=True)
            if row['runner'].startswith('Lima:'):
                guest = '/tmp/' + work.name + '-' + target
                run(['limactl', 'shell', args.linux_vm, 'mkdir', '-p', guest], env=env)
                run(['limactl', 'copy', '-r', str(source), args.linux_vm + ':' + guest + '/source'], env=env, log=job / 'build.log')
                command = 'cd ' + shlex.quote(guest + '/source') + ' && ' + shlex.join(['env', 'OFP_SOURCE_REVISION=' + revision, 'WORK=' + guest + '/work', 'OFP_BUILD_DIR=' + guest + '/ready', 'OFP_PACKAGE_DIR=' + guest + '/packages', *row['command']])
                run(['limactl', 'shell', args.linux_vm, 'sh', '-c', command], env=env, log=job / 'build.log')
                for directory in ('ready', 'packages'):
                    shutil.rmtree(job / directory)
                    run(['limactl', 'copy', '-r', args.linux_vm + ':' + guest + '/' + directory, str(job / directory)], env=env, log=job / 'build.log')
            else:
                run(row['command'], cwd=source, env=current, log=job / 'build.log')
                if target.startswith('tvos-'):
                    shutil.copytree(job / 'work/OpenFirePower.app', ready / 'OpenFirePower.app', symlinks=True)
                    version=re.search(r'^#define OFP_VERSION "([^"]+)"', (source/'src/common/net.h').read_text(), re.M).group(1)
                    package = packages / ('openfp-client-' + target + '-arm64-' + version + '.zip')
                    run(['ditto', '-c', '-k', '--keepParent', ready / 'OpenFirePower.app', package])
                    package.with_name(package.name + '.sha256').write_text(sha(package) + '  ' + package.name + '\n')
            if target == 'macos':
                app = ready / 'OpenFirePower.app'; run(['codesign', '--verify', '--deep', '--strict', app], log=job / 'checks.log')
                if set(run(['lipo', '-archs', app / 'Contents/MacOS/openfirepower']).split()) != {'arm64', 'x86_64'}: raise ValueError('macOS application is not universal')
                smoke = dict(current, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', SDL_RENDER_DRIVER='software', OFP_TEST_PREF_PATH=str(job / 'qa') + '/')
                (job / 'qa').mkdir()
                run([app / 'Contents/MacOS/openfirepower', '--smoke'], cwd=job, env=smoke, log=job / 'checks.log')
            if target == 'amiga':
                archive = next(packages.glob('*.lha'))
                run([sys.executable, 'scripts/amiga_archive.py', 'check', archive], cwd=source, env=current, log=job / 'checks.log')
        records = verify_packages(work, args.targets)
        files, bundles = outputs(work, args.targets, builds)
        record = {'kind': 'local client builds', 'source_revision': revision, 'source_snapshot_sha256': source_id, 'built_at': datetime.datetime.now(datetime.timezone.utc).isoformat(), 'packages': records, 'signing': {'macos': 'ad-hoc', 'tvos-device': 'unsigned'}, 'physical_tests': 'pending', 'published': False}
        report = work / 'Build-info.json'; report.write_text(json.dumps(record, indent=2) + '\n')
        files.append((report, Path('OpenFirePower/Build-info.json')))
        backup = builds / '.openfp-backups' / work.name
        backup.parent.mkdir(parents=True, exist_ok=True)
        install(files, bundles, builds, backup)
        print('Installed clients: ' + str(builds / 'OpenFirePower') + '\nBackup: ' + str(backup) + '\nLogs: ' + str(work))
    finally:
        if vm_started: run(['limactl', 'stop', args.linux_vm], env=env, log=work / 'linux-vm.log')


if __name__ == '__main__':
    try: main()
    except (ValueError, OSError, subprocess.CalledProcessError) as exc:
        print('Client build failed: ' + str(exc) + '. Existing builds were retained or rolled back; inspect the work logs.', file=sys.stderr); sys.exit(1)
