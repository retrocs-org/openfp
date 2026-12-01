# SPDX-License-Identifier: MIT
"""Exercise real Amiga package contents and safe builds-volume staging offline."""
import hashlib
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))
from release_amiga import stage_installer
from release_build import Project
from release_common import ReleaseError
from amiga_archive import check_archive
from amiga_installer import render as render_installer
from aminet_policy import SHORT_DESCRIPTION, read_readme, validate_aminet_readme, validate_archive


def imagery(data):
    offset = 78 + (56 if struct.unpack_from('>I', data, 66)[0] else 0)
    start = offset
    for _ in range(2):
        _, _, w, h, depth, _, _, _, _ = struct.unpack_from('>hhhhhIBBI', data, offset)
        offset += 20 + ((w + 15) // 16) * 2 * h * depth
    return data[start:offset]


class AmigaPackageTests(unittest.TestCase):
    def test_checked_in_workbench_icons(self):
        drawer = (ROOT / 'packaging/amiga/Drawer.info').read_bytes()
        install = (ROOT / 'packaging/amiga/Install.info').read_bytes()
        for data, kind in ((drawer, 2), (install, 4)):
            self.assertEqual(data[:4], b'\xe3\x10\x00\x01')
            self.assertEqual(data[48], kind)
            self.assertEqual(struct.unpack_from('>hh', data, 12), (54, 22))
        self.assertEqual(hashlib.sha256(drawer).hexdigest(), '39e1eb83998ed947e23bbd6820abfce47a7edc823ab8aae452b1cc9c9c63fb89')
        self.assertIn(b'Installer\0', install)
        self.assertIn(b'APPNAME=OpenFP\0', install)
        self.assertIn(b'SCRIPT=Install\0', install)
        self.assertNotIn(b'AmiRocket', install)
        self.assertEqual(struct.unpack_from('>I', install, 74)[0], 65536)

    @unittest.skipUnless(shutil.which(os.environ.get('LHA', 'lha')) and shutil.which('bsdtar'), 'LHA and bsdtar required')
    def test_archive_and_staged_installer_match_and_preserve_local_files(self):
        with tempfile.TemporaryDirectory(prefix='ofp-amiga-package-') as tmp:
            root = Path(tmp).resolve()
            compiled, ready, packages, installers = [root / n for n in ('compiled', 'ECS', 'packages/AmigaOS', 'installers')]
            archiver = os.environ.get('LHA', 'lha')
            help_text = subprocess.run([archiver], capture_output=True).stdout
            if b'Lhasa ' in help_text:
                self.skipTest('Lhasa is read-only; set LHA to an archiver that writes LHA files')
            compiled.mkdir()
            # Fixture inputs satisfy package guards; never advertised as compiled game bytes.
            for name in ('OpenFirePower', 'OpenFirePowerOnline', 'ofp68k'):
                p = compiled / name
                p.write_bytes(b'fixture ' + name.encode() + b'\nOpenFP requires a 68040 or 68060 CPU.\n')
                p.chmod(0o755)
            env = dict(os.environ, PYTHON=sys.executable, OFP_PACKAGE_DIR=str(packages), OFP_INSTALLER_DIR=str(installers), COPYFILE_DISABLE='1')
            def run(*args):
                result = subprocess.run(list(args), cwd=ROOT, env=env, capture_output=True, text=True)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            run('sh', 'tools/amiga/stage_runtime.sh', str(compiled), str(ready))
            run('sh', 'tools/amiga/package_lha.sh', '0.1', str(compiled))
            archive = packages / 'openfp-client-amigaos-m68k-0.1.lha'
            fields = validate_aminet_readme(read_readme(archive.with_suffix('.readme')), require_uploader=False)
            self.assertEqual(fields['Short'], SHORT_DESCRIPTION)
            validate_archive(archive)
            self.assertEqual(archive.read_bytes(), (installers / archive.name).read_bytes())
            entries = check_archive(archive)
            expected = {m.name.decode('ascii'): (installers / m.name.decode('ascii')).read_bytes()
                        for m in entries if m.method != b'-lhd-'}
            # Compare the complete tree, so literal 0xFF filenames cannot pass.
            readers = [('unix', [archiver, 'xq', str(archive)])]
            if os.environ.get('OFP_OLHA'):
                readers.append(('olha', [os.environ['OFP_OLHA'], 'x', str(archive)]))
            for name, command in readers:
                extracted = root / ('extracted-' + name); extracted.mkdir()
                result = subprocess.run(command, cwd=extracted, capture_output=True, text=True)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                actual = {str(p.relative_to(extracted)): p.read_bytes() for p in extracted.rglob('*') if p.is_file()}
                self.assertEqual(actual, expected, name)

            for name, expected in (('OpenFirePower.info', 'Drawer.info'), ('OpenFirePower/Install.info', 'Install.info')):
                self.assertEqual((installers / name).read_bytes(), (ROOT / 'packaging/amiga' / expected).read_bytes())
            for game in ('OpenFirePower', 'OpenFirePowerOnline'):
                self.assertEqual((installers / 'OpenFirePower/bin/ECS' / game).read_bytes(), (compiled / game).read_bytes())
                self.assertEqual((ready / (game + '.info')).read_bytes(), (installers / 'OpenFirePower/bin/ECS' / (game + '.info')).read_bytes())
            listing = subprocess.run(['bsdtar', '-tf', str(archive)], capture_output=True, text=True)
            self.assertEqual(listing.returncode, 0, listing.stdout + listing.stderr)
            project = object.__new__(Project)
            project.root, project.packages, project.ver = ROOT, packages.parent, '0.1'
            # Release validation expects the distribution next to the ready ECS drawer.
            platform = root / 'OpenFirePower/macOS'; platform.mkdir(parents=True)
            (platform / 'keep.txt').write_text('Other platform build')
            stage_installer(installers, root, archive)
            self.assertEqual((root / 'OpenFirePower/Install').read_bytes(), render_installer(ROOT))
            self.assertEqual((platform / 'keep.txt').read_text(), 'Other platform build')
            project.targets = {'amiga': {'dest': ready, 'installer_dest': root}}
            project.validate_contents('amiga')
            app = installers / 'OpenFirePower'
            inode = app.stat().st_ino
            settings = app / 'OpenFirePower.cfg'; settings.write_text('private local settings')
            run('sh', 'tools/amiga/package_lha.sh', '0.1', str(compiled))
            self.assertEqual(app.stat().st_ino, inode)
            self.assertEqual(settings.read_text(), 'private local settings')
            # Tampered packages and symlink destinations must fail before copying.
            archive.write_bytes(archive.read_bytes() + b'changed')
            with self.assertRaisesRegex(ValueError, 'checksum'):
                stage_installer(root, root / 'blocked', archive)
            self.assertFalse((root / 'blocked').exists())
            archive.write_bytes((installers / archive.name).read_bytes())
            good = archive.read_bytes()
            bad = bytearray(good)
            member = next(m for m in check_archive(archive) if b'/' in m.name)
            bad[member.offset + 22 + member.name.index(b'/')] = 255
            bad[member.offset + 1] = sum(bad[member.offset + 2:member.header_end]) & 255
            archive.write_bytes(bad)
            sidecar = archive.with_name(archive.name + '.sha256')
            sidecar.write_text(hashlib.sha256(bad).hexdigest() + '  ' + archive.name + '\n')
            with self.assertRaisesRegex(ValueError, 'separator'):
                stage_installer(root, root / 'old-headers', archive)
            with self.assertRaisesRegex(ReleaseError, 'compatibility'):
                project.validate_contents('amiga')
            self.assertFalse((root / 'old-headers').exists())
            archive.write_bytes(good)
            sidecar.write_text(hashlib.sha256(good).hexdigest() + '  ' + archive.name + '\n')
            blocked = root / 'linked'; blocked.mkdir(); (blocked / 'OpenFirePower').symlink_to(app, target_is_directory=True)
            with self.assertRaisesRegex(ValueError, 'Linked'):
                stage_installer(root, blocked, archive)
            self.assertFalse((blocked / 'OpenFirePower.info').exists())


if __name__ == '__main__':
    unittest.main()
