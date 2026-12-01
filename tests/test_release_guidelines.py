# SPDX-License-Identifier: MIT
"""Release policy regressions using temporary files, Git repositories and fake services."""
import contextlib
import copy
import hashlib
import io
import os
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

import test_release_tool as fixture

common = fixture.common
policy = fixture.policy
stage = fixture.stage
build = fixture.build
destinations = fixture.destinations


class GuidelineTests(fixture.Fixture):
    def test_complete_matrix_has_nine_binary_packages_and_nine_sidecars(self):
        project = build.Project(self.root, common.config(self.root))
        self.assertEqual(len(project.package_names()), 9)
        self.assertEqual(len(project.expected_names()), 18)
        self.assertTrue(all(not n.endswith('.readme') for n in project.expected_names()))
        self.assertEqual(project.tag, '0.1')

    def test_output_separates_assets_from_private_work(self):
        cfg = common.output_config(self.root, self.project.cfg, 'outputs/release-0.1-test')
        self.project = fixture.FixtureProject(self.root, cfg)
        m = self.prepared()
        self.project.verify_manifest(m)
        self.assertEqual(self.project.work, self.project.folder / 'release')
        self.assertEqual({p.name for p in self.project.folder.iterdir()}, set(m['files']) | {'release'})
        self.assertTrue((self.project.work / 'build.log').is_file())
        self.assertEqual({p.name for p in self.project.folder.iterdir() if p.is_file()}, self.project.expected_names())

    def test_unsafe_output_locations_rejected(self):
        for output in (str(self.root), str(self.root.parent), 'outputs', 'outputs/release', 'src/generated', self.project.cfg['packages']):
            with self.subTest(output=output), self.assertRaises(common.ReleaseError):
                common.output_config(self.root, self.project.cfg, output)
        (self.root / 'shortcut').symlink_to(self.base / 'other')
        with self.assertRaisesRegex(common.ReleaseError, 'symlinks'):
            common.output_config(self.root, self.project.cfg, 'shortcut/release')

    def test_notes_require_complete_current_changes_and_order(self):
        changes = (self.root / 'CHANGELOG.md').read_text()
        notes = (self.root / 'docs/RELEASE-NOTES.md').read_text()
        self.assertEqual(policy.release_notes(notes, changes, '0.1'), notes.strip())
        for value in (notes.replace('- Fixture feature.', '- Omitted.'), notes + '\n## 0.0\nOld changes',
                      notes.replace('## Features', '## Wrong section', 1),
                      notes.replace('## Installation', '## Source and licence', 1),
                      notes.replace('# OpenFP 0.1', '# OpenFP 0.2')):
            with self.subTest(value=value), self.assertRaises(common.ReleaseError):
                policy.release_notes(value, changes, '0.1')
        self.assertEqual(policy.changelog_section(changes + '\n## 0.0\nOld', '0.1'), changes.split('\n\n', 1)[1].strip())

    def test_failure_log_and_verbose_output_redact_credentials(self):
        value = 'fixture-private-build-value'
        common.SECRETS.add(value)
        self.addCleanup(common.SECRETS.discard, value)
        with contextlib.redirect_stdout(io.StringIO()) as output:
            with self.assertRaises(common.ReleaseError), common.build_log(self.project.work, verbose=True):
                common.run([sys.executable, '-c', "print('" + value + "', flush=True); raise SystemExit(2)"], self.root)
        self.assertIn('[redacted]', output.getvalue())
        for name in ('build.log', 'failed-build.log'):
            text = (self.project.work / name).read_text()
            self.assertNotIn(value, text)
            self.assertIn('[redacted]', text)

    def test_known_old_assets_preserved_unknown_files_refused(self):
        self.built()
        old = self.project.folder / 'SHA256SUMS'
        old.write_bytes(b'old checksum record')
        self.project.make_bundle(self.project.records())
        self.assertFalse(old.exists())
        saved = list((self.project.work / 'superseded').rglob('SHA256SUMS'))
        self.assertEqual(len(saved), 1)
        self.assertEqual(saved[0].read_bytes(), b'old checksum record')
        (self.project.folder / 'unknown.zip').write_bytes(b'preserve me')
        with self.assertRaisesRegex(common.ReleaseError, 'Unknown files'):
            self.project.make_bundle(self.project.records())
        self.assertEqual((self.project.folder / 'unknown.zip').read_bytes(), b'preserve me')

    def test_preparing_tag_does_not_create_a_tag(self):
        self.committed()
        manifest = self.prepared()
        policy.verify_tag(manifest)
        self.assertEqual(fixture.git(self.root, 'tag', '--list'), '')
        changed = copy.deepcopy(manifest)
        changed['tag_object']['content'] += 'changed'
        with self.assertRaisesRegex(common.ReleaseError, 'hash'):
            policy.verify_tag(changed)
        for key, value in (('draft', True), ('prerelease', True), ('latest', False)):
            changed = copy.deepcopy(manifest)
            changed['release_policy'][key] = value
            with self.assertRaisesRegex(common.ReleaseError, 'stale'):
                self.project.verify_manifest(changed)

    def test_same_commit_with_another_annotated_tag_object_is_rejected(self):
        self.committed()
        manifest = self.prepared()
        fixture.git(self.root, 'tag', '-a', '0.1', '-m', 'Another annotation')
        with self.assertRaisesRegex(common.ReleaseError, 'object conflicts'):
            destinations.local_tag(self.root, manifest)
        with patch.object(destinations, 'run', return_value='2' * 40 + ' refs/tags/0.1\n' + manifest['commit'] + ' refs/tags/0.1^{}\n'):
            with self.assertRaisesRegex(common.ReleaseError, 'exact annotated'):
                destinations.remote_tag(self.root, 'unused', manifest)

    def test_both_remotes_receive_the_same_annotated_tag_object(self):
        self.committed()
        manifest = self.prepared()
        for name in ('github.git', 'gitlab.git'):
            remote = self.base / name
            remote.mkdir()
            fixture.git(remote, 'init', '--bare', '-q')
            with contextlib.redirect_stdout(io.StringIO()):
                destinations.push_tag(self.root, str(remote), manifest)
            refs = destinations.remote_tag(self.root, str(remote), manifest)
            self.assertEqual(refs['refs/tags/0.1'], manifest['tag_object']['oid'])
            self.assertEqual(refs['refs/tags/0.1^{}'], manifest['commit'])

    def test_aminet_changelog_uses_plain_text_not_markdown(self):
        changes = '# Changelog\n\n## 0.1\n\n#### Features\n- **Read** the [manual](https://example.org/manual).\n'
        value = policy.aminet_readme(changes, '0.1', '0.1', 'release@example.org', 'OpenFP contributors', 'https://github.com/retrocs-org/openfp')
        self.assertIn('Read the manual (https://example.org/manual).', value)
        self.assertNotIn('####', value)
        self.assertTrue(value.isascii())
        self.assertLessEqual(max(map(len, value.splitlines())), 76)

    def test_upload_stage_keeps_exact_copies_and_rejects_mutation(self):
        manifest = self.prepared()
        path = stage.publication_stage(manifest, self.project.folder, self.project.work)
        stage.verify_files(path, manifest['files'], manifest['sizes'])
        self.assertEqual(stage.publication_stage(manifest, self.project.folder, self.project.work), path)
        name = next(iter(manifest['files']))
        (self.project.folder / name).write_bytes(b'changed original')
        stage.verify_files(path, manifest['files'], manifest['sizes'])
        (path / name).write_bytes(b'changed stage')
        with self.assertRaisesRegex(common.ReleaseError, 'changed'):
            stage.publication_stage(manifest, self.project.folder, self.project.work)

    def test_build_refuses_existing_aminet_receipts(self):
        for name in ('receipt.json', 'aminet-receipt.json', 'aminet-existing/receipt.json', 'aminet-existing/aminet-receipt.json'):
            path = self.project.work / name
            common.atomic(path, b'{}')
            with self.subTest(name=name), self.assertRaisesRegex(common.ReleaseError, 'Preserve publication receipts'):
                self.project.build(['windows'])
            path.unlink()

    def existing_aminet(self):
        self.committed()
        m = self.prepared()
        raw = m['tag_object']['content'].encode()
        oid = common.run(['git', 'hash-object', '-w', '-t', 'tag', '--stdin'], self.root, capture=True, input_data=raw).strip()
        fixture.git(self.root, 'update-ref', 'refs/tags/0.1', oid)
        name = 'openfp-client-amigaos-m68k-0.1.lha'
        (self.project.folder / name).write_bytes(b'published Amiga archive fixture')
        m['files'][name] = common.sha(self.project.folder / name)
        m['sizes'][name] = (self.project.folder / name).stat().st_size
        stage.publication_stage(m, self.project.folder, self.project.work)
        digest = hashlib.sha256(common.canonical(m)).hexdigest()
        common.atomic(self.project.work / 'receipt.json', common.canonical({'manifest_sha256': digest, 'completed': ['github'], 'current': None}))
        return m

    def test_later_aminet_uses_retained_archive_and_tagged_docs_even_when_dirty(self):
        original = self.existing_aminet()
        before = (self.project.work / 'receipt.json').read_bytes()
        self.write('CHANGELOG.md', '# Changed work in progress\n')
        m = stage.prepare_existing(self.root, self.project.work, self.project.cfg, '0.1', 'release@example.invalid')
        stage.verify_existing(self.root, self.project.work, m)
        folder = self.project.work / 'aminet-existing/files'
        self.assertEqual({p.name for p in folder.iterdir()}, {'OpenFP.lha', 'OpenFP.readme'})
        self.assertIn('Fixture feature.', (folder / 'OpenFP.readme').read_text())
        self.assertEqual(common.sha(folder / 'OpenFP.lha'), original['files']['openfp-client-amigaos-m68k-0.1.lha'])
        self.assertEqual((self.project.work / 'receipt.json').read_bytes(), before)
        self.assertEqual(common.read_json(self.project.work / 'publication/manifest.json'), original)

    def test_later_aminet_refuses_missing_receipt_wrong_tag_or_changed_tag(self):
        self.existing_aminet()
        with self.assertRaisesRegex(common.ReleaseError, 'Requested tag'):
            stage.prepare_existing(self.root, self.project.work, self.project.cfg, '0.2', 'release@example.invalid')
        fixture.git(self.root, 'tag', '-d', '0.1')
        fixture.git(self.root, 'tag', '-a', '0.1', '-m', 'Changed annotation')
        with self.assertRaisesRegex(common.ReleaseError, 'Published tag changed'):
            stage.prepare_existing(self.root, self.project.work, self.project.cfg, '0.1', 'release@example.invalid')

    def test_later_aminet_readme_must_still_match_tagged_documentation(self):
        self.existing_aminet()
        m = stage.prepare_existing(self.root, self.project.work, self.project.cfg, '0.1', 'release@example.invalid')
        path = self.project.work / 'aminet-existing/files/OpenFP.readme'
        path.write_text(path.read_text().replace('Fixture feature.', 'Other feature.'))
        m['files']['OpenFP.readme'] = common.sha(path)
        m['sizes']['OpenFP.readme'] = path.stat().st_size
        with self.assertRaisesRegex(common.ReleaseError, 'tagged documentation'):
            stage.verify_existing(self.root, self.project.work, m)
        common.atomic(self.project.work / 'aminet-existing/aminet-receipt.json', b'{}')
        with self.assertRaisesRegex(common.ReleaseError, 'Preserve existing'):
            stage.prepare_existing(self.root, self.project.work, self.project.cfg, '0.1', 'release@example.invalid')


