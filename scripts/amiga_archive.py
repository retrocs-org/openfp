#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Validate Amiga release LHAs and normalize only level-0 pathname separators."""
import argparse
import os
from pathlib import Path
import stat
import struct
import tempfile
from typing import NamedTuple


class Member(NamedTuple):
    offset: int
    header_end: int
    data_end: int
    name: bytes
    method: bytes


def members(data, *, portable=False):
    """Walk checked level-0 headers, skipping compressed data by its stored size."""
    result, seen, offset = [], set(), 0
    while offset < len(data) and data[offset]:
        length = data[offset] + 2
        end = offset + length
        if length < 24 or end > len(data):
            raise ValueError('Truncated LHA header')
        header = data[offset:end]
        if header[20] != 0:
            raise ValueError('Amiga release archives require level-0 LHA headers')
        if sum(header[2:]) & 255 != header[1]:
            raise ValueError('Invalid LHA header checksum')
        if header[2:7] not in (b'-lh0-', b'-lh5-', b'-lhd-'):
            raise ValueError('Amiga release archives require LH0, LH5 or directory entries')
        size = header[21]
        if not size or 22 + size + 2 > len(header):
            raise ValueError('Invalid LHA filename length or missing file CRC')
        if len(header) != 24 + size:
            raise ValueError('Amiga release archives require generic level-0 headers without extensions')
        name = header[22:22 + size]
        normalized = name.replace(b'\xff', b'/')
        if portable and normalized != name:
            raise ValueError('Nonportable LHA pathname separator (0xFF); rebuild the Amiga archive')
        directory = header[2:7] == b'-lhd-'
        parts = normalized.rstrip(b'/').split(b'/')
        if (normalized.startswith(b'/') or b'\\' in normalized or b':' in normalized or
                any(c < 32 or c == 127 for c in normalized) or
                any(p in (b'', b'.', b'..') for p in parts) or
                (normalized.endswith(b'/') and not directory)):
            raise ValueError('Unsafe LHA member pathname')
        key = normalized.rstrip(b'/').lower()
        if key in seen:
            raise ValueError('Duplicate LHA pathname on AmigaOS')
        seen.add(key)
        packed = struct.unpack_from('<I', header, 7)[0]
        if directory and packed:
            raise ValueError('Directory entry contains packed data')
        data_end = end + packed
        if data_end > len(data):
            raise ValueError('Truncated LHA member data')
        result.append(Member(offset, end, data_end, name, header[2:7]))
        offset = data_end
    if not result:
        raise ValueError('Empty LHA archive')
    if offset == len(data) or any(data[offset:]):
        raise ValueError('Missing LHA end marker or unexpected trailing data')
    return result


def portable_bytes(data):
    """Keep compressed bytes, file CRCs, sizes and metadata exactly as written."""
    output = bytearray(data)
    for member in members(data):
        start = member.offset + 22
        output[start:start + len(member.name)] = member.name.replace(b'\xff', b'/')
        output[member.offset + 1] = sum(output[member.offset + 2:member.header_end]) & 255
    result = bytes(output)
    members(result, portable=True)
    return result


def check_archive(path):
    path = Path(path)
    if path.is_symlink():
        raise ValueError('Linked Amiga archive')
    return members(path.read_bytes(), portable=True)


def normalize_archive(path):
    path = Path(path)
    if path.is_symlink():
        raise ValueError('Linked Amiga archive')
    original = path.read_bytes()
    normalized = portable_bytes(original)  # Validate everything before writing.
    if normalized != original:
        mode = stat.S_IMODE(path.stat().st_mode)
        fd, name = tempfile.mkstemp(prefix='.amiga-lha-', dir=path.parent)
        try:
            with os.fdopen(fd, 'wb') as stream:
                stream.write(normalized)
            os.chmod(name, mode)
            os.replace(name, path)
        finally:
            if os.path.exists(name):
                os.unlink(name)
    return members(normalized, portable=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=('normalize', 'check'))
    parser.add_argument('archive', type=Path)
    args = parser.parse_args()
    try:
        entries = normalize_archive(args.archive) if args.action == 'normalize' else check_archive(args.archive)
    except (ValueError, OSError) as error:
        parser.exit(1, f'Amiga archive check failed: {error}\n')
    print(f'Amiga archive: {len(entries)} generic level-0 headers with portable slash paths')


if __name__ == '__main__':
    main()
