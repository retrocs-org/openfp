# SPDX-License-Identifier: MIT
"""Offline regressions for the official Aminet upload/readme requirements."""
from datetime import datetime, timedelta, timezone
from io import BytesIO
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
from urllib.error import HTTPError, URLError

import test_release_tool as fixture
from test_release_amiga_headers import entry
import aminet_policy as policy


class AminetPolicyTests(unittest.TestCase):
    def readme(self, replaces=()):
        return fixture.policy.aminet_readme('# Changelog\n\n## 0.1\n\n- A new game.\n',
                                          '0.1', '0.1', 'release@example.org', 'Contributors',
                                          'https://github.com/retrocs-org/openfp', replaces)

    def test_generated_readme_satisfies_all_machine_readable_rules(self):
        text = self.readme()
        fields = policy.validate_aminet_readme(text, version='0.1')
        self.assertEqual(fields['Short'], policy.SHORT_DESCRIPTION)
        self.assertLessEqual(len(fields['Short']), 40)
        self.assertTrue(text.startswith('Short:'))
        self.assertEqual(fields['Uploader'], 'release@example.org')
        self.assertEqual(fields['Type'], 'game/actio')
        self.assertEqual(fields['Architecture'], 'm68k-amigaos >= 3.0.0')

    def test_bad_format_and_headers_are_rejected(self):
        text = self.readme()
        bad = [text.replace('\n', '\r\n'), '\n' + text, text.rstrip('\n'),
               text.replace('Uploader:     release@example.org\n', ''),
               text.replace('release@example.org', 'release at example dot org'),
               text.replace('Type:         game/actio', 'Type:         game/other'),
               text.replace('m68k-amigaos >= 3.0.0', 'ppc-amigaos'),
               text.replace('Distribution: Aminet', 'Distribution: Freeware'),
               text.replace('\nAuthor:', '\nShort:        Duplicate\nAuthor:'),
               text + 'x' * 79 + '\n']
        for value in bad:
            with self.subTest(value=value[:90]), self.assertRaises(fixture.common.ReleaseError):
                policy.validate_aminet_readme(value)
        with self.assertRaisesRegex(fixture.common.ReleaseError, 'differs'):
            policy.validate_aminet_readme(text, version='0.2')
        for description in ('OpenFP tank battles', 'Tank battles for AmigaOS', 'Tank combat v0.1'):
            with self.subTest(description=description), self.assertRaises(fixture.common.ReleaseError):
                policy.validate_aminet_readme(text.replace(policy.SHORT_DESCRIPTION, description))

    def test_crlf_is_not_hidden_by_text_reading_and_local_sidecar_is_not_submittable(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp).resolve() / 'OpenFP.readme'
            path.write_bytes(self.readme().replace('\n', '\r\n').encode('ascii'))
            with self.assertRaisesRegex(fixture.common.ReleaseError, 'LF'):
                policy.validate_aminet_readme(policy.read_readme(path))
        local = self.readme().replace('Uploader:     release@example.org\n', '')
        policy.validate_aminet_readme(local, require_uploader=False)
        with self.assertRaisesRegex(fixture.common.ReleaseError, 'Uploader'):
            policy.validate_aminet_readme(local)

    def test_filename_and_replacement_rules(self):
        for name in ('OpenFP.lha', 'OpenFP.readme', 'a' * 26 + '.lha'):
            policy.validate_filename(name)
        for name in ('a' * 27 + '.lha', '../OpenFP.lha', 'Open FP.lha', 'OpenFP.lha/extra'):
            with self.subTest(name=name), self.assertRaises(fixture.common.ReleaseError):
                policy.validate_filename(name)
        paths = ['game/actio/OpenFP-old.lha', 'game/2play/OpenFP-legacy.lha']
        text = self.readme(paths)
        self.assertEqual(policy.validate_aminet_readme(text)['Replaces'], '; '.join(paths))
        for paths in (['game/actio/*.lha'], ['../OpenFP.lha'], ['game/actio/OpenFP.lha'], ['game/actio/old.lha'] * 2):
            with self.subTest(paths=paths), self.assertRaises(fixture.common.ReleaseError):
                policy.validate_replaces(paths)

    def test_submission_requires_one_same_case_pair_and_no_extra_uploads(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve()
            (root / 'OpenFP.lha').write_bytes(b'fixture')
            readme = root / 'OpenFP.readme'
            readme.write_text(self.readme())
            policy.validate_submission(root, '0.1')
            for wrong in ('openfp.readme', 'OpenFP-0.1.readme'):
                readme.rename(root / wrong)
                with self.assertRaises(fixture.common.ReleaseError):
                    policy.validate_submission(root, '0.1')
                (root / wrong).rename(readme)
            (root / 'OpenFP.lha.sha256').write_text('not an Aminet upload')
            with self.assertRaises(fixture.common.ReleaseError):
                policy.validate_submission(root, '0.1')

    def test_archive_allowlist_and_unix_lha_integrity_check(self):
        fixed = ['OpenFirePower.info'] + ['OpenFirePower/' + n for n in
                 ('Install', 'Install.info', 'ReadMe', 'ReadMe.info', 'LICENSE', 'Credits', 'ThirdPartyNotices')]
        fixed += ['OpenFirePower/bin/ECS/' + n + ext for n in
                  ('OpenFirePower', 'OpenFirePowerOnline') for ext in ('', '.info')]
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp).resolve() / 'OpenFP.lha'
            raw = b''.join(entry(n.encode(), b'fixture') for n in fixed)
            path.write_bytes(raw + b'\0')
            with patch.object(policy, 'run') as lha:
                policy.validate_archive(path)
                self.assertEqual(lha.call_args.args[0][1:], ['t', str(path.resolve())])
            path.write_bytes(raw + entry(b'OpenFirePower/C/LoadWB', b'proprietary fixture') + b'\0')
            with patch.object(policy, 'run') as lha, self.assertRaisesRegex(fixture.common.ReleaseError, 'Unexpected Aminet payload'):
                policy.validate_archive(path)
            lha.assert_not_called()
            path.write_bytes(raw + b'\0')
            with patch.object(policy, 'run', side_effect=fixture.common.ReleaseError('CRC failed')):
                with self.assertRaisesRegex(fixture.common.ReleaseError, 'CRC'):
                    policy.validate_archive(path)

    def test_public_metadata_404_is_new_but_other_errors_stop_updates(self):
        path = 'game/actio/OpenFP.lha'
        for error in (HTTPError('https://aminet.net/x', 403, 'Forbidden', {}, None), URLError('offline')):
            with patch.object(policy, 'urlopen', side_effect=error), self.assertRaises(fixture.common.ReleaseError):
                policy.published_metadata(path)
        with patch.object(policy, 'urlopen', side_effect=HTTPError('https://aminet.net/x', 404, 'Missing', {}, None)):
            self.assertIsNone(policy.published_metadata(path))
        response = BytesIO(b'Short: Old game\nVersion:      0.1\n\nDescription.\n')
        response.headers = {'Last-Modified': 'Sat, 01 Nov 2025 12:00:00 GMT'}
        with patch.object(policy, 'urlopen', return_value=response) as fetch:
            value = policy.published_metadata(path)
        self.assertEqual(value['version'], '0.1')
        self.assertEqual(fetch.call_args.args[0].full_url, 'https://aminet.net/game/actio/OpenFP.readme')

    def test_update_needs_new_version_and_weekly_spacing(self):
        now = datetime(2026, 11, 28, tzinfo=timezone.utc)
        policy.validate_update(None, '0.1', now)
        policy.validate_update({'version': '0.1', 'modified': now - timedelta(days=7)}, '0.2', now)
        for previous in ({'version': '0.1', 'modified': now - timedelta(days=8)},
                         {'version': '0.0', 'modified': now - timedelta(days=6)}):
            with self.assertRaises(fixture.common.ReleaseError):
                policy.validate_update(previous, '0.1', now)


