// SPDX-License-Identifier: MIT
// Exercise the shipped autosave script with browser form/events and fake responses.
'use strict';
const fs=require('fs'),vm=require('vm'),assert=require('node:assert/strict');
const handlers=new Map(),events=[];
function button(choice){return {hidden:true,dataset:{profileChoice:choice},addEventListener(type,fn){this[type]=fn;}};}
const retry=button(),cloud=button('cloud'),local=button('local');
const conflict={hidden:true,querySelectorAll(){return [cloud,local];}},status={dataset:{},textContent:''};
const revision={value:'a'.repeat(64)};
const radios={favorite_tank:[0,1,2,3].map(n=>({value:String(n),checked:n===1})),avatar:Array.from({length:10},(_,n)=>({value:String(n),checked:n===2}))};
const form={elements:{revision},querySelector(q){return q.includes('status')?status:q.includes('retry')?retry:conflict;},
  querySelectorAll(q){return radios[q.match(/name="(\w+)"/)[1]];},addEventListener(type,fn){handlers.set(type,fn);},
  entries(){return [['action','profile_save'],['csrf','fixture'],['revision',revision.value],...Object.entries(radios).map(([k,v])=>[k,v.find(r=>r.checked).value])];}};
for(const options of Object.values(radios))for(const radio of options)radio.dispatchEvent=e=>handlers.get(e.type)?.(e);
let responses=[],requests=[];
const context={URLSearchParams,AbortController,TypeError,Error,Number,String,Array,Event,clearTimeout,setTimeout,
  CustomEvent:class {constructor(type,data){this.type=type;this.detail=data.detail;}},
  FormData:class {constructor(f){this.f=f;}[Symbol.iterator](){return this.f.entries()[Symbol.iterator]();}},
  document:{querySelectorAll(q){return q==='.account-profile-form'?[form]:[];},dispatchEvent(e){events.push(e);}},window:{addEventListener(){}},
  async fetch(url,options){requests.push(new URLSearchParams(options.body));const next=responses.shift();assert(next,'unexpected network write');return {ok:next.code===200,status:next.code,async json(){return next.data;}};}};
vm.runInNewContext(fs.readFileSync(process.argv[2],'utf8'),context);
const flush=()=>new Promise(resolve=>setImmediate(resolve));
const change=(key,n)=>{for(const r of radios[key])r.checked=r.value===String(n);};
const submit=async()=>{handlers.get('submit')({preventDefault(){}});await flush();};
(async()=>{
  change('avatar',4);responses.push({code:409,data:{error:'changed',current:{revision:'b'.repeat(64),favorite_tank:3,avatar:9}}});await submit();
  assert.equal(conflict.hidden,false);assert.match(status.textContent,/Choose/);assert.equal(radios.avatar.find(r=>r.checked).value,'4');
  cloud.click();await flush();assert.equal(revision.value,'b'.repeat(64));assert.equal(radios.avatar.find(r=>r.checked).value,'9');assert.equal(conflict.hidden,true);assert.equal(requests.length,1);
  change('avatar',5);responses.push({code:409,data:{current:{revision:'c'.repeat(64),favorite_tank:0,avatar:1}}});await submit();
  responses.push({code:409,data:{current:{revision:'d'.repeat(64),favorite_tank:2,avatar:8}}});local.click();await flush();
  assert.equal(requests.at(-1).get('revision'),'c'.repeat(64));assert.equal(requests.at(-1).get('avatar'),'5');assert.equal(conflict.hidden,false);
  responses.push({code:200,data:{status:'saved',revision:'e'.repeat(64)}});local.click();await flush();assert.equal(requests.at(-1).get('revision'),'d'.repeat(64));assert.equal(conflict.hidden,true);assert.match(status.textContent,/All changes saved/);
  change('avatar',6);responses.push({code:401,data:{error:'expired'}});await submit();assert.equal(conflict.hidden,true);assert.match(status.textContent,/Sign in/);
  assert.equal(events.some(e=>e.detail.avatar===9),true);console.log('Account conflicts: use-cloud, keep-local, repeated races and expired sessions passed');
})().catch(e=>{console.error(e);process.exitCode=1;});
