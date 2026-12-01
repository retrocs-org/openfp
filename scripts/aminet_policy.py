# SPDX-License-Identifier: MIT
"""Project-specific checks for Aminet's upload and linked readme rules."""
from datetime import datetime, timedelta, timezone
from email.utils import parsedate_to_datetime
import os
from pathlib import Path
import re
from urllib.error import HTTPError, URLError
from urllib.request import Request, urlopen

from amiga_archive import check_archive
from release_common import ReleaseError, regular, require, run

SHORT_DESCRIPTION = 'Overhead tank combat and rescue missions'
ARCHIVE_NAME = 'OpenFP.lha'
README_NAME = 'OpenFP.readme'
EMAIL = r"[A-Za-z0-9.!#$%&'*+/=?^_`{|}~-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}"


def validate_aminet_short(readme):
    headers = re.split(r'\r?\n\r?\n', readme, maxsplit=1)[0].splitlines()
    matches = [i for i, line in enumerate(headers) if line.startswith('Short:')]
    require(len(matches) == 1, 'Aminet readme needs exactly one Short: header')
    index = matches[0]
    value = headers[index][len('Short:'):].strip(' \t')
    require(value and all(32 <= ord(c) <= 126 for c in value),
            'Aminet Short: description must be non-empty, single-line ASCII')
    require(len(value) <= 40, 'Aminet Short: description exceeds 40 characters (' + str(len(value)) + ')')
    require(index + 1 == len(headers) or not headers[index + 1][:1].isspace(),
            'Aminet Short: description must fit on one line, without continuation')


def validate_filename(name):
    require(isinstance(name, str) and 1 <= len(name) <= 30 and
            re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9._-]*', name),
            'Aminet filenames must be at most 30 characters and use letters, digits, dots, underscores or hyphens')


def validate_replaces(paths):
    require(isinstance(paths, (list, tuple)) and len(paths) <= 16 and
            all(isinstance(p, str) for p in paths) and len(set(paths)) == len(paths),
            'Aminet replaces must be a distinct list of at most 16 archive paths')
    for path in paths:
        require(re.fullmatch(r'[a-z0-9]+/[a-z0-9]+/[A-Za-z0-9][A-Za-z0-9._-]*\.lha', path),
                'Use exact category/subdirectory/archive.lha paths for Aminet replaces, without wildcards')
        validate_filename(path.rsplit('/', 1)[1])
        require(path != 'game/actio/' + ARCHIVE_NAME,
                'Same-name Aminet updates replace the current entry automatically; omit it from replaces')
    return list(paths)


def validate_aminet_readme(readme, *, version=None, require_uploader=True):
    require(isinstance(readme, str) and readme and readme.endswith('\n') and
            all(c == '\n' or 32 <= ord(c) <= 126 for c in readme),
            'Aminet readme must use printable ASCII and LF line endings only')
    require(all(len(line) <= 78 for line in readme.splitlines()), 'Aminet readme lines must not exceed 78 characters')
    validate_aminet_short(readme)
    require(readme.startswith('Short:'), 'Aminet Short: must be the first line')
    head, separator, body = readme.partition('\n\n')
    require(separator and body.strip(), 'Aminet headers must be followed by a blank line and a description')
    fields, seen, last = {}, set(), None
    for line in head.splitlines():
        if line.startswith(' '):
            require(last is not None, 'Unexpected Aminet header continuation')
            fields[last] += ' ' + line.strip()
        else:
            match = re.fullmatch(r'([A-Za-z][A-Za-z0-9-]*): *(\S.*)', line)
            require(match is not None, 'Invalid or empty Aminet readme header')
            key, value = match.groups()
            require(key.lower() not in seen, 'Duplicate Aminet readme header: ' + key)
            seen.add(key.lower())
            fields[key], last = value.rstrip(), key
    required = {'Short', 'Type', 'Architecture', 'Version'} | ({'Uploader'} if require_uploader else set())
    require(required <= fields.keys(), 'Missing mandatory Aminet readme headers: ' + ', '.join(sorted(required - fields.keys())))
    if 'Uploader' in fields:
        require(re.fullmatch(EMAIL + r'(?: \([^\r\n]+\))?', fields['Uploader']), 'Aminet Uploader: needs a readable email address')
    require(fields['Type'] == 'game/actio', 'OpenFP Aminet Type: must be game/actio')
    require(fields['Architecture'] == 'm68k-amigaos >= 3.0.0', 'OpenFP Aminet Architecture: must describe the compiled m68k AmigaOS binary')
    for key in ('Short', 'Kurz'):
        if key not in fields:
            continue
        require(len(fields[key]) <= 40, 'Aminet ' + key + ': description exceeds 40 characters')
        require(not re.search(r'\b(?:openfp|openfirepower|amiga(?:os)?|m68k|v?\d+\.\d+(?:\.\d+)*)\b', fields[key], re.I),
                'Aminet ' + key + ': must describe the game without its filename, version or target platform')
    if 'Distribution' in fields:
        require(fields['Distribution'] in ('Aminet', 'NoCD'), 'Invalid Aminet Distribution: value')
    if version is not None:
        require(fields['Version'] == version, 'Aminet Version: differs from the prepared release')
    if 'Replaces' in fields:
        validate_replaces([p.strip() for p in fields['Replaces'].split(';')])
    return fields


