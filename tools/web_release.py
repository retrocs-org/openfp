#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Build/check the browser artwork and a source-bound runtime inventory."""
import argparse,hashlib,json,re,subprocess,sys,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
WORLDS=['classic','desert','jungle','winter','scifi','volcanic','wasteland','moon','swamp']
ACTIONS=['server_pair_prepare','server_pair_resume','server_pair_commit','server_doctor','match_delivery']
def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()
def inputs():
    paths=[]
    for folder in ['src/core','src/web']:
        paths.extend(p for p in (ROOT/folder).iterdir() if p.suffix in ('.c','.h'))
    paths.extend(ROOT/p for p in ['src/common/mapcheck.c','src/common/mapcheck.h','src/common/net.h','src/common/rules.c','src/common/rules.h','tools/build_web.sh','tools/web_release.py'])
    paths.extend(ROOT/f'data/styles/{world}/tanks.png' for world in WORLDS)
    return {str(p.relative_to(ROOT)):sha(p) for p in sorted(paths)}
def core_id():
    return hashlib.sha256(''.join(k+':'+v+'\n' for k,v in inputs().items() if k.startswith('src/core/') or k in ('src/common/mapcheck.c','src/common/mapcheck.h','src/common/net.h','src/common/rules.c','src/common/rules.h')).encode()).hexdigest()
def artwork():
    from PIL import Image
    art=['1111111111','1232323231','1232323231','1454545451','1454545451','1454545451','1454545451','1454545451','1454545451','1454545451','1454545451','1454545451','1422222241','1111111111']
    palette=[(0,0,0,0),(22,24,28,255),(156,157,139,255),(57,60,55,255),(93,101,86,255),(199,175,101,255)]
    rack=Image.new('RGBA',(32,32))
    for y,row in enumerate(art):
        for x,v in enumerate(row):rack.putpixel((11+x,5+y),palette[int(v)])
    for world in WORLDS:
        source=ROOT/f'data/styles/{world}/tanks.png'
        if not source.exists():continue
        base=Image.open(source).convert('RGBA');sheet=Image.new('RGBA',(1024,256));sheet.paste(base,(0,0))
        for frame in range(32):
            overlay=rack.rotate(-frame*360/32,resample=Image.Resampling.NEAREST)
            for team in range(2):
                tank=base.crop((frame*32,(4+team)*32,(frame+1)*32,(5+team)*32));tank.alpha_composite(overlay);sheet.paste(tank,(frame*32,(6+team)*32))
        sheet.save(ROOT/f'public-website/assets/sprites/tanks-{world}.png')
def artifacts():
    return [ROOT/'public-website/assets/ofp.wasm',ROOT/'public-website/assets/replay.js',ROOT/'public-website/assets/viewer.js']+[ROOT/f'public-website/assets/sprites/tanks-{w}.png' for w in WORLDS]
def check():
    manifest=json.loads((ROOT/'public-website/assets/runtime.json').read_text())
    if manifest.get('format')!=1 or manifest.get('core_id')!=core_id() or manifest['inputs']!=inputs():raise ValueError('Browser core/artwork source changed: rebuild with tools/build_web.sh')
    for path in artifacts():
        if manifest['artifacts'].get(str(path.relative_to(ROOT)))!=sha(path):raise ValueError('Browser release artifact changed: '+str(path))
    docs=(ROOT/'public-website/api/docs/index.php').read_text()
    for action in ACTIONS:
        if '<code>'+action+'</code>' not in docs:raise ValueError('Public API reference missing '+action)
    schema=max(map(int,re.findall(r'(?m)^\s+(\d+) =>', (ROOT/'public-website/inc/migrations.php').read_text())))
    if 'schema '+str(schema) not in docs:raise ValueError('Public API reference has stale schema requirement')
    return manifest
if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('action',choices=['stage','check']);parser.add_argument('--native');parser.add_argument('--fixtures');args=parser.parse_args()
    if args.fixtures and not args.native:parser.error('--fixtures requires --native')
    try:
        if args.action=='stage':
            artwork();data={'format':1,'core_id':core_id(),'worlds':WORLDS,'tank_classes':['Jackal','Bison','Mammoth','Rhino'],'inputs':inputs(),'artifacts':{str(p.relative_to(ROOT)):sha(p) for p in artifacts()}}
            (ROOT/'public-website/assets/runtime.json').write_text(json.dumps(data,indent=2)+'\n')
        else:
            check()
            if args.native:
                result=subprocess.run([args.native,'verify',str(ROOT/'tests/replays/classic-23.ofprep')],check=True,capture_output=True,text=True)
                subprocess.run(['node',str(ROOT/'tools/replays_wasm.js'),'--native',args.native]+[str(p) for p in sorted((ROOT/'tests/replays').glob('*.ofprep'))],check=True)
            if args.fixtures:
                with tempfile.TemporaryDirectory(prefix='ofp-web-parity-') as folder:
                    subprocess.run([args.fixtures,folder],check=True)
                    subprocess.run(['node',str(ROOT/'tools/replays_wasm.js'),'--native',args.native]+[str(p) for p in sorted(Path(folder).glob('*.ofprep'))],check=True)
            print('Browser source/artwork inventory and public API reference match')
    except (ValueError,KeyError,OSError,subprocess.CalledProcessError) as error:sys.exit(str(error))
