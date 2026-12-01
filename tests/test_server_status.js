// SPDX-License-Identifier: MIT
// Exercise the actual dashboard script with temporary network failures and expiry.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const source = fs.readFileSync(path.join(__dirname, '../public-website/assets/servers.js'), 'utf8');
function fixture(owned = true) {
  const fields = Object.fromEntries(['state','expiry','warning','contact','version','map','players','refresh','health'].map(key => [key,{textContent:'old'}]));
  const panel = {dataset:{ownedServer:'server'},querySelector:selector => fields[selector.slice('[data-server-'.length,-1)]};
  const label = {textContent:'Valid until the displayed UTC time.'};
  const pairing = {dataset:{serverPairing:'pair'},querySelector:() => label};
  let refresh, reply, requests = 0;
  const context = {
    Map, Date, Number, Error, AbortController,
    document:{hidden:false,querySelectorAll:selector => selector==='[data-owned-server]'?(owned?[panel]:[]):[pairing],addEventListener:()=>{}},
    setInterval:callback => {refresh=callback;},setTimeout:()=>1,clearTimeout:()=>{},
    fetch:async (url,options) => {requests++;assert.equal(url,'/account/servers.php');assert.equal(options.cache,'no-store');assert.equal(options.credentials,'same-origin');assert.equal(options.body,undefined);return reply;}
  };
  vm.runInNewContext(source, context);
  return {fields,label,requests:()=>requests,async update(status,data) {reply={status,ok:status===200,json:async()=>data};await refresh();}};
}
(async () => {
  const ui=fixture();
  await ui.update(200,{servers:[{id:'server',state:'Expired',credential_expires:1,credential_warning:'Pair again.',last_contact:0,version:'0.1',map:'stale map',players:8,max_players:8,online:false}],pairings:[{id:'pair'}]});
  assert.equal(ui.fields.state.textContent,'Expired');assert.match(ui.fields.expiry.textContent,/1970-01-01/);
  assert.equal(ui.fields.warning.textContent,'Pair again.');assert.equal(ui.fields.map.textContent,'—');assert.equal(ui.fields.players.textContent,'—');
  await ui.update(200,{servers:[],pairings:[]});
  assert.equal(ui.fields.state.textContent,'Ownership changed');assert.equal(ui.fields.expiry.textContent,'—');assert.equal(ui.fields.warning.textContent,'');
  assert.match(ui.label.textContent,/used, cancelled or expired/);
  await ui.update(200,{servers:[{id:'server',state:'Online',online:true,health:JSON.stringify({maintenance:1,matches:4,match_oldest:90,moderation:2,moderation_oldest:30,match_upload:1,database_errors:0})}],pairings:[]});
  assert.match(ui.fields.health.textContent,/Maintenance/);assert.match(ui.fields.health.textContent,/4 match reports/);
  await ui.update(200,{servers:[{id:'server',state:'Offline',online:false,health:'invalid'}],pairings:[]});assert.match(ui.fields.health.textContent,/unavailable/);
  const pending=fixture(false);
  await pending.update(503,{});assert.match(pending.label.textContent,/unavailable/);
  await pending.update(200,{servers:[],pairings:[{id:'pair'}]});assert.equal(pending.label.textContent,'Valid until the displayed UTC time.');
  await pending.update(401,{});assert.match(pending.label.textContent,/Sign in again/);
  const count=pending.requests();await pending.update(200,{servers:[],pairings:[]});assert.equal(pending.requests(),count);
  console.log('Server dashboard: expiry, stale ownership, pending-only pairing, outage recovery and expired-session polling passed');
})().catch(error => {console.error(error);process.exitCode=1;});