class AminetIntegrationTests(fixture.Fixture):
    setup_aminet = fixture.AminetTests.setup_aminet

    def test_update_failure_never_opens_ftp_or_writes_receipt(self):
        adapter, events, receipt = self.setup_aminet()
        adapter.metadata_fetcher = lambda path: {'version': '0.1', 'modified': datetime(2025, 1, 1, tzinfo=timezone.utc)}
        with self.assertRaisesRegex(fixture.common.ReleaseError, 'different Version'):
            adapter.preflight()
        self.assertEqual(events, [])
        self.assertFalse(receipt.exists())

    def test_replacements_survive_preparation_and_verification(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve()
            archive = root / 'versioned.lha'
            archive.write_bytes(b'archive fixture; content validation is separate')
            manifest = {'version': '0.1', 'tag': '0.1', 'github': fixture.common.DEFAULT['github']}
            paths = ['game/actio/OpenFP-old.lha']
            value = fixture.stage.prepare_aminet_pair(root / 'files', archive,
                (self.root / 'CHANGELOG.md').read_text(), manifest, 'release@example.org', 'Contributors', paths)
            self.assertEqual(value['replaces'], paths)
            policy.validate_submission(root / 'files', '0.1', paths)
            with self.assertRaisesRegex(fixture.common.ReleaseError, 'Replaces'):
                policy.validate_submission(root / 'files', '0.1')


if __name__ == '__main__':
    unittest.main()
