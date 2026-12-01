#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Stage a Workbench installer and its checked LHA without replacing drawers."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import tempfile

from amiga_archive import check_archive


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def stage_installer(source, destination, archive):
    source, destination, archive = map(Path, (source, destination, archive))
    if source.is_symlink() or destination.is_symlink() or archive.is_symlink():
        raise ValueError('Linked installer staging path')
    source, destination, archive = source.resolve(), destination.resolve(), archive.resolve()
    drawer = source / 'OpenFirePower'
    if not drawer.is_dir() or drawer.is_symlink():
        raise ValueError('Missing installer drawer')
    files = {'OpenFirePower.info': source / 'OpenFirePower.info'}
    for path in drawer.rglob('*'):
        if path.is_symlink():
            raise ValueError('Linked installer input: ' + str(path))
        if path.is_file():
            files[path.relative_to(source).as_posix()] = path
    for required in ('OpenFirePower/Install', 'OpenFirePower/Install.info',
                     'OpenFirePower/bin/ECS/OpenFirePower', 'OpenFirePower/bin/ECS/OpenFirePowerOnline'):
        if required not in files:
            raise ValueError('Missing installer input: ' + required)
    sidecar = archive.with_name(archive.name + '.sha256')
    readme = archive.with_suffix('.readme')
    for path in (archive, sidecar, readme):
        if path.is_symlink() or not path.is_file():
            raise ValueError('Missing or linked package: ' + str(path))
        files[path.name] = path
    if sidecar.read_text() != digest(archive) + '  ' + archive.name + '\n':
        raise ValueError('Archive checksum mismatch')
    check_archive(archive)
    pairs = []
    for name, path in files.items():
        if path.is_symlink() or not path.is_file():
            raise ValueError('Missing or linked installer input: ' + name)
        target = destination / name
        for parent in (target, *target.parents):
            if parent.is_symlink():
                raise ValueError('Linked installer destination: ' + str(parent))
            if parent != target and parent.exists() and not parent.is_dir():
                raise ValueError('Installer drawer conflicts with file: ' + str(parent))
            if parent == destination:
                break
        if target.exists() and not target.is_file():
            raise ValueError('Installer file conflicts with drawer: ' + name)
        pairs.append((path, target))
    # Keep drawer inodes, settings and unrelated files on emulator-mounted volumes.
    for path, target in pairs:
        target.parent.mkdir(parents=True, exist_ok=True)
        fd, temporary = tempfile.mkstemp(prefix='.ofp-stage-', dir=target.parent)
        os.close(fd)
        try:
            shutil.copy2(path, temporary)
            if digest(Path(temporary)) != digest(path):
                raise ValueError('Installer copy verification failed: ' + target.name)
            os.replace(temporary, target)
        finally:
            if os.path.exists(temporary):
                os.unlink(temporary)
    return destination / 'OpenFirePower'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('destination', type=Path)
    parser.add_argument('archive', type=Path)
    args = parser.parse_args()
    print('Workbench installer: ' + str(stage_installer(args.source, args.destination, args.archive)))


if __name__ == '__main__':
    main()
