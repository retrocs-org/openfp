# SPDX-License-Identifier: MIT
"""Direct, side-swapped policy matches. Engine output is data, never a command."""
import concurrent.futures
import csv
import hashlib
import json
from pathlib import Path
import queue
import random
import shutil
import signal
import subprocess
import threading
import time


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def summarize(records, with_intervals=True):
    complete = [r for r in records if r['status'] == 'ok' and len(r['games']) == 2]
    groups = {}
    for row in complete:
        for group in ('all', row['goal']):
            groups.setdefault(group, []).append(row)
    result = {}
    for name, rows in sorted(groups.items()):
        scores = []; clusters = {}; wins = losses = draws = natural = 0
        for row in rows:
            score = 0
            for game in row['games']:
                value = .5 if game['result']['winner'] < 0 else float(game['result']['winner'] == game['candidate_team'])
                score += value; wins += value == 1; losses += value == 0; draws += value == .5
                natural += not game['result']['time_up']
            scores.append(score / 2)
            clusters.setdefault((row.get('map_sha256',row.get('map')),row.get('seed')),[]).append(score/2)
        ci = None
        if with_intervals and len(clusters) >= 2:
            rng=random.Random(7919); units=[(sum(v),len(v)) for v in clusters.values()]; draws_ci=[]
            for _ in range(4000):
                sample=rng.choices(units,k=len(units));draws_ci.append(sum(v[0] for v in sample)/sum(v[1] for v in sample))
            draws_ci.sort();ci=[draws_ci[100],draws_ci[3900]]
        result[name] = dict(pairs=len(rows), games=2 * len(rows), candidate_wins=wins, baseline_wins=losses,
                            draws=draws, natural_finishes=natural, candidate_score=sum(scores)/len(scores),
                            paired_bootstrap_95=ci, uncertainty_clusters=len(clusters))
    result.setdefault('all', dict(pairs=0, games=0, candidate_wins=0, baseline_wins=0, draws=0,
                                 natural_finishes=0, candidate_score=None, paired_bootstrap_95=None, uncertainty_clusters=0))
    return result


def report(folder, records, with_intervals=True):
    summary = summarize(records, with_intervals)
    lines = ['# Direct AI policy comparison', '',
             'Candidate and baseline play each other twice per map/seed/mode/preset/difficulty, swapping sides.',
             'Each engine keeps its own AI memory/random stream; both simulate the same official commands at the normal tank update point.',
             'Simulation checksums are compared during each game. Incompatible or incomplete pairs are excluded, never counted as draws.',
             'Score is wins plus half of draws, divided by games. Intervals resample whole map/seed clusters, keeping paired sides and repeated modes/presets/difficulties together (4,000 fixed-seed samples).',
             'A small or unrepresentative map/seed sample cannot establish general playing strength. These are offline bot comparisons, not human skill estimates.', '',
             '| Mode | Pairs | Candidate wins | Baseline wins | Draws | Candidate score | Paired 95% interval |',
             '|---|---:|---:|---:|---:|---:|---|']
    for name, values in summary.items():
        ci = values['paired_bootstrap_95']; score = values['candidate_score']
        lines.append(f"| {name} | {values['pairs']} | {values['candidate_wins']} | {values['baseline_wins']} | {values['draws']} | "
                     + ('unavailable' if score is None else f'{score:.1%}') + ' | '
                     + (('needs two map/seed clusters' if with_intervals else 'computed when run ends') if ci is None else f'{ci[0]:.1%}–{ci[1]:.1%}') + ' |')
    incomplete = [r for r in records if r['status'] != 'ok']
    lines += ['', f'Incomplete/error pairs: {len(incomplete)}.', '',
              'Inspect results.jsonl for commands, seeds, checksums, per-side diagnostic metrics and replay paths.',
              'Intent/stall metrics come from the engine controlling that side; physics and match results must agree.', '']
    fields=['pair','pair_status','map','mode','profile','level','seed','candidate_team','winner','time_up','ticks','candidate_score','candidate_stalls','baseline_stalls','candidate_rescued','baseline_rescued']
    with (folder/'matches.csv').open('w',newline='') as output:
        writer=csv.DictWriter(output,fieldnames=fields);writer.writeheader()
        for row in records:
            for game in row['games']:
                result=game['result'];team=game['candidate_team'];other=1-team;winner=result['winner']
                score=.5 if winner<0 else float(winner==team)
                writer.writerow(dict(pair=row['id'],pair_status=row['status'],map=row['map'],mode=row['goal'],profile=row['profile'],level=row['level'],seed=row['seed'],candidate_team=team,winner=winner,time_up=result['time_up'],ticks=result['ticks'],candidate_score=score if row['status']=='ok' else '',candidate_stalls=result['teams'][team].get('stall_episodes'),baseline_stalls=result['teams'][other].get('stall_episodes'),candidate_rescued=result['teams'][team].get('rescued'),baseline_rescued=result['teams'][other].get('rescued')))
    (folder/'comparison.json').write_text(json.dumps(summary, indent=2)+'\n')
    (folder/'report.md').write_text('\n'.join(lines))
    return summary


