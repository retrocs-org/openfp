# SPDX-License-Identifier: MIT
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('build_clients', Path(__file__).resolve().parents[1] / 'tools/build_clients.py')
b = importlib.util.module_from_spec(spec); spec.loader.exec_module(b)

class ClientBuildTests(unittest.TestCase):
    def test_snapshot_keeps_source_but_excludes_runtime_credentials(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d); source = root/'source'; source.mkdir(); (source/'src').mkdir()
            for name, text in [('src/game.c', 'hello'), ('server.cfg', 'secret'), ('src/server-owner.ini', 'secret')]:
                (source/name).write_text(text)
            dest = root/'stage/source'; fingerprint = b.snapshot(source, dest)
            self.assertEqual((dest/'src/game.c').read_text(), 'hello')
            self.assertEqual(len(list(dest.rglob('*'))), 2)
            self.assertEqual(len(fingerprint), 64)

    def test_file_drawer_collision_is_preflighted_before_changes(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d); ready=root/'new';ready.write_text('new');builds=root/'builds';builds.mkdir()
            old=builds/'Linux/x86_64/openfirepower';old.parent.mkdir(parents=True);old.write_text('old')
            with self.assertRaisesRegex(ValueError,'collision'):
                b.install([(ready,Path('good')), (ready,Path('Linux/x86_64/OpenFirePower/data'))],[],builds,root/'backup')
            self.assertFalse((builds/'good').exists());self.assertEqual(old.read_text(),'old')

    def test_failed_install_rolls_back_completed_files(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d); ready=root/'new';ready.write_text('new');builds=root/'builds';builds.mkdir();(builds/'one').write_text('old')
            real=b.shutil.copy2
            def fail(src,dst,*a,**kw):
                if str(dst).endswith('/backup/two'): raise OSError('injected disk failure')
                return real(src,dst,*a,**kw)
            (builds/'two').write_text('other')
            with patch.object(b.shutil,'copy2',side_effect=fail), self.assertRaises(OSError):
                b.install([(ready,Path('one')),(ready,Path('two'))],[],builds,root/'backup')
            self.assertEqual((builds/'one').read_text(),'old');self.assertEqual((builds/'two').read_text(),'other')

    def test_flat_linux_and_old_windows_compatibility(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);(root/'windows/ready/OpenFirePower').mkdir(parents=True);(root/'windows/ready/OpenFirePower/openfirepower.exe').write_text('exe');(root/'windows/packages').mkdir()
            (root/'linux-x86_64/ready/OpenFirePower').mkdir(parents=True);(root/'linux-x86_64/ready/OpenFirePower/openfirepower').write_text('elf');(root/'linux-x86_64/packages').mkdir()
            builds=root/'builds';(builds/'OpenFirePower/Windows/x64').mkdir(parents=True)
            files,_=b.outputs(root,['windows','linux-x86_64'],builds);paths={str(p) for _,p in files}
            self.assertIn('OpenFirePower/Linux/x86_64/openfirepower',paths)
            self.assertIn('OpenFirePower/Windows/x64/openfirepower.exe',paths)

    def test_invalid_package_checksum_blocks_install(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);packages=root/'macos/packages';packages.mkdir(parents=True);(packages/'client.dmg').write_text('package');(packages/'client.dmg.sha256').write_text('bad')
            with self.assertRaisesRegex(ValueError,'checksum'):b.verify_packages(root,['macos'])

    def test_case_collisions_and_symlink_destinations(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);ready=root/'new';ready.write_text('new');builds=root/'builds';builds.mkdir()
            with self.assertRaisesRegex(ValueError,'Case-colliding'):b.install([(ready,Path('Game')),(ready,Path('game'))],[],builds,root/'backup')
            (builds/'link').symlink_to(ready)
            with self.assertRaisesRegex(ValueError,'Linked'):b.install([(ready,Path('link'))],[],builds,root/'backup')

if __name__=='__main__':unittest.main()
