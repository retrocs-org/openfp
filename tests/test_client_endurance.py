#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
import csv
import importlib.util
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('endurance', ROOT / 'tools/client_endurance.py')
endurance = importlib.util.module_from_spec(spec)
spec.loader.exec_module(endurance)


class ReportTests(unittest.TestCase):
    def write_report(self, path, platform, checksum='1234abcd', world=1, complete=True, assignment=12, tick=50):
        events = ['lobby', 'started', 'checkpoint', 'disconnect', 'rejoined', 'checkpoint', 'ended', 'completed', 'closed']
        if not complete:
            events = events[:-2]
        with path.open('w', newline='') as stream:
            writer = csv.DictWriter(stream, sorted(endurance.FIELDS))
            writer.writeheader()
            for event in events:
                row = dict.fromkeys(endurance.FIELDS, 0)
                row.update(platform=platform, revision='revision', cycle=1, event=event, assignment=assignment,
                           seed=42, world=world, match_hash='abcdef01', tick=tick, checksum=checksum)
                writer.writerow(row)

    def test_compare_real_clients_and_detect_mismatch(self):
        with tempfile.TemporaryDirectory() as tmp:
            paths = [Path(tmp) / (p + '.csv') for p in ['macos', 'windows', 'amigaos']]
            for index, path in enumerate(paths):
                self.write_report(path, path.stem, assignment=index + 1)
            self.assertTrue(endurance.analyze(paths, ['macos', 'windows', 'amigaos'])['ok'])
            self.write_report(paths[-1], 'amigaos', checksum='deadbeef')
            self.assertFalse(endurance.analyze(paths)['ok'])
            self.write_report(paths[-1], 'amigaos', world=2)
            self.assertFalse(endurance.analyze(paths)['ok'])
            self.write_report(paths[-1], 'amigaos', tick=100)
            self.assertFalse(endurance.analyze(paths)['ok'])

    def test_incomplete_and_missing_platform_fail(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'mac.csv'
            self.write_report(path, 'macos', complete=False)
            result = endurance.analyze([path], ['amigaos'])
            self.assertFalse(result['ok'])
            self.assertTrue(any('missing' in message for message in result['errors']))

    def test_prepare_is_private_and_does_not_overwrite(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = endurance.prepare(tmp)
            text = path.read_text()
            self.assertIn('public = no', text)
            self.assertIn('share_matches = no', text)
            self.assertIn('database =\n', text)
            self.assertEqual(len(list(Path(tmp).glob('*.ofpmap'))), 3)
            with self.assertRaises(ValueError):
                endurance.prepare(tmp)


if __name__ == '__main__':
    unittest.main()
