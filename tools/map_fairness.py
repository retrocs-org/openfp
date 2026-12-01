#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Export a standalone route/fairness report, optionally using tournament replays."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]

def inside(root, name):
    path = (root / name).resolve()
    if root not in path.parents or not path.is_file():
        raise ValueError(f'Missing or unsafe tournament file: {name}')
    return path

def analyse(engine, path, replay=None):
    command = [str(engine), 'fairness', str(path)]
    if replay:
        command += ['--replay', str(replay)]
    result = subprocess.run(command, capture_output=True, text=True, timeout=120)
    if result.returncode:
        raise ValueError(result.stderr.strip() or 'Map analysis failed')
    return json.loads(result.stdout)

def collect(engine, maps, results=None):
    reports = []
    rows = []
    if results:
        results = results.resolve()
        manifest = json.loads((results / 'manifest.json').read_text())
        for item in manifest['maps']:
            path = inside(results, item['snapshot'])
            if hashlib.sha256(path.read_bytes()).hexdigest() != item['sha256']:
                raise ValueError(f'Changed tournament map: {path.name}')
            maps.append((item.get('name', Path(item['source']).name), path))
        rows = [json.loads(line) for line in (results / 'results.jsonl').read_text().splitlines() if line.strip()]
    for name, path in maps:
        data = analyse(engine, path)
        data.update(name=name, samples=0, warnings=[], sha256=hashlib.sha256(path.read_bytes()).hexdigest())
        for row in rows:
            if row.get('status') != 'ok' or row.get('map') != name or not row.get('replay'):
                continue
            try:
                # Archives can move between machines. Only files within the results
                # directory are read; never execute a command saved in a result row.
                candidate = Path(row['replay'])
                if not candidate.is_absolute():
                    try: replay = inside(results, str(candidate))
                    except ValueError: replay = inside(results, 'replays/' + candidate.name)
                else:
                    replay = inside(results, 'replays/' + candidate.name)
                sample = analyse(engine, path, replay)
                data['deaths'].extend(sample['deaths']); data['samples'] += 1
                if sample['events_truncated']:
                    data['warnings'].append(f"{replay.name}: event limit reached; hotspots are a partial sample.")
            except (ValueError, subprocess.TimeoutExpired) as error:
                data['warnings'].append(f"Skipped replay {Path(row['replay']).name}: {error}")
        reports.append(data)
    return reports

