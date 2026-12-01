// SPDX-License-Identifier: MIT
const fs=require('fs'),vm=require('vm'),assert=require('assert');
let callback,focus={},hidden=false,calls=0,events=[],fail=false,delayed;
function input(name,value,type='text'){return {name,value,type};}
function form(name,fields){return {name,fields,querySelector:()=>name,querySelectorAll:()=>fields,elements:{namedItem:key=>fields.find(x=>x.name===key)}};}
function forms(){
 const name=input('friend_username','','text'),buddy=input('friend_username','Buddy','hidden');
 const server={name:'invite_server',value:'one',options:[{value:'one'},{value:'two'}]};
 return [form(name,[name]),form(buddy,[server])];
}
let current=forms(),status={textContent:''},replacements=0;
const panel={contains:node=>node===current[0].name||node===current[1].fields[0],querySelectorAll:()=>current,querySelector:()=>status};
Object.defineProperty(panel,'innerHTML',{set(value){assert.strictEqual(value,'trusted fixture HTML');current=forms();replacements++;}});
const document={querySelector:()=>panel,addEventListener:()=>{},dispatchEvent:event=>events.push(event),get hidden(){return hidden;},get activeElement(){return focus;}};
const window={setInterval:fn=>callback=fn,fetch:async()=>{
 calls++;if(delayed)await new Promise(resolve=>delayed.resolve=resolve);
 if(fail)throw Error('offline');return {ok:true,json:async()=>({social:{html:'trusted fixture HTML',pending:2}})};
}};
vm.runInNewContext(fs.readFileSync(process.argv[2],'utf8'),{window,document,fetch:window.fetch,CustomEvent:function(type,props){return {type,...props};}});
const flush=async()=>{for(let i=0;i<5;i++)await new Promise(resolve=>setImmediate(resolve));};
(async()=>{
 current[0].name.value='UnsentName';current[1].fields[0].value='two';callback();await flush();
 assert.strictEqual(replacements,1);assert.strictEqual(current[0].name.value,'UnsentName');assert.strictEqual(current[1].fields[0].value,'two');
 assert.strictEqual(events[0].detail.pending,2);
 focus=current[0].name;callback();await flush();assert.strictEqual(calls,1);
 focus={};hidden=true;callback();await flush();assert.strictEqual(calls,1);
 hidden=false;delayed={};callback();await flush();callback();assert.strictEqual(calls,2);
 focus=current[0].name;delayed.resolve();delayed=null;await flush();assert.strictEqual(replacements,1); // focus changed during transfer
 focus={};fail=true;callback();await flush();assert(status.textContent.includes('Retrying'));
 fail=false;callback();await flush();assert.strictEqual(replacements,2);
 console.log('social refresh: draft preservation, focus, hidden pages, overlapping requests and offline retry passed');
})().catch(error=>{console.error(error);process.exit(1);});
