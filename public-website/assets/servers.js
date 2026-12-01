/* SPDX-License-Identifier: MIT */
(() => {
  const panels = Array.from(document.querySelectorAll('[data-owned-server]'));
  const pairings = Array.from(document.querySelectorAll('[data-server-pairing]'));
  const pairingLabels = new Map(pairings.map(p => [p, p.querySelector('[data-pairing-status]').textContent]));
  if (!panels.length && !pairings.length) return;
  let pending = false, stopped = false;
  async function refresh() {
    if (pending || stopped || document.hidden) return;
    pending = true;
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), 5000);
    try {
      const response = await fetch('/account/servers.php', {credentials:'same-origin', cache:'no-store', signal:controller.signal});
      if (response.status === 401) {stopped = true; throw new Error('Sign in again to update server status.');}
      if (!response.ok) throw new Error('Server status unavailable. Retrying shortly.');
      const {servers, pairings: activePairings = []} = await response.json();
      for (const pairing of pairings) {
        pairing.querySelector('[data-pairing-status]').textContent=activePairings.some(p => p.id === pairing.dataset.serverPairing)
          ? pairingLabels.get(pairing) : 'This PIN was used, cancelled or expired. Reload the page to see your servers.';
      }
      for (const panel of panels) {
        const server = servers.find(s => s.id === panel.dataset.ownedServer);
        const set = (key,value) => {panel.querySelector('[data-server-'+key+']').textContent=value;};
        if (!server) {const healthNode=panel.querySelector('[data-server-health]');if(healthNode)healthNode.textContent='Operational health unavailable after ownership changed.';set('state','Ownership changed');set('expiry','—');set('warning','');set('map','—');set('players','—');set('refresh','Reload to update server ownership.');continue;}
        set('state',server.state);
        let health;try{health=JSON.parse(server.health || 'null');}catch(error){health=null;}
        const healthNode=panel.querySelector('[data-server-health]');
        if(healthNode)healthNode.textContent=health ? (server.online?'':'Last reported health · ')+(health.maintenance?'Maintenance · ':'')+health.matches+' match reports queued (oldest '+health.match_oldest+'s) · '+health.moderation+' moderation reports queued (oldest '+health.moderation_oldest+'s) · Last match upload: '+(health.match_upload?new Date(health.match_upload*1000).toISOString():'not yet reported this run')+' · Database errors: '+health.database_errors : 'Operational health unavailable; update the server to send it.';
        set('expiry',Number(server.credential_expires) ? new Date(Number(server.credential_expires)*1000).toISOString().replace('T',' ').replace('.000Z',' UTC') : 'Revoked');
        set('warning',server.credential_warning || '');
        set('contact',Number(server.last_contact) ? new Date(Number(server.last_contact)*1000).toISOString().replace('T',' ').replace('.000Z',' UTC') : 'Never');
        set('version',server.version || 'Unknown');
        set('map',server.online ? (server.map || 'Random') : '—');
        set('players',server.online ? server.players+' / '+server.max_players : '—');
        set('refresh','Updates automatically every 15 seconds. Offline servers show their last known version.');
      }
    } catch (error) {
      for (const panel of panels) panel.querySelector('[data-server-refresh]').textContent=error.message || 'Server status unavailable. Retrying shortly.';
      for (const pairing of pairings) pairing.querySelector('[data-pairing-status]').textContent=error.message || 'Server status unavailable. Retrying shortly.';
    } finally {clearTimeout(timeout);pending=false;}
  }
  setInterval(refresh,15000);
  document.addEventListener('visibilitychange',() => {if (!document.hidden) refresh();});
})();