class Peer:
    def __init__(self, command, error_file):
        self.process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=error_file, text=True, bufsize=1)
        self.lines = queue.Queue(2); self.closed = threading.Event()
        self.reader = threading.Thread(target=self.read, daemon=True); self.reader.start()

    def read(self):
        try:
            while not self.closed.is_set():
                line = self.process.stdout.readline(8193)
                if not line:
                    value = EOFError('policy engine ended (both builds must support --policy-team)')
                elif len(line) > 8192:
                    value = ValueError('oversized policy output')
                else:
                    try: value = json.loads(line)
                    except (ValueError, TypeError): value = ValueError('invalid policy output')
                while not self.closed.is_set():
                    try: self.lines.put(value, timeout=.1); break
                    except queue.Full: pass
                if isinstance(value, Exception): return
        except (OSError, ValueError):
            pass

    def receive(self, stop, deadline):
        while not stop.is_set() and time.monotonic() < deadline:
            try:
                value = self.lines.get(timeout=min(.1, max(.001, deadline-time.monotonic())))
                if isinstance(value, Exception): raise value
                if not isinstance(value, dict): raise ValueError('policy output must be an object')
                return value
            except queue.Empty: pass
        raise TimeoutError('time budget or cancellation reached')

    def send(self, buttons):
        self.process.stdin.write(str(buttons)+'\n'); self.process.stdin.flush()

    def close(self):
        self.closed.set()
        if self.process.poll() is None:
            self.process.terminate()
            try: self.process.wait(timeout=.5)
            except subprocess.TimeoutExpired: self.process.kill(); self.process.wait(timeout=2)
        self.process.stdin.close(); self.process.stdout.close(); self.reader.join(timeout=1)


def compete(candidate, baseline, options, candidate_team, replay, stop, deadline, log_path):
    peers = []
    commands = []
    try:
        with log_path.open('w') as error_file:
            for engine, team in ((candidate, candidate_team), (baseline, 1-candidate_team)):
                cmd = [str(engine), 'evaluate', *options, '--policy-team', str(team)]
                if replay and not peers: cmd += ['--out', str(replay)]
                commands.append(cmd); peers.append(Peer(cmd, error_file))
            while True:
                a, b = [p.receive(stop, deadline) for p in peers]
                if a.get('kind') == b.get('kind') == 'input':
                    for key in ('tick', 'slot', 'team', 'checksum'):
                        if a.get(key) != b.get(key): raise ValueError(f'incompatible simulation: {key} at tick {a.get("tick")}')
                    if type(a.get('team')) is not int or a['team'] not in (0,1): raise ValueError('invalid policy team')
                    node = a if a['team'] == candidate_team else b
                    buttons = node.get('buttons')
                    if type(buttons) is not int or not 0 <= buttons <= 63: raise ValueError('invalid policy command')
                    for peer in peers: peer.send(buttons)
                else:
                    if a.get('schema') != 1 or b.get('schema') != 1: raise ValueError('policy streams ended at different points')
                    for key in ('checksum', 'ticks', 'winner', 'time_up', 'seed', 'goal', 'world', 'side'):
                        if a.get(key) != b.get(key): raise ValueError('incompatible simulation at finish: '+key)
                    if any(not isinstance(v.get('teams'), list) or len(v['teams']) != 2 for v in (a,b)):
                        raise ValueError('invalid team results')
                    result = dict(a); result['teams'][1-candidate_team] = b['teams'][1-candidate_team]
                    for peer in peers:
                        peer.process.stdin.close()
                        if peer.process.wait(timeout=max(.01, min(2,deadline-time.monotonic()))) != 0:
                            raise ValueError('policy engine failed after result')
                    return dict(candidate_team=candidate_team, result=result, commands=commands)
    finally:
        for peer in peers: peer.close()