def read_readme(path):
    try:
        # read_text() would silently translate CRLF, hiding a formatting violation.
        return regular(path).read_bytes().decode('ascii')
    except (UnicodeError, OSError) as exc:
        raise ReleaseError('Cannot read the ASCII Aminet readme') from exc


def validate_submission(folder, version, replaces=()):
    folder = Path(folder)
    require({p.name for p in folder.iterdir()} == {ARCHIVE_NAME, README_NAME},
            'Aminet submission must contain only the same-case OpenFP.lha/OpenFP.readme pair')
    for name in (ARCHIVE_NAME, README_NAME):
        validate_filename(name)
        regular(folder / name)
    fields = validate_aminet_readme(read_readme(folder / README_NAME), version=version)
    require(fields.get('Replaces', '') == '; '.join(validate_replaces(replaces)), 'Aminet Replaces: differs from the prepared release')
    return fields


def validate_archive(path):
    try:
        entries = check_archive(path)
    except (OSError, ValueError) as exc:
        raise ReleaseError('Invalid Aminet LHA: ' + str(exc)) from exc
    fixed = {'OpenFirePower.info'} | {'OpenFirePower/' + n for n in
             ('Install', 'Install.info', 'ReadMe', 'ReadMe.info', 'LICENSE', 'Credits', 'ThirdPartyNotices')}
    fixed |= {'OpenFirePower/bin/ECS/' + n + suffix for n in
              ('OpenFirePower', 'OpenFirePowerOnline') for suffix in ('', '.info')}
    names = set()
    for entry in entries:
        require(entry.name.isascii(), 'Aminet archive paths must be ASCII')
        name = entry.name.decode('ascii')
        if entry.method == b'-lhd-':
            require(name.rstrip('/') in ('OpenFirePower', 'OpenFirePower/bin', 'OpenFirePower/bin/ECS',
                                         'OpenFirePower/maps', 'OpenFirePower/maps/catalog', 'OpenFirePower/music'),
                    'Unexpected Aminet archive directory: ' + name)
            continue
        require(name in fixed or re.fullmatch(r'OpenFirePower/(?:maps/catalog/[A-Za-z0-9_.-]+\.ofpmap|music/[A-Za-z0-9_.-]+\.pcm)', name),
                'Unexpected Aminet payload; review redistribution rights before changing the allowlist: ' + name)
        names.add(name)
    require(fixed <= names, 'Aminet archive lacks required game, installer or licence/credit files')
    # Header checks alone do not verify the stored file CRCs. Use Unix LhA too.
    run([os.environ.get('LHA', 'lha'), 't', str(Path(path).resolve())], Path(path).parent, capture=True)


def published_metadata(path):
    """Read existing public metadata; HTTP 404 alone means no previous entry."""
    require(re.fullmatch(r'[a-z0-9]+/[a-z0-9]+/[A-Za-z0-9][A-Za-z0-9._-]*\.lha', path), 'Invalid Aminet metadata path')
    url = 'https://aminet.net/' + path[:-4] + '.readme'
    try:
        request = Request(url, headers={'User-Agent': 'OpenFP-release', 'Cache-Control': 'no-cache'})
        with urlopen(request, timeout=30) as response:
            raw = response.read(128 * 1024 + 1)
            require(len(raw) <= 128 * 1024, 'Oversized published Aminet readme')
            match = re.search(rb'^Version: *([^\r\n]+)', raw, re.M)
            require(match is not None, 'Published Aminet entry lacks Version:; inspect it before updating')
            value = response.headers.get('Last-Modified')
            require(value, 'Published Aminet entry has no update date; inspect it before updating')
            modified = parsedate_to_datetime(value)
            require(modified is not None and modified.tzinfo is not None, 'Invalid published Aminet update date')
            return {'version': match.group(1).decode('ascii').strip(), 'modified': modified}
    except HTTPError as exc:
        if exc.code == 404:
            return None
        raise ReleaseError('Cannot check the previous Aminet entry; no upload was attempted') from exc
    except (OSError, URLError, UnicodeError, ValueError) as exc:
        raise ReleaseError('Cannot check the previous Aminet entry; no upload was attempted') from exc


def validate_update(previous, version, now=None):
    if previous is None:
        return
    require(previous['version'] != version, 'Aminet updates need a different Version: from the existing entry')
    now = now or datetime.now(timezone.utc)
    require(now - previous['modified'] >= timedelta(days=7),
            'Keep Aminet updates at least seven days apart; review the existing entry before submitting')
