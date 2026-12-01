#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Render the native Installer with a concrete, preservation-aware asset inventory."""
import argparse
from pathlib import Path
import re


def render(root):
    root = Path(root)
    template = (root / 'packaging/amiga/Install').read_text()
    paths = sorted([p.relative_to(root / 'data').as_posix() for p in (root / 'data/maps').glob('*.ofpmap')
                    if not re.search(r'^(size=huge|biome=scifi)(?:\s|$)', p.read_text(), re.M)] +
                   ['music/' + p.name for p in (root / 'data/music/amiga').glob('*.pcm')])
    # Maps are shipped in maps/catalog, keeping players' own map drawer separate.
    paths = [('maps/catalog/' + Path(p).name if p.startswith('maps/') else p) for p in paths]
    lines = []
    for folder in sorted({str(Path(p).parent) for p in paths} | {'maps', 'music'}):
        lines.append(f'(if (= (exists (tackon @default-dest "{folder}") (noreq)) 0) (makedir (tackon @default-dest "{folder}")))')
    for path in paths:
        if not re.fullmatch(r'[A-Za-z0-9_./-]+', path):
            raise ValueError('Unsafe installer asset path')
        folder = str(Path(path).parent)
        lines.append(f'(if (= (exists (tackon @default-dest "{path}") (noreq)) 0) (copyfiles (source "{path}") (dest (tackon @default-dest "{folder}")) (help "Keep existing maps and music; add missing bundled files.")))')
    marker = '; @BUNDLED_ASSETS@'
    if template.count(marker) != 1:
        raise ValueError('Missing installer asset marker')
    return template.replace(marker, '\n'.join(lines)).encode('ascii')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    args.output.write_bytes(render(args.root))
