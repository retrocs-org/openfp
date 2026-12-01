# SPDX-License-Identifier: MIT
"""Release notes, annotated tag identity and Aminet presentation rules."""
import hashlib
import re
import textwrap

from release_common import ReleaseError, require, run
from aminet_policy import (SHORT_DESCRIPTION, read_readme, validate_aminet_readme,
                           validate_aminet_short, validate_replaces)


def changelog_section(text, version):
    matches = list(re.finditer(r'^## (.+)$', text, re.M))
    for i, match in enumerate(matches):
        if re.match(re.escape(version) + r'(?:\s|$)', match.group(1)):
            return text[match.start():matches[i + 1].start() if i + 1 < len(matches) else len(text)].strip()
    raise ReleaseError('CHANGELOG.md has no section for ' + version)


def release_notes(text, changelog, version):
    text = text.strip()
    sections = [m.group(1).lower() for m in re.finditer(
        r'^## (Features|Installation|Source and licence|Version changelog)$', text, re.M | re.I)]
    require(sections == ['features', 'installation', 'source and licence', 'version changelog'],
            'Release notes need Features, Installation, Source and licence, and Version changelog sections in order')
    require(text.splitlines()[0] == '# OpenFP ' + version, 'Release notes must begin with the application and version')
    changes = changelog_section(changelog, version)
    require(re.split(r'^## Version changelog$', text, maxsplit=1, flags=re.M | re.I)[1].strip() == changes,
            'Release notes must include the complete current CHANGELOG.md section, without older versions')
    require(not re.search(r'github_pat_|gh[pousr]_|glpat-|/Users/|/private/|/home/|op://', text),
            'Release notes contain credential-like text or private paths')
    return text


def prepare_tag(root, commit, tag, message):
    if commit is None:
        return None  # An extracted tree may be prepared, but can never be published.
    exists = run(['git', 'tag', '--list', tag], root, capture=True).strip()
    if exists:
        ref = 'refs/tags/' + tag
        require(run(['git', 'cat-file', '-t', ref], root, capture=True).strip() == 'tag', 'Existing tag must be annotated')
        require(run(['git', 'rev-parse', ref + '^{commit}'], root, capture=True).strip() == commit, 'Existing tag points to another commit')
        content = run(['git', 'cat-file', 'tag', ref], root, capture=True)
        require(content.split('\n\n', 1)[-1].rstrip() == message.rstrip(), 'Existing tag annotation differs')
        oid = run(['git', 'rev-parse', ref], root, capture=True).strip()
    else:
        ident = run(['git', 'var', 'GIT_COMMITTER_IDENT'], root, capture=True).strip()
        content = 'object ' + commit + '\ntype commit\ntag ' + tag + '\ntagger ' + ident + '\n\n' + message.rstrip() + '\n'
        oid = run(['git', 'hash-object', '-t', 'tag', '--stdin'], root, capture=True, input_data=content.encode()).strip()
    return {'oid': oid, 'content': content}


def verify_tag(manifest):
    value = manifest.get('tag_object')
    require(isinstance(value, dict) and set(value) == {'oid', 'content'}, 'Missing prepared annotated tag object; prepare again')
    content = value['content'].encode()
    algorithm = hashlib.sha256 if len(manifest['commit']) == 64 else hashlib.sha1
    require(value['oid'] == algorithm(b'tag ' + str(len(content)).encode() + b'\0' + content).hexdigest(), 'Prepared tag object hash differs')
    require(value['content'].startswith('object ' + manifest['commit'] + '\ntype commit\ntag ' + manifest['tag'] + '\ntagger ') and
            value['content'].split('\n\n', 1)[-1].rstrip() == manifest['tag_message'].rstrip(), 'Prepared tag contents differ')


def aminet_readme(changelog, version, tag, uploader, author, repository, replaces=()):
    require(isinstance(uploader, str) and len(uploader) <= 254 and re.fullmatch(r"[A-Za-z0-9.!#$%&'*+/=?^_`{|}~-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}", uploader), 'Invalid Aminet uploader email')
    fields = [('Short', SHORT_DESCRIPTION), ('Author', author), ('Uploader', uploader),
              ('Type', 'game/actio'), ('Version', version), ('Architecture', 'm68k-amigaos >= 3.0.0'),
              ('Requires', 'AmigaOS 3.0+, 68040/68060, ECS, 2 MB Chip + 8 MB Fast RAM'),
              ('Distribution', 'Aminet'), ('URL', 'https://openfp.retrocs.org/')]
    replacements = validate_replaces(replaces)
    if replacements:
        fields.append(('Replaces', '; '.join(replacements)))
    lines = []
    for key, value in fields:
        require(value and not any(ord(c) < 32 or ord(c) > 126 for c in value), 'Aminet metadata must be single-line ASCII')
        lines.extend(textwrap.wrap(key + ':'.ljust(14 - len(key)) + value, width=76, subsequent_indent='              ', break_long_words=False, break_on_hyphens=False))
    lines += ['', 'OpenFP is an open-source overhead tank combat game.', '', 'FEATURES',
              '  Classic flag raids, soldier rescues and destructible bases.',
              '  Enhanced worlds, team modes, map editor and network play.',
              '  Native ECS graphics and two-player local split screen.', '', 'INSTALLATION',
              '  Unpack OpenFP.lha and open the included Install installer.',
              '  16 MB Fast RAM is recommended. Online play needs a TCP/IP stack.',
              '  HTTPS services need AmiSSL 4.10 or newer from the 4.x series.', '', 'SOURCE AND LICENCE',
              '  MIT licence; third-party assets retain their included notices.', '  ' + repository,
              '  Source tag: ' + tag, '', 'VERSION CHANGELOG']
    changes = changelog_section(changelog, version).splitlines()[1:]
    for line in changes:
        line = re.sub(r'^#{1,6}\s*', '', line).replace('`', '')
        line = re.sub(r'!?\[([^\]]+)\]\(([^)]+)\)', r'\1 (\2)', line)
        line = line.replace('**', '').replace('__', '')
        # Plain ASCII equivalents for punctuation in the project changelog.
        line = line.replace('\u2014', '-').replace('\u2013', '-').replace('\u2019', "'")
        require(line.isascii(), 'Changelog needs ASCII wording for Aminet')
        lines.extend(textwrap.wrap(line, width=74, initial_indent='  ', subsequent_indent='    ', break_long_words=False, break_on_hyphens=False) if line else [''])
    require(all(len(line) <= 76 for line in lines), 'Aminet readme contains an overlong field or URL')
    result = '\n'.join(lines).rstrip() + '\n'
    validate_aminet_readme(result, version=version)
    return result


if __name__ == '__main__':
    import argparse
    from pathlib import Path

    parser = argparse.ArgumentParser(description='Check Aminet readme rules before packaging or upload.')
    parser.add_argument('readme', type=Path)
    parser.add_argument('--local-package', action='store_true', help='Check a local package sidecar; require Uploader only for submission')
    args = parser.parse_args()
    try:
        validate_aminet_readme(read_readme(args.readme), require_uploader=not args.local_package)
    except (OSError, UnicodeError, ReleaseError) as exc:
        parser.exit(1, str(exc) + '\n')