class ServicePolicyTests(fixture.Fixture):
    def manifest(self):
        return fixture.AdapterTests.manifest(self)

    def test_existing_prerelease_is_promoted_to_normal_latest_only_after_verification(self):
        m, folder = self.manifest()
        api = fixture.GitHubAPI(m)
        adapter = destinations.GitHub(m, folder, '', api)
        adapter.publish()
        api.item.update(draft=False, prerelease=True)
        adapter.preflight()
        adapter.publish()
        self.assertFalse(api.item['draft'])
        self.assertFalse(api.item['prerelease'])
        self.assertEqual(api.item['make_latest'], 'true')

    def test_github_wrong_size_rejected_despite_matching_digest(self):
        m, folder = self.manifest()
        api = fixture.GitHubAPI(m)
        adapter = destinations.GitHub(m, folder, '', api)
        adapter.publish()
        api.assets['a.zip']['size'] += 1
        with self.assertRaisesRegex(common.ReleaseError, 'conflicting'):
            adapter.preflight()

    def test_github_requires_latest_response_to_match(self):
        m, folder = self.manifest()
        class API(fixture.GitHubAPI):
            def request(self, method, url, **kw):
                result = super().request(method, url, **kw)
                if url.endswith('/releases/latest'):
                    result['id'] = 999
                return result
        with self.assertRaisesRegex(common.ReleaseError, 'latest'):
            destinations.GitHub(m, folder, '', API(m)).publish()

    def test_app_installation_access_checks_repository_identity(self):
        m, folder = self.manifest()
        class API(fixture.GitHubAPI):
            wrong = False
            def request(self, method, url, **kw):
                if '/installation/repositories?' in url:
                    return {'repositories': [{'id': 99 if self.wrong else 42, 'full_name': 'retrocs-org/openfp', 'html_url': m['github']}]}
                result = super().request(method, url, **kw)
                if url.endswith('/repos/retrocs-org/openfp'):
                    result.pop('permissions')
                return result
        api = API(m)
        destinations.GitHub(m, folder, '', api).preflight()
        api.wrong = True
        with self.assertRaisesRegex(common.ReleaseError, 'installation access'):
            destinations.GitHub(m, folder, '', api).preflight()
        self.assertFalse(any(v != 'GET' for v, _ in api.events))

    def test_gitlab_creates_normal_current_release_and_verifies_latest(self):
        m, folder = self.manifest()
        api = fixture.GitLabAPI(m)
        adapter = destinations.GitLab(m, folder, '', api)
        adapter.publish()
        self.assertTrue(api.item['released_at'].endswith('Z'))
        self.assertNotIn('make_latest', api.item)
        self.assertNotIn('experimental', api.item)
        self.assertTrue(api.events[-1][1].endswith('/releases/permalink/latest'))
        adapter.publish()  # Existing releases are also selected as current, without replacing packages.
        self.assertTrue(any(v == 'PUT' and '/releases/' in u for v, u in api.events))

    def test_gitlab_requires_latest_and_rejects_upcoming(self):
        m, folder = self.manifest()
        class API(fixture.GitLabAPI):
            upcoming = False
            def request(self, method, url, **kw):
                result = super().request(method, url, **kw)
                if url.endswith('/releases/permalink/latest'):
                    result['tag_name'] = 'other'
                elif method == 'GET' and '/releases/' in url and result and self.upcoming:
                    result['upcoming_release'] = True
                return result
        api = API(m)
        with self.assertRaisesRegex(common.ReleaseError, 'latest'):
            destinations.GitLab(m, folder, '', api).publish()
        api.upcoming = True
        with self.assertRaisesRegex(common.ReleaseError, 'upcoming'):
            destinations.GitLab(m, folder, '', api).publish()


if __name__ == '__main__':
    unittest.main()