def run(args, scenarios):
    folder = (args.out or Path.home()/'Development/builds/OpenFirePower/AI'/time.strftime('%Y%m%d-%H%M%S-duel')).resolve()
    folder.mkdir(parents=True, exist_ok=False)
    for directory in ('engine/candidate', 'engine/baseline', 'maps', 'replays', 'logs'):
        (folder/directory).mkdir(parents=True)
    engines = []
    for name, original in (('candidate',args.engine), ('baseline',args.opponent_engine)):
        target=folder/'engine'/name/'ofp_match';shutil.copy2(original,target);engines.append(target)
    copies={}
    for path, *_ in scenarios:
        if path not in copies:
            copies[path]=folder/'maps'/(sha(path)[:12]+'-'+path.name);shutil.copy2(path,copies[path])
    manifest=dict(schema=2, kind='direct-policy-pairs', engines={name:dict(sha256=sha(path),snapshot=str(path.relative_to(folder)))
                  for name,path in zip(('candidate','baseline'),engines)},
                  maps=[dict(name=p.name,snapshot=str(c.relative_to(folder)),sha256=sha(c)) for p,c in copies.items()],
                  minutes=args.minutes, side=args.side, jobs=args.jobs, scenarios_per_seed=len(scenarios),
                  arguments=dict(hours=args.hours,pairs=args.matches,timeout=args.timeout,replays=args.replays,levels=args.levels,profiles=args.profiles))
    (folder/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    stop=threading.Event(); deadline=time.monotonic()+args.hours*3600; records=[]
    previous={sig:signal.signal(sig,lambda *_:stop.set()) for sig in (signal.SIGTERM,signal.SIGINT)}
    def pair(index):
        path,goal,profile,level=scenarios[index%len(scenarios)];seed=7919*(index//len(scenarios)+1)
        row=dict(id=f'pair-{index+1:06d}', map=path.name,map_sha256=sha(copies[path]),goal=goal,profile=profile,level=level,seed=seed,games=[])
        options=['--map',str(copies[path]),'--goal',goal,'--profile',profile,'--level',level,'--seed',str(seed),'--side',str(args.side),'--minutes',str(args.minutes)]
        started=time.monotonic()
        try:
            for side in (0,1):
                if stop.is_set() or time.monotonic()>=deadline: raise TimeoutError('tournament budget/cancelled')
                replay=folder/'replays'/f"{row['id']}-{side}.ofprep" if index*2+side<args.replays else None
                game=compete(*engines,options,side,replay,stop,min(deadline,time.monotonic()+args.timeout),folder/'logs'/f"{row['id']}-{side}.log")
                if replay:game['replay']=str(replay.relative_to(folder))
                row['games'].append(game)
            row['status']='ok'
        except TimeoutError as error:
            row.update(status='budget' if stop.is_set() or time.monotonic()>=deadline else 'timeout',error=str(error))
        except (OSError,ValueError,KeyError,TypeError,EOFError,subprocess.SubprocessError) as error:
            row.update(status='error',error=str(error))
        row['wall_seconds']=round(time.monotonic()-started,3)
        return row
    print(f'Direct AI comparison: side-swapped pairs, up to {args.hours:g} hours.\nResults: {folder}',flush=True)
    try:
        with (folder/'results.jsonl').open('a',buffering=1) as stream, concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
            pending=set();index=0;next_report=time.monotonic()+30
            while pending or (not stop.is_set() and time.monotonic()<deadline and (not args.matches or index<args.matches)):
                while len(pending)<args.jobs and not stop.is_set() and time.monotonic()<deadline and (not args.matches or index<args.matches):
                    pending.add(pool.submit(pair,index));index+=1
                if not pending:break
                done,pending=concurrent.futures.wait(pending,timeout=.2,return_when=concurrent.futures.FIRST_COMPLETED)
                for future in done:
                    row=future.result();records.append(row);stream.write(json.dumps(row)+'\n')
                    if time.monotonic()>=next_report:
                        report(folder,records,with_intervals=False);next_report=time.monotonic()+30
                    print(row['id']+' '+row['status'],flush=True)
    finally:
        stop.set()
        for sig,handler in previous.items():signal.signal(sig,handler)
        report(folder,records)
    return int(any(r['status'] in ('error','timeout') for r in records))
