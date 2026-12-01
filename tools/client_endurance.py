#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Prepare an isolated private server, or compare real-client endurance CSVs."""
import argparse
import csv
import json
from collections import defaultdict
from pathlib import Path
import shutil
import sys

ROOT = Path(__file__).resolve().parents[1]
FIELDS = {'platform', 'revision', 'cycle', 'event', 'assignment', 'seed', 'world',
          'match_hash', 'tick', 'checksum', 'rtt_ms', 'memory', 'aux_memory'}
REQUIRED = {'lobby', 'started', 'disconnect', 'rejoined', 'checkpoint', 'ended', 'completed', 'closed'}
NORMAL = REQUIRED | {'memory'}


def prepare(directory, clients=3, minutes=1, port=29871, maps=()):
    directory = Path(directory).resolve()
    if any(c in str(directory) for c in '\n\r,#'):
        raise ValueError('Choose a directory without newlines, commas or #')
    directory.mkdir(parents=True, exist_ok=True)
    config = directory / 'server.cfg'
    if config.exists():
        raise ValueError(f'{config} already exists; choose a new directory')
    if not maps and clients <= 4:
        maps = [ROOT / 'data/maps/ctf-rustwater.ofpmap', ROOT / 'data/maps/dm-ice-box.ofpmap',
                ROOT / 'data/maps/ctf-small-hours.ofpmap']
        if clients == 2:
            maps.insert(0, ROOT / 'data/maps/classic/dust-crossing.ofpmap')
    paths = []
    for index, source in enumerate(maps):
        source = Path(source).resolve()
        text = source.read_text()
        if not text.startswith('OFPMAP '):
            raise ValueError(f'{source} is not an OpenFP map')
        header = dict(line.split('=', 1) for line in text.split('\ntiles', 1)[0].splitlines() if '=' in line)
        if int(header.get('players', '8')) < clients:
            raise ValueError(f'{source} has fewer places than the required clients')
        target = directory / f'map-{index:02d}.ofpmap'
        shutil.copyfile(source, target)
        paths.append(str(target))
    lines = [
        '# Private endurance server. Keep this separate from your public service.',
        'name = OpenFP endurance', f'port = {port}', 'public = no', 'listing_url =',
        'share_matches = no', 'share_replays = no', 'webhook_url =', 'stun_server =',
        'database =', 'chat_log = no', f'log_file = {directory / "server.log"}',
        'log_level = info', 'auto_start = yes', f'min_players = {clients}',
        f'max_players = {max(4, clients)}', 'max_per_address = 8', 'countdown = 3',
        'allow_bots = yes', 'fill_bots = yes', 'bot_level = normal', 'mode = versus',
        'world = desert', 'map_size = huge', f'time_limit = {minutes}', 'lives = unlimited',
        'on_time_up = points', 'modes = flag, deathmatch', 'rotation = order',
        f'maps = {", ".join(paths)}',
    ]
    config.write_text('\n'.join(lines) + '\n')
    return config


