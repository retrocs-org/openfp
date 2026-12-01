// SPDX-License-Identifier: MIT
// Exercise the page's seek/stop/play controls with the real browser core.
const assert=require('node:assert/strict'),fs=require('fs'),path=require('path'),vm=require('node:vm');
const R=require('../public-website/assets/replay.js');
function element(){return {select(){},textContent:'',value:'',listeners:{},addEventListener(kind,fn){this.listeners[kind]=fn;},replaceChildren(){},add(){}};}
(async()=>{
 const root=path.join(__dirname,'..'),instances=[],bytes=fs.readFileSync(path.join(root,'public-website/assets/ofp.wasm'));
 const rep=fs.readFileSync(path.join(__dirname,'replays/classic-23.ofprep'),'utf8');
 const ctx=new Proxy({createImageData(w,h){return {data:new Uint8ClampedArray(w*h*4)};}},{get(target,key){return target[key]||function(){};}});
 const canvas={width:512,height:512,getContext(){return ctx;}};
 const nodes=Object.fromEntries(['.viewer-status','[data-play]','[data-speed]','[data-seek]','.viewer-time','.viewer-score tbody','[data-zoom]','[data-events]','[data-cancel-seek]','[data-mark-name]','[data-mark-add]','[data-mark-delete]','[data-marks]','[data-share]','[data-share-url]'].map(key=>[key,element()]));
 const box={dataset:{replay:'1'},querySelector(selector){return selector==='canvas'?canvas:nodes[selector];},addEventListener(type,fn){boxEvents[type]=fn;}};
 let frame;const storage=new Map();const boxEvents={};
 const browser={URL,URLSearchParams,TextEncoder,crypto:require('crypto').webcrypto,localStorage:{getItem:k=>storage.get(k),setItem:(k,v)=>storage.set(k,v)},location:{href:'https://example.invalid/replay/?id=1',search:'?id=1'},document:{querySelector(){return box;},createElement(){return canvas;}},Image:class{},Option:class{constructor(text,value){this.text=text;this.value=value;}},requestAnimationFrame(fn){frame=fn;},setTimeout,clearTimeout,setInterval,clearInterval,console,
  fetch:async url=>url.includes('ofp.wasm')?{arrayBuffer:async()=>bytes}:{text:async()=>rep},
  OfpReplay:{...R,Player:function(...args){const player=new R.Player(...args);instances.push(player);return player;}}};
 vm.runInNewContext(fs.readFileSync(path.join(root,'public-website/assets/viewer.js'),'utf8'),browser);
 try{
  for(let tries=0;tries<100&&nodes['[data-play]'].textContent!=='Pause';tries++)await new Promise(resolve=>setTimeout(resolve,10));
  assert.equal(nodes['[data-play]'].textContent,'Pause','replay loaded');
  nodes['[data-seek]'].value=1000;nodes['[data-seek]'].listeners.input();
  const paused=instances[0].tick;assert(paused>0&&paused<instances[0].rep.ticks);
  nodes['[data-cancel-seek]'].listeners.click();await new Promise(resolve=>setTimeout(resolve,10));
  assert.equal(instances[0].tick,paused,'cancelled seek stays paused');
  assert.equal(nodes['[data-play]'].textContent,'Play');assert.match(nodes['.viewer-status'].textContent,/Seeking stopped/);
  nodes['[data-play]'].listeners.click();assert.equal(nodes['[data-play]'].textContent,'Pause');
  frame(1);frame(201);assert(instances[0].tick>paused,'Play resumes the retained replay');
  await new Promise(resolve=>setTimeout(resolve,30));
  nodes['[data-mark-name]'].value='<Opening>';nodes['[data-mark-add]'].listeners.click();assert.equal(storage.size,1);assert.equal(JSON.parse([...storage.values()][0])[0].label,'<Opening>');
  nodes['[data-share]'].listeners.click();assert.match(nodes['[data-share-url]'].value,/id=1&tick=\d+&follow=-1&zoom=1/);
  nodes['[data-marks]'].value='0';nodes['[data-mark-delete]'].listeners.click();assert.deepEqual(JSON.parse([...storage.values()][0]),[]);
  boxEvents.drop({preventDefault(){},dataTransfer:{files:[{text:async()=>rep}]}});await new Promise(resolve=>setTimeout(resolve,30));assert.equal(nodes['[data-share]'].disabled,true,'local replay on hosted page cannot share the wrong replay');
  const before=instances.length;browser.location.search='?id=1&tick=50&follow=0&zoom=2';browser.location.href='https://example.invalid/replay/'+browser.location.search;
  nodes['[data-play]'].textContent='';
  vm.runInNewContext(fs.readFileSync(path.join(root,'public-website/assets/viewer.js'),'utf8'),browser);
  for(let tries=0;tries<100&&(instances.length<=before||instances[before].tick!==50);tries++)await new Promise(resolve=>setTimeout(resolve,10));
  assert.equal(instances[before].tick,50,'shared replay URL seeks to the requested tick');assert.equal(nodes['[data-play]'].textContent,'Play','shared moment stays paused');assert.equal(nodes['[data-zoom]'].textContent,'Zoom 2x');
  console.log('Replay page: stop seeking retains the replay and Play resumes playback');
 }finally{for(const player of instances)player.cancelSeek();}
})().catch(error=>{console.error(error);process.exitCode=1;});
