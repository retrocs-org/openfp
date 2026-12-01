# SPDX-License-Identifier: MIT
"""Immutable upload copies and independent preparation for later Aminet submission."""
import hashlib
import shutil
from pathlib import Path

from release_assets import package_name
from release_common import atomic, canonical, read_json, regular, require, run, sha
from release_policy import aminet_readme, verify_tag
from aminet_policy import validate_replaces, validate_submission


def verify_files(folder, files, sizes):
    require(folder.is_dir() and not folder.is_symlink(), 'Missing release folder')
    require({p.name for p in folder.iterdir()} == set(files), 'Missing or unexpected staged files')
    for name, digest in files.items():
        require(Path(name).name == name and name not in ('.', '..'), 'Invalid asset name')
        path = regular(folder / name)
        require(sha(path) == digest and path.stat().st_size == sizes[name], 'Staged release file changed: ' + name)


def publication_stage(manifest, folder, work):
    dest = work / 'publication' / 'files'
    saved = work / 'publication' / 'manifest.json'
    if saved.exists():
        require(read_json(saved) == manifest, 'Retained publication belongs to another manifest')
        verify_files(dest, manifest['files'], manifest['sizes'])
        return dest
    require(not dest.exists(), 'Incomplete publication stage; preserve it and inspect before recovery')
    temp = work / 'publication.pending'
    require(not temp.exists() and not (work / 'publication').exists(), 'Incomplete publication stage; preserve it before recovery')
    temp.mkdir(parents=True)
    (temp / 'files').mkdir()
    for name in manifest['files']:
        shutil.copy2(regular(folder / name), temp / 'files' / name)
    verify_files(temp / 'files', manifest['files'], manifest['sizes'])
    atomic(temp / 'manifest.json', canonical(manifest))
    temp.rename(dest.parent)
    return dest


def prepare_aminet_pair(folder, lha, changelog, manifest, uploader, author, replaces=()):
    folder.mkdir(parents=True, exist_ok=True)
    require(not folder.is_symlink() and not any(p.is_symlink() for p in folder.parents), 'Symlinked Aminet stage')
    require({p.name for p in folder.iterdir()} <= {'OpenFP.lha', 'OpenFP.readme'}, 'Unknown Aminet staging files')
    atomic(folder / 'OpenFP.lha', regular(lha).read_bytes())
    replacements = validate_replaces(replaces)
    text = aminet_readme(changelog, manifest['version'], manifest['tag'], uploader, author, manifest['github'], replacements)
    atomic(folder / 'OpenFP.readme', text.encode('ascii'))
    validate_submission(folder, manifest['version'], replacements)
    return {'uploader': uploader, 'author': author, 'replaces': replacements, 'host': 'main.aminet.net', 'directory': '/new',
            'files': {n: sha(folder / n) for n in ('OpenFP.lha', 'OpenFP.readme')}}


def prepare_existing(root, work, cfg, tag=None, uploader=None):
    original = read_json(work / 'publication' / 'manifest.json')
    receipt = read_json(work / 'receipt.json')
    require(receipt.get('manifest_sha256') == hashlib.sha256(canonical(original)).hexdigest() and
            set(receipt.get('completed', [])) & {'github', 'gitlab'}, 'A verified repository publication receipt is required')
    require(tag is None or tag == original['tag'], 'Requested tag differs from the published release')
    verify_tag(original)
    require(run(['git', 'rev-parse', 'refs/tags/' + original['tag']], root, capture=True).strip() == original['tag_object']['oid'], 'Published tag changed or is unavailable locally')
    source = work / 'publication' / 'files'
    verify_files(source, original['files'], original['sizes'])
    dest = work / 'aminet-existing'
    require(not (dest / 'receipt.json').exists() and not (dest / 'aminet-receipt.json').exists(), 'Preserve existing Aminet receipts; no files were replaced')
    changes = run(['git', 'show', original['commit'] + ':CHANGELOG.md'], root, capture=True)
    contact = uploader or cfg['aminet']['uploader']
    m = {k: original[k] for k in ('version', 'commit', 'tag', 'tag_message', 'tag_object', 'github', 'github_git', 'gitlab', 'gitlab_git', 'title')}
    m.update(schema=2, kind='aminet-existing', publication_sha256=hashlib.sha256(canonical(original)).hexdigest())
    lha = package_name('client', 'amigaos', 'm68k', original['version'], 'lha')
    require(lha in original['files'], 'Published release has no Amiga runtime archive')
    m['aminet'] = prepare_aminet_pair(dest / 'files', source / lha, changes, m, contact, cfg['aminet']['author'], cfg['aminet']['replaces'])
    m['files'] = m['aminet']['files']
    m['sizes'] = {n: (dest / 'files' / n).stat().st_size for n in m['files']}
    atomic(dest / 'manifest.json', canonical(m))
    return m


def verify_existing(root, work, manifest):
    original = read_json(work / 'publication' / 'manifest.json')
    receipt = read_json(work / 'receipt.json')
    digest = hashlib.sha256(canonical(original)).hexdigest()
    require(manifest.get('publication_sha256') == digest == receipt.get('manifest_sha256') and
            set(receipt.get('completed', [])) & {'github', 'gitlab'}, 'Original publication record differs')
    verify_files(work / 'publication' / 'files', original['files'], original['sizes'])
    require(all(manifest[k] == original[k] for k in ('version', 'commit', 'tag', 'tag_message', 'tag_object', 'github', 'github_git', 'gitlab', 'gitlab_git', 'title')), 'Aminet release identity changed')
    verify_tag(manifest)
    require(run(['git', 'rev-parse', 'refs/tags/' + manifest['tag']], root, capture=True).strip() == manifest['tag_object']['oid'], 'Published tag changed')
    verify_files(work / 'aminet-existing' / 'files', manifest['files'], manifest['sizes'])
    lha = package_name('client', 'amigaos', 'm68k', original['version'], 'lha')
    require(manifest['files']['OpenFP.lha'] == original['files'][lha] and manifest['files'] == manifest['aminet']['files'], 'Aminet runtime differs from published archive')
    changes = run(['git', 'show', original['commit'] + ':CHANGELOG.md'], root, capture=True)
    a = manifest['aminet']
    require(a.get('host') == 'main.aminet.net' and a.get('directory') == '/new', 'Aminet destination changed')
    expected = aminet_readme(changes, original['version'], original['tag'], a['uploader'], a['author'], original['github'], a.get('replaces', []))
    require((work / 'aminet-existing/files/OpenFP.readme').read_bytes() == expected.encode('ascii'), 'Aminet readme differs from tagged documentation')
