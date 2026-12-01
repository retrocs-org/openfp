#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Export a bounded, public AI report without commands, local paths or logs."""
import argparse,collections,json,re,tempfile
from pathlib import Path
from ai_duel import summarize

def public_name(value):
    return re.split(r'[\\/]',str(value))[-1].split(':')[-1][:160]

def export(source,target,title):
    source=source.resolve();target=target.resolve()
    if not re.fullmatch(r'[A-Za-z0-9_-]{1,64}',target.name):raise ValueError('Use a URL-safe report directory name (letters, digits, hyphens, underscores)')
    if target.exists():raise ValueError('Choose a new report directory; existing reports are immutable')
    rows=[];direct=None
    if (source/'results.jsonl').stat().st_size>200000000:raise ValueError('Results exceed 200 MB')
    seen=set()
    with (source/'results.jsonl').open() as stream:
        while True:
            line=stream.readline(2000001)
            if not line:break
            if len(line)>2000000:raise ValueError('Oversized result')
            r=json.loads(line);kind='games' in r
            if r['id'] in seen:raise ValueError('Duplicate result ID')
            seen.add(r['id'])
            if direct is not None and direct!=kind:raise ValueError('Mixed tournament formats')
            direct=kind;rows.append(r)
            if len(rows)>100000:raise ValueError('Too many results')
    complete=[r for r in rows if r.get('status')=='ok' and (not direct or len(r.get('games',[]))==2)]
    groups=collections.defaultdict(list)
    for r in complete:
        if r['goal'] not in {'flag','conquest','hill','annihilation','deathmatch','warlord','killconfirmed','hardpoint'} or r['level'] not in {'easy','normal','hard'}:raise ValueError('Unknown mode or difficulty')
        if direct and sorted(g['candidate_team'] for g in r['games'])!=[0,1]:raise ValueError('Direct comparisons require swapped sides')
        groups[(public_name(r['map']),r['goal'],r['level'])].append(r)
    result={'format':1,'title':title[:100],'kind':'direct' if direct else 'self-play','completed':len(complete),'excluded':len(rows)-len(complete),'groups':[],'replays':[]}
    manifest_path=source/'manifest.json';engines={}
    if manifest_path.is_file() and manifest_path.stat().st_size<=2000000:
        manifest=json.loads(manifest_path.read_text())
        hashes={name:item.get('sha256','') for name,item in manifest.get('engines',{}).items() if name in ('candidate','baseline')}
        if not direct:hashes={'engine':manifest.get('engine_sha256','')}
        engines={name:value for name,value in hashes.items() if isinstance(value,str) and re.fullmatch('[0-9a-f]{64}',value)}
    result['engines']=engines
    if direct:result['summary']=summarize(complete)['all']
    samples=[]
    for (world,mode,level),items in sorted(groups.items()):
        games=[(r,g) for r in items for g in (r['games'] if direct else [dict(result=r['result'],candidate_team=0,replay=r.get('replay'))])]
        wins=losses=draws=natural=0;totals=[collections.Counter(),collections.Counter()]
        for r,g in games:
            v=g['result'];winner=v['winner'];team=g['candidate_team']
            if type(winner) is not int or winner not in (-1,0,1) or type(v['time_up']) is not bool or len(v['teams'])!=2:raise ValueError('Invalid evaluation')
            wins+=winner==team;losses+=winner>=0 and winner!=team;draws+=winner<0;natural+=not v['time_up']
            for i,side in enumerate((team,1-team)):
                for key in ('stall_episodes','rescued','flag_captures','objective_score'):
                    value=v['teams'][side].get(key,0)
                    if type(value) is not int or not 0<=value<=1000000000:raise ValueError('Invalid metric')
                    totals[i][key]+=value
            if g.get('replay'):samples.append((r,g))
        entry=dict(map=world,mode=mode,level=level,games=len(games),wins=wins,losses=losses,draws=draws,natural=natural,teams=totals)
        if direct:entry['interval']=summarize(items)['all']['paired_bootstrap_95']
        result['groups'].append(entry)
    target.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.ai-import-',dir=target.parent) as tmp:
        folder=Path(tmp)
        for r,g in samples[:12]:
            path=(source/g['replay']).resolve()
            try:path.relative_to(source/'replays')
            except ValueError:raise ValueError('Replay path escapes replays directory')
            if path.stat().st_size>3000000:raise ValueError('Replay too large')
            text=path.read_text()
            if not re.match(r'OFPREPLAY [12]\r?\n',text):raise ValueError('Invalid replay')
            # Export bot names and remove user-supplied map attribution.
            text=re.sub(r'(?m)^(player=([0-9]+)[^\n]*?)(?: name=[^\r\n]*)?$',lambda m:re.sub(r' name=.*','',m[1])+' name=Bot_'+m[2],text)
            # Remove map attribution and repair its UTF-8 byte count.
            raw=text.encode();match=re.search(rb'(?m)^map=([0-9]+)\r?\n',raw)
            if match:
                size=int(match[1]);start=match.end();embedded=raw[start:start+size]
                if len(embedded)!=size:raise ValueError('Truncated replay map')
                clean=re.sub(rb'(?m)^(?:author|contact)=[^\r\n]*',b'',embedded)
                raw=raw[:match.start()]+b'map='+str(len(clean)).encode()+b'\n'+clean+raw[start+size:]
                text=raw.decode()
            name='sample-'+str(len(result['replays']))+'.ofprep';(folder/name).write_text(text)
            result['replays'].append(dict(file=name,map=public_name(r['map']),mode=r['goal'],level=r['level'],winner=g['result']['winner'],candidate_team=g['candidate_team']))
        payload=json.dumps(result,allow_nan=False,indent=2)+'\n'
        if len(payload)>2000000:raise ValueError('Report too large')
        (folder/'report.json').write_text(payload);Path(tmp).rename(target)
    return result
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('results',type=Path);p.add_argument('output',type=Path);p.add_argument('--title',default='AI tournament');a=p.parse_args()
    try:export(a.results,a.output,a.title)
    except (ValueError,OSError,KeyError,TypeError) as error:p.exit(1,str(error)+'\n')