def analyze(paths, required_platforms=(), min_cycles=1):
    errors, warnings, clients = [], [], []
    snapshots, setups = {}, {}
    common, common_checkpoints = None, None
    platforms = set()
    for path in map(Path, paths):
        with path.open(newline='') as stream:
            reader = csv.DictReader(stream)
            if set(reader.fieldnames or ()) != FIELDS:
                raise ValueError(f'{path}: invalid CSV header')
            rows = list(reader)
        if not rows:
            errors.append(f'{path.name}: empty report')
            continue
        identities = {(row['platform'], row['revision']) for row in rows}
        if len(identities) != 1:
            errors.append(f'{path.name}: platform/revision changed within the report')
        platform, revision = rows[0]['platform'], rows[0]['revision']
        platforms.add(platform)
        groups = defaultdict(list)
        client_checkpoints = set()
        for row in rows:
            for field in ('cycle', 'assignment', 'seed', 'world', 'tick', 'memory', 'aux_memory'):
                row[field] = int(row[field])
            if row['event'] not in NORMAL:
                errors.append(f'{path.name}: cycle {row["cycle"]}: {row["event"]}')
            groups[row['cycle']].append(row)
            if row['event'] in ('started', 'rejoined', 'checkpoint', 'ended'):
                # Assignments identify a player's seat, not a shared match.
                # A server chooses one random seed per match for every client.
                assignment = row['seed']
                setup = (row['seed'], row['world'], row['match_hash'])
                if assignment in setups and setups[assignment] != setup:
                    errors.append(f'{path.name}: seed {assignment} world/map/setup mismatch')
                setups[assignment] = setup
            if row['event'] == 'checkpoint':
                key = (row['seed'], row['tick'])
                client_checkpoints.add(key)
                previous = snapshots.get(key)
                if previous and previous[0] != row['checksum']:
                    errors.append(f'{path.name}: checksum differs at match {key[0]}, tick {key[1]} from {previous[1]}')
                snapshots[key] = (row['checksum'], path.name)
        completed, closed, assignments = 0, [], set()
        previous_assignment = None
        for cycle, items in sorted(groups.items()):
            events = [row['event'] for row in items]
            missing = REQUIRED - set(events)
            if missing:
                errors.append(f'{path.name}: cycle {cycle} missing {", ".join(sorted(missing))}')
            else:
                positions = [events.index(event) for event in ('started', 'disconnect', 'rejoined', 'ended', 'completed', 'closed')]
                if positions != sorted(positions):
                    errors.append(f'{path.name}: cycle {cycle} has events out of order')
                completed += 1
            starts = [row for row in items if row['event'] == 'started']
            if starts:
                assignment = starts[0]['assignment']
                if assignment == previous_assignment:
                    errors.append(f'{path.name}: cycle {cycle} reused the preceding match')
                previous_assignment = assignment
                assignments.add(starts[0]['seed'])
            closed.extend(row for row in items if row['event'] == 'closed')
        if completed < min_cycles:
            errors.append(f'{path.name}: {completed} completed cycles; need {min_cycles}')
        common = assignments if common is None else common & assignments
        common_checkpoints = client_checkpoints if common_checkpoints is None else common_checkpoints & client_checkpoints
        # Warm up two cycles. A persistent trend is a prompt to investigate, not proof of a leak.
        samples = closed[2:]
        for field, label in [('memory', 'Chip RAM' if platform == 'amigaos' else 'resident memory'),
                             ('aux_memory', 'Fast RAM' if platform == 'amigaos' else 'SDL allocations')]:
            values = [row[field] for row in samples]
            if len(values) >= 5 and all(value > 0 for value in values):
                delta = values[-1] - values[0]
                suspicious = delta < -65536 if platform == 'amigaos' else delta > (1024 if field == 'memory' else 32)
                growing = all(a >= b for a, b in zip(values, values[1:])) if platform == 'amigaos' else all(a <= b for a, b in zip(values, values[1:]))
                if suspicious and growing:
                    warnings.append(f'{path.name}: persistent {label} trend after warmup ({delta:+d}); investigate')
        clients.append(dict(file=str(path), platform=platform, revision=revision, completed_cycles=completed,
                            memory_first=closed[0]['memory'] if closed else None,
                            memory_last=closed[-1]['memory'] if closed else None))
    missing = set(required_platforms) - platforms
    if missing:
        errors.append('Missing real-client reports: ' + ', '.join(sorted(missing)))
    if len(clients) > 1 and not common:
        errors.append('No match was shared by all clients; run them together on the same server')
    if len(clients) > 1 and not common_checkpoints:
        errors.append('No simulation checkpoint was shared by all clients; checksums could not be compared')
    if len({c['revision'] for c in clients}) > 1:
        warnings.append('Clients have different source revisions; rebuild all before comparing results')
    return dict(ok=not errors, clients=clients, shared_matches=len(common or ()),
                compared_checkpoints=len(common_checkpoints or ()),
                errors=list(dict.fromkeys(errors)), warnings=warnings)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    prep = commands.add_parser('prepare', help='write an isolated private server configuration and map rotation')
    prep.add_argument('directory', type=Path)
    prep.add_argument('--clients', type=int, choices=range(2, 9), default=3)
    prep.add_argument('--minutes', type=int, choices=range(1, 31), default=1)
    prep.add_argument('--port', type=int, default=29871)
    prep.add_argument('--map', action='append', type=Path, default=[])
    report = commands.add_parser('report', help='compare CSVs from clients that ran together')
    report.add_argument('csv', nargs='+', type=Path)
    report.add_argument('--require-platforms', nargs='+', default=[])
    report.add_argument('--min-cycles', type=int, default=1)
    args = parser.parse_args(argv)
    try:
        if args.command == 'prepare':
            if not 1 <= args.port <= 65535:
                parser.error('port must be 1..65535')
            print(prepare(args.directory, args.clients, args.minutes, args.port, args.map))
            return 0
        if args.min_cycles < 1:
            parser.error('min-cycles must be positive')
        result = analyze(args.csv, args.require_platforms, args.min_cycles)
        print(json.dumps(result, indent=2))
        return 0 if result['ok'] else 1
    except (OSError, ValueError, KeyError) as exc:
        parser.error(str(exc))


if __name__ == '__main__':
    sys.exit(main())