HTML = r'''<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>OpenFP map diagnostics</title><style>
:root{color-scheme:dark;font:16px/1.5 system-ui;background:#151c18;color:#ecebdc}*{box-sizing:border-box}body{max-width:1250px;margin:auto;padding:2rem}h1{margin:0;font-size:clamp(2rem,4vw,3rem)}p{color:#bfc7ba}select,button{font:inherit;background:#25352b;color:inherit;padding:.6rem;border:1px solid #637668;border-radius:4px}label{display:inline-flex;align-items:center;gap:.5rem;margin:.4rem 1rem .4rem 0}.layout{display:grid;grid-template-columns:minmax(0,1.2fr) minmax(0,1fr);gap:1.5rem;margin-top:1.5rem}.panel{border:1px solid #526357;padding:1rem;background:#1b261f}canvas{width:100%;height:auto;display:block;image-rendering:pixelated;aspect-ratio:1}table{width:100%;border-collapse:collapse}th,td{text-align:left;border-bottom:1px solid #526357;padding:.5rem;font-variant-numeric:tabular-nums}.camp{color:#72cfff}.fortress{color:#ffbb56}.hot{color:#ff8383}.summary{padding:.8rem;border-left:3px solid #ffbb56;background:#2c3226}.hint{font-size:.9rem}li{margin-bottom:.5rem}code{overflow-wrap:anywhere}input{accent-color:#ffbb56}@media(max-width:800px){body{padding:1rem}.layout{grid-template-columns:1fr}}
</style><h1>OpenFP map diagnostics</h1><p>Compare routes and inspect observed deaths. These measurements suggest places to review; they do not prove that a map is unfair.</p>
<label>Map <select id="maps"></select></label><div class="layout"><section class="panel"><canvas id="map" width="768" height="768" role="img" aria-label="Map routes and death hotspots"></canvas><p id="hover" class="hint" aria-live="polite">Move over the map to inspect a tile.</p>
<label><input type="checkbox" id="routes" checked>Team routes</label><label><input type="checkbox" id="chokes" checked>Possible bottlenecks</label><label>Heatmap <select id="heat"><option value="all">All deaths</option><option value="early">Deaths within 10 live seconds</option><option value="stationary">Stationary episodes</option><option value="off">Off</option></select></label>
<p class="hint"><span class="camp">Blue: camp</span> · <span class="fortress">Orange: fortress</span> · white: shared route · dotted: destruction required · purple: narrow route tile · <span class="hot">red: observed deaths</span>.</p></section>
<section class="panel"><h2>Route comparison</h2><p id="summary" class="summary"></p><table><thead><tr><th>Target</th><th class="camp">Camp</th><th class="fortress">Fortress</th></tr></thead><tbody id="distances"></tbody></table>
<p class="hint">Distances are four-direction tile steps from each starting garage to the validator’s objective approach. B means a destructible obstacle must be breached. Destruction time, tank speed, fuel, turret exposure and opposing players are not included. Arena maps only show connectivity routes.</p>
<h2>Observations</h2><p id="samples"></p><ul id="issues"></ul><details><summary>Map identity</summary><code id="identity"></code></details></section></div>
<script type="application/json" id="data">__DATA__</script><script>
'use strict';
const reports=JSON.parse(document.querySelector('#data').textContent), selector=document.querySelector('#maps'), canvas=document.querySelector('canvas'), ctx=canvas.getContext('2d');let data,counts={},early={},stationary={};
for(const [i,r] of reports.entries()){const o=document.createElement('option');o.value=i;o.textContent=r.name;selector.append(o)}
function distance(m){return !m?'—':m.tiles<0?'No route':`${m.tiles} tiles${m.breach?' B':''}`}
function show(){data=reports[Number(selector.value)];counts={};early={};stationary=Object.fromEntries((data.stationary||[]).map(p=>[`${p.x},${p.y}`,p.count]));for(const d of data.deaths){const key=`${d.x},${d.y}`;counts[key]=(counts[key]||0)+(d.count||1);early[key]=(early[key]||0)+(d.early_count??(d.early?(d.count||1):0))}
const tbody=document.querySelector('#distances');tbody.replaceChildren();const grouped=new Map();for(let side=0;side<2;side++){const indexes={};for(const m of data.objectives.filter(m=>m.team===side)){const group=`Spawn ${m.source||1} ${m.kind}`,n=indexes[group]=(indexes[group]||0)+1,key=`${group} ${n}`;if(!grouped.has(key))grouped.set(key,[]);grouped.get(key)[side]=m}}
let differences=0;for(const [name,pair] of grouped){const row=document.createElement('tr');for(const value of [name,distance(pair[0]),distance(pair[1])]){const cell=document.createElement('td');cell.textContent=value;row.append(cell)}tbody.append(row);const a=pair[0],b=pair[1];if(a&&b&&a.tiles>=0&&b.tiles>=0&&Math.abs(a.tiles-b.tiles)>Math.max(1,Math.min(a.tiles,b.tiles))*.25)differences++}
document.querySelector('#summary').textContent=data.arena?'Arena: review spawn connectivity and observed hotspots.':differences?`${differences} target route comparison(s) differ by more than 25%. Review the routes and match outcomes together.`:'No target route comparison exceeds the 25% review threshold.';
document.querySelector('#samples').textContent=data.playtest?`${data.playtest.completed}/${data.playtest.total} bot matches; camp/fortress wins ${data.playtest.wins.join('/')} and ${data.playtest.draws} draws. Early deaths ${data.playtest.early.join('/')}; stationary movement episodes ${data.playtest.stationary.join('/')}; objective captures ${data.playtest.captures.join('/')}. Paired matches use the same seed with swapped rosters.${reports.length===2&&reports.every(r=>r.playtest)?` Compare A/B using the map selector; camp win change B minus A: ${reports[1].playtest.wins[0]-reports[0].playtest.wins[0]}.`:""}`:data.samples?`${data.samples} matched replay(s), ${data.deaths.length} tank deaths, ${Object.values(early).reduce((a,b)=>a+b,0)} within 10 live seconds. Early deaths can have several causes; inspect the replay.`:'No matched tournament replays supplied. No death hotspots are inferred.';
const issues=document.querySelector('#issues');issues.replaceChildren();for(const text of [...data.issues,...data.warnings]){const li=document.createElement('li');li.textContent=text;issues.append(li)}document.querySelector('#identity').textContent=data.sha256;draw()}
function draw(){if(!data)return;const w=data.width,h=data.height,sx=canvas.width/w,sy=canvas.height/h,heat=document.querySelector('#heat').value,c=heat==='stationary'?stationary:heat==='early'?early:counts,max=Object.values(c).reduce((a,b)=>Math.max(a,b),1);ctx.fillStyle='#24332a';ctx.fillRect(0,0,canvas.width,canvas.height);
for(let y=0;y<h;y++)for(let x=0;x<w;x++){const blocked=data.blocked[y][x]==='1',route=parseInt(data.routes[y][x],16);if(blocked){ctx.fillStyle='#707565';ctx.fillRect(x*sx,y*sy,Math.ceil(sx),Math.ceil(sy))}if(document.querySelector('#routes').checked&&route&&((route&3)||((x+y)%2===0))){ctx.fillStyle=(route&5)&&(route&10)?'#f1f2da':route&5?'#72cfff':'#ffbb56';ctx.fillRect(x*sx,y*sy,Math.ceil(sx),Math.ceil(sy))}
if(document.querySelector('#chokes').checked&&route&&!blocked&&x>0&&y>0&&x<w-1&&y<h-1){let open=0;for(const [dx,dy] of [[1,0],[-1,0],[0,1],[0,-1]])if(data.blocked[y+dy][x+dx]==='0')open++;if(open<=2){ctx.fillStyle='#c18bff';ctx.fillRect(x*sx,y*sy,Math.ceil(sx),Math.ceil(sy))}}
const n=c[`${x},${y}`]||0;if(heat!=='off'&&n){ctx.fillStyle=`rgba(255,60,50,${.3+.65*n/max})`;ctx.beginPath();ctx.arc((x+.5)*sx,(y+.5)*sy,Math.max(sx,sy)*(1+n/max),0,Math.PI*2);ctx.fill()}}
for(const m of data.objectives){ctx.strokeStyle=m.team?'#ffbb56':'#72cfff';ctx.lineWidth=2;ctx.strokeRect(m.x*sx-3,m.y*sy-3,7,7)}}
selector.addEventListener('change',show);for(const e of document.querySelectorAll('#routes,#chokes,#heat'))e.addEventListener('change',draw);canvas.addEventListener('mousemove',e=>{const r=canvas.getBoundingClientRect(),x=Math.min(data.width-1,Math.floor((e.clientX-r.left)/r.width*data.width)),y=Math.min(data.height-1,Math.floor((e.clientY-r.top)/r.height*data.height));document.querySelector('#hover').textContent=`Tile ${x}, ${y} · ${counts[`${x},${y}`]||0} deaths · ${early[`${x},${y}`]||0} early deaths · ${stationary[`${x},${y}`]||0} stationary episodes`});show();
</script></html>'''

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--engine', type=Path, required=True)
    parser.add_argument('--map', type=Path, action='append', default=[])
    parser.add_argument('--results', type=Path, help='Tournament result directory with snapshotted maps and replays')
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    if not args.map and not args.results:
        parser.error('Supply --map or --results')
    try:
        reports = collect(args.engine.resolve(), [(p.name, p.resolve()) for p in args.map], args.results)
        if not reports: raise ValueError('No maps found')
        payload = json.dumps(reports, ensure_ascii=True).replace('<', '\\u003c').replace('>', '\\u003e').replace('&', '\\u0026')
        args.out.parent.mkdir(parents=True, exist_ok=True)
        temporary = args.out.with_name(args.out.name + '.tmp')
        temporary.write_text(HTML.replace('__DATA__', payload)); temporary.replace(args.out)
    except (OSError, ValueError, subprocess.TimeoutExpired) as error:
        parser.exit(1, str(error) + '\n')
    print(f'Wrote {len(reports)} map report(s) to {args.out}')

if __name__ == '__main__': main()
