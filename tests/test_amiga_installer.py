# SPDX-License-Identifier: MIT
"""Check the concrete Installer inventory and preservation guards without Workbench."""
from pathlib import Path
import re
import sys
import unittest
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))
from amiga_installer import render

class InstallerTests(unittest.TestCase):
    def test_balanced_script_and_update_before_mutation(self):
        script = render(ROOT).decode('ascii')
        text = re.sub(r'"(?:[^"\\]|\\.)*"', '""', script)
        text = re.sub(r';[^\n]*', '', text)
        depth = 0
        for c in text:
            depth += (c == '(') - (c == ')')
            self.assertGreaterEqual(depth, 0)
        self.assertEqual(depth, 0)
        self.assertLess(script.index('(askchoice'), script.index('(makedir'))
        self.assertLess(script.index('(exit "Nothing changed."'), script.index('(copyfiles'))
        self.assertIn('(default "SYS:Games/OpenFP")', script)
        self.assertNotIn('@BUNDLED_ASSETS@', script)

    def test_inventory_guarded_and_private_files_not_copied(self):
        script = render(ROOT).decode('ascii')
        expected = {'maps/catalog/' + p.name for p in (ROOT / 'data/maps').glob('*.ofpmap')
                    if not re.search(r'^(size=huge|biome=scifi)(?:\s|$)', p.read_text(), re.M)}
        expected |= {'music/' + p.name for p in (ROOT / 'data/music/amiga').glob('*.pcm')}
        actual = set(re.findall(r'\(source "((?:maps|music)/[^\"]+)"\)', script))
        self.assertEqual(actual, expected)
        for path in actual:
            line = next(line for line in script.splitlines() if f'(source "{path}")' in line)
            self.assertTrue(line.startswith(f'(if (= (exists (tackon @default-dest "{path}") (noreq)) 0) (copyfiles'))
        for name in ('OpenFirePower.info', 'OpenFirePowerOnline.info', 'ReadMe.info'):
            self.assertIn(f'(if (= (exists (tackon @default-dest "{name}") (noreq)) 0)', script)
        for name in ('Credits', 'LICENSE', 'ReadMe', 'ThirdPartyNotices'):
            self.assertIn(f'(source "{name}")', script)
        sources = re.findall(r'\(source "([^\"]+)"\)', script)
        self.assertFalse(any('settings' in p.lower() or '.cfg' in p or 'replays/' in p for p in sources))

if __name__ == '__main__':
    unittest.main()
