// SPDX-License-Identifier: MIT
const assert=require('node:assert/strict'),fs=require('fs'),path=require('path');
const R=require('../public-website/assets/replay.js');
(async()=>{
 const root=path.join(__dirname,'..'),rep=R.parse(fs.readFileSync(path.join(__dirname,'replays/classic-23.ofprep'),'utf8'));
 assert.equal(R.parse(fs.readFileSync(path.join(__dirname,'replays/classic-23.ofprep'),'utf8').replace(/\n/g,'\r\n')).ticks,rep.ticks);
 assert.throws(()=>R.parse(fs.readFileSync(path.join(__dirname,'replays/classic-23.ofprep'),'utf8').replace(/end\n?$/,'')),/incomplete/);
 const bytes=fs.readFileSync(path.join(root,'public-website/assets/ofp.wasm'));
 const p=new R.Player(await R.load(bytes),rep);let yields=0;
 const first=p.seekAsync(rep.ticks,()=>yields++);p.cancelSeek();assert.equal(await first,false);assert(p.tick<rep.ticks&&yields>0);
 const old=p.seekAsync(1000),latest=p.seekAsync(250);assert.equal(await old,false);assert.equal(await latest,true);assert.equal(p.tick,250);assert.equal(p.checksum(),rep.checks[0][1]);
 await p.seekAsync(500);await p.seekAsync(250);assert.equal(p.checksum(),rep.checks[0][1]);
 const bad={...rep,checks:[[250,0]]},broken=new R.Player(await R.load(bytes),bad);
 await assert.rejects(broken.seekAsync(300),/checksum mismatch/);
 assert.throws(()=>R.parse('OFPREPLAY 2\nseed=1 biome=0 time=0 garages=4 versus=1 ai=1 players=8 tanks=255\nticks\n1 00\nend\n'),/players/);
 // A real event counter in a real replay supplies stable, duplicate-free navigation.
 await p.seekAsync(rep.ticks);const count=p.events.length;assert(count>0);await p.seekAsync(0);await p.seekAsync(rep.ticks);assert.equal(p.events.length,count);
 const missions=R.parse(fs.readFileSync(path.join(__dirname,'replays/triggers-desert.ofprep'),'utf8'));
 const scripted=new R.Player(await R.load(bytes),missions);
 let message='';
 while(scripted.step()&&!message) message=scripted.triggerMessage();
 assert(message);
 scripted.seek(0);
 assert.equal(scripted.triggerMessage(),'');
 console.log('Browser replay: bounded yields, cancellation, overlapping seeks, rewind, checksum failure and event deduplication passed');
})().catch(error=>{console.error(error);process.exitCode=1;});
