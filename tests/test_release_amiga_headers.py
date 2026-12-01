# SPDX-License-Identifier: MIT
"""Guard the pathname bytes that differ between Unix LHa and OLHa 0.4.4."""
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))
from amiga_archive import check_archive, members, normalize_archive, portable_bytes


def entry(name, payload=b'', method=b'-lh0-', level=0):
    header = bytearray(24 + len(name))
    header[0] = len(header) - 2
    header[2:7] = method
    struct.pack_into('<II', header, 7, len(payload), len(payload))
    header[19:22] = bytes((32, level, len(name)))
    header[22:22 + len(name)] = name
    struct.pack_into('<H', header, 22 + len(name), 0xCAFE)
    header[1] = sum(header[2:]) & 255
    return bytes(header) + payload


class HeaderTests(unittest.TestCase):
    def test_only_filename_separators_and_header_checksums_change(self):
        payload = bytes(range(256)) + b'-lh5-\xffnot-a-header'
        raw = entry(b'OpenFirePower\xff', method=b'-lhd-') + entry(b'OpenFirePower\xffbin\xffgame', payload) + b'\0'
        fixed = portable_bytes(raw)
        self.assertEqual(len(fixed), len(raw))
        self.assertEqual([m.name for m in members(fixed, portable=True)], [b'OpenFirePower/', b'OpenFirePower/bin/game'])
        allowed = set()
        for old, new in zip(members(raw), members(fixed)):
            allowed.add(old.offset + 1)
            allowed.update(old.offset + 22 + i for i, char in enumerate(old.name) if char == 255)
            self.assertEqual(raw[old.header_end:old.data_end], fixed[new.header_end:new.data_end])
            self.assertEqual(raw[old.header_end - 2:old.header_end], fixed[new.header_end - 2:new.header_end])
        self.assertTrue(all(a == b or i in allowed for i, (a, b) in enumerate(zip(raw, fixed))))
        self.assertEqual(portable_bytes(fixed), fixed)

    def test_nonportable_headers_are_rejected_by_the_release_check(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / 'test.lha'
            path.write_bytes(entry(b'OpenFirePower\xfffile', b'contents') + b'\0')
            with self.assertRaisesRegex(ValueError, 'separator'):
                check_archive(path)
            normalize_archive(path)
            self.assertEqual(check_archive(path)[0].name, b'OpenFirePower/file')

    def test_invalid_input_cannot_replace_the_original(self):
        raw = bytearray(entry(b'OpenFirePower\xfffile', b'contents') + b'\0')
        raw[1] ^= 1
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / 'bad.lha'; path.write_bytes(raw)
            with self.assertRaisesRegex(ValueError, 'checksum'):
                normalize_archive(path)
            self.assertEqual(path.read_bytes(), raw)

    def test_other_header_levels_must_not_be_silently_rewritten(self):
        for level in (1, 2, 3):
            with self.subTest(level=level), self.assertRaisesRegex(ValueError, 'level-0'):
                portable_bytes(entry(b'OpenFirePower/file', level=level) + b'\0')

    def test_unix_level_zero_extensions_are_rejected(self):
        raw = bytearray(entry(b'OpenFirePower/file'))
        raw.extend(b'U\x00' + bytes(10))
        raw[0] = len(raw) - 2
        raw[1] = sum(raw[2:]) & 255
        with self.assertRaisesRegex(ValueError, 'without extensions'):
            portable_bytes(bytes(raw) + b'\0')

    def test_unsafe_paths_and_amiga_case_collisions(self):
        for name in (b'/absolute', b'../outside', b'OpenFirePower\xff..\xffoutside', b'SYS:file', b'a\\b', b'a\0b', b'a//b', b'a/./b', b'file/'):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, 'pathname'):
                portable_bytes(entry(name) + b'\0')
        with self.assertRaisesRegex(ValueError, 'Duplicate'):
            portable_bytes(entry(b'OpenFirePower\xffFILE') + entry(b'OpenFirePower/file') + b'\0')

    def test_truncation_and_unexpected_data_are_rejected(self):
        raw = entry(b'OpenFirePower/file', b'payload') + b'\0'
        for damaged in (b'', b'\0', raw[:8], raw[:-4], raw[:-1], raw + b'garbage'):
            with self.subTest(size=len(damaged)), self.assertRaises(ValueError):
                portable_bytes(damaged)
        self.assertEqual(portable_bytes(raw + b'\0\0'), raw + b'\0\0')


if __name__ == '__main__':
    unittest.main()
