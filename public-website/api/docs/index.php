<?php
// SPDX-License-Identifier: MIT
require_once dirname(__DIR__, 2) . '/inc/site.php';
header('Content-Type: text/html; charset=utf-8');
page_start('API documentation', 'api', 'Use the OpenFP API for public servers, maps, statistics, replays and dedicated-server reporting.');
?>
<section class="wrap prose api-docs">
  <p class="eyebrow">For clients, server operators and integrations</p>
  <h1>API documentation</h1>
  <p class="lead">Find a server, browse maps, read match results or connect your dedicated server to the public listing.</p>
  <nav class="section-nav" aria-label="API sections"><a href="#basics">Getting started</a><a href="#read">Read data</a><a href="#report">Server reporting</a><a href="#accounts">Cloud accounts</a><a href="#uploads">Maps &amp; daily runs</a><a href="#join">Join codes</a><a href="#errors">Errors</a></nav>

  <h2 id="basics">Getting started</h2>
  <p>Base URL: <code>https://openfp.retrocs.org/api/</code>. Public reads need no API key. The API lists servers and shares results; matches themselves use the game’s UDP protocol, not this HTTP API.</p>
  <pre class="code"><code>curl 'https://openfp.retrocs.org/api/?action=list'
curl 'https://openfp.retrocs.org/api/?action=maps&amp;world=desert&amp;mode=flag'
curl 'https://openfp.retrocs.org/api/?action=matches&amp;limit=10'</code></pre>
  <p>Use <code>action</code> to select an endpoint. GET responses are JSON unless the reference below says text or file. Send POST fields as <code>application/x-www-form-urlencoded</code>; JSON request bodies are not supported. All text uses UTF-8. Times such as <code>generated</code>, <code>uploaded</code> and <code>ended</code> are Unix seconds; daily challenge dates use UTC <code>YYYYMMDD</code>.</p>
  <p>A browser visiting <a href="/api/">/api/</a> opens this guide. Scripts should use an explicit action or <code>format=json</code>/<code>format=text</code>. The bare URL still returns the server list to clients without an HTML Accept header. The guide is also always available at <a href="/api/docs/">/api/docs/</a>.</p>
  <p>Use HTTPS where available. HTTP remains supported for older clients. Refresh listings about once a minute and honour cache headers on map previews, replays and version information. JSON helper responses allow cross-origin reads; form posts are intended for game clients and servers.</p>

  <h2 id="read">Read data</h2>
  <p>All endpoints in this table use GET. Parameters shown as “required” must be provided. Other parameters are optional.</p>
  <div class="wrap-table"><table><thead><tr><th>Action</th><th>Parameters</th><th>Response</th></tr></thead><tbody>
    <tr><td><code>list</code> (default)</td><td><code>format=json</code> (default) or <code>text</code></td><td><code>{servers: […], totals: {…}, generated: …}</code>. Only public, current servers are included.</td></tr>
    <tr><td><code>stats</code></td><td>None</td><td>Totals: <code>servers</code>, <code>players</code>, <code>playing</code>, <code>peak_players_24h</code>, <code>matches</code>.</td></tr>
    <tr><td><code>leaders</code></td><td><code>server=HOST:PORT</code>, <code>limit</code> (default 50, 1–200)</td><td><code>{leaders: […], generated: …}</code>. Entries include player name, rating, wins, matches, score and server identity. Without a server filter, returns recently reported leaders across servers.</td></tr>
    <tr><td><code>rating</code></td><td><code>name</code></td><td>Plain-text integer: highest reported rating for that name over the last 30 days; 0 if unknown.</td></tr>
    <tr><td><code>matches</code></td><td><code>server=HOST:PORT</code>, <code>limit</code> (default 50, 1–200), <code>before</code> (Unix seconds)</td><td><code>{matches: […], generated: …}</code>, newest first. Use <code>before</code> to request older results.</td></tr>
    <tr><td><code>replay</code></td><td><code>id</code> (required match ID)</td><td>A downloadable <code>.ofprep</code> replay, or 404 if unavailable.</td></tr>
    <tr><td><code>live</code></td><td><code>server=HOST:PORT</code> (required)</td><td>Plain-text replay of the current match, with the server’s spectator delay. Returns 404 if no upload was received in the last 60 seconds.</td></tr>
    <tr><td><code>daily</code></td><td><code>day=YYYYMMDD</code> (default today, UTC)</td><td><code>{day: …, setup: {…}, results: […]}</code>. The setup identifies the challenge; results include completion times and verification status.</td></tr>
    <tr><td><code>daily_replay</code></td><td><code>id</code> (required result ID), <code>download=1</code></td><td>Plain-text daily replay; <code>download=1</code> supplies an attachment filename.</td></tr>
    <tr><td><code>maps</code></td><td><code>world</code>, <code>mode</code>, <code>q</code>, <code>ids</code>, <code>format=text</code>, <code>paged=1</code>, <code>offset</code>, <code>limit</code></td><td><code>{maps: […], generated: …, offset: …, more: …}</code>. Unpaged replies contain up to 300 community maps; paged replies allow 1–120 per page. Both filters apply together. Includes ID, name, author, world, time of day, file size in bytes, upload time, downloads, description, contact and compatible <code>modes</code>.</td></tr>
    <tr><td><code>map</code></td><td><code>id</code> or <code>name</code> (required), <code>download=1</code></td><td>The <code>.ofpmap</code> text. A name selects the newest visible map with that name. Download mode adds a filename and increments its download count.</td></tr>
    <tr><td><code>map_thumbs</code></td><td><code>ids=1,2,3</code>, up to 60 map IDs</td><td>A JSON object keyed by map ID. Each value is a 4,096-character tile preview, laid out as 64 rows of 64 tiles. Missing IDs are omitted.</td></tr>
    <tr><td><code>join</code></td><td><code>code</code> (required join code)</td><td>Plain text: <code>host&lt;TAB&gt;port</code>, optionally followed by <code>&lt;TAB&gt;public-ip&lt;TAB&gt;public-port</code> for NAT traversal.</td></tr>
    <tr><td><code>version</code></td><td><code>format=json</code> or <code>text</code> (default)</td><td>Text: <code>VERSION&lt;TAB&gt;DOWNLOAD-URL</code>. JSON: <code>{version: …, download: …, protocol: …}</code>. Version is empty before the first stable binary release. This endpoint does not need the listing database.</td></tr>
  </tbody></table></div>
  <h3>Filtering maps</h3>
  <p>World keys currently accepted by the <a href="/maps/">map browser</a>: <code><?= h(implode(', ', array_keys(OFP_MAP_WORLDS))) ?></code>. A gallery may also contain legacy world IDs. Mode keys: <code><?= h(implode(', ', array_keys(OFP_MAP_MODES))) ?></code>.</p>
  <p>Custom maps use their declared game mode. Older map packs group Hardpoint with Conquest, and Kill Confirmed with Team Deathmatch. Legacy Classic maps are labelled Classic. The API gallery contains player uploads; the website also shows bundled maps from its generated catalog.</p>
  <p><code>q</code> searches names/authors literally (up to 80 bytes); <code>ids</code> is up to 64 positive IDs for favourites and never reveals hidden maps. With <code>paged=1</code>, <code>offset</code> skips matching rows and <code>limit</code> defaults to 120. All filters run before the page limit. Paged text begins with <code># OFP_GALLERY 2&lt;TAB&gt;MORE</code> (0 or 1), then the seven legacy columns plus comma-separated compatible mode keys. Deploy this backend before relying on the new client filters.</p>
  <h3>Plain-text formats</h3>
  <p>For <code>action=list&amp;format=text</code>, each server is one line with these 15 tab-separated fields. Empty fields still keep their separators.</p>
  <pre class="code"><code>host  port  name  players  max_players  password  running  mode  world  map  build  ping_ms  people  goal  rating</code></pre>
  <p><code>password</code> and <code>running</code> are 0/1. <code>mode</code> is <code>versus</code> or <code>together</code>; <code>goal</code> identifies the game mode, such as <code>flag</code> or <code>conquest</code>. <code>people</code> is a comma-separated name list. <code>rating</code> is the average of known ratings on that server, or 0 if unknown.</p>
  <p>For <code>action=maps&amp;format=text</code>, each map has seven tab-separated fields: <code>id, name, author, world, time, size, downloads</code>. Compatible modes are available in JSON; no columns have been added to the legacy text format.</p>
  <p>JSON clients should accept additional fields. Match entries include server identity, map, world, duration, winner and player results. Match player results are returned as nested arrays.</p>

  <h2 id="accounts">Cloud accounts</h2>
  <p>Account requests use <code>POST https://openfp.retrocs.org/account/api/</code> with an URL-encoded body. HTTPS is required. Replies are newline-separated <code>key=value</code> fields with <code>Cache-Control: no-store</code>. Never log passwords, session tokens or server secrets.</p>
  <div class="wrap-table"><table><thead><tr><th>Action</th><th>Fields</th><th>Reply</th></tr></thead><tbody>
  <tr><td><code>register</code></td><td><code>username, email, password</code></td><td>202 with <code>status=verification_required</code> and <code>message</code> when activation is required; no credentials until activated. Otherwise 200 with <code>id, username, key, session</code>.</td></tr>
  <tr><td><code>login</code></td><td><code>email, password</code> (older clients may send <code>username</code>)</td><td><code>id, username, key, session</code></td></tr>
  <tr><td><code>device_start</code></td><td>None; Apple TV pairing</td><td><code>device, pin, url</code>; ten-minute lifetime</td></tr>
  <tr><td><code>device_poll</code></td><td><code>device</code>; poll every five seconds</td><td>202 with <code>status=pending</code>, or 200 with account fields once approved; single use</td></tr>
  <tr><td><code>ticket</code></td><td><code>session, server_id, nonce, key_id</code></td><td><code>ticket</code>; 60-second, single-use server challenge ticket</td></tr>
  <tr><td><code>verify</code></td><td><code>ticket, server_id, nonce, key_id</code>; single-use website-issued login proof</td><td><code>id, username</code></td></tr>
  <tr><td><code>logout</code></td><td><code>session</code></td><td><code>status=signed out</code>; revokes that session</td></tr>
  </tbody></table></div>
  <p>Errors contain <code>error</code>: 400 invalid fields or email activation still required, 401 bad credentials or expired session, 403 invalid server/ticket, 413 oversized body, 426 HTTPS required, 429 rate limit, 503 unavailable. Account bodies are limited to 4 KiB. Client sessions last 30 days by default. The password minimum is configurable (default 12 characters; maximum 72 bytes). Email activation links last 24 hours; confirmation and resending use the <a href="/account/">account page</a>. PIN approval uses the browser page <a href="/account/pin">/account/pin</a>, with account sign-in and CSRF protection. Read the <a href="/documentation/accounts/">account guide</a> for identity-key derivation and operator setup.</p>

  <h3>Shared player preferences</h3>
  <p>Successful sign-in and pairing replies include <code>preferences=1</code> with <code>favorite_tank</code> (0 Jackal, 1 Bison, 2 Mammoth, 3 Rhino), <code>avatar</code> (0–9) and <code>steering</code> (0 tank, 1 original). <code>preferences=0</code> means no cloud preferences have been saved; clients retain local defaults.</p>
  <p>POST <code>action=profile</code> and <code>session</code> to <code>/account/api/</code> to refresh the username, identity key and preferences. POST <code>action=profile_save</code>, <code>session</code>, <code>favorite_tank</code>, <code>avatar</code> and <code>steering</code> to save them. Include <code>client</code> (<code>macos</code>, <code>windows</code>, <code>linux</code>, <code>amigaos</code> or <code>tvos</code>) in sign-in, device polling, profile and save requests to keep steering separate for each platform. A platform-aware reply includes <code>steering_saved=0</code> until that platform first saves steering; clients retain their local default in that case. Omit <code>steering</code> to update appearance without changing steering. Requests without <code>client</code> retain the legacy single-steering behavior. Profile and sign-in replies include a <code>revision</code>. Include that revision in each save request; success returns <code>status=saved</code> and the next <code>revision</code>. Serialize saves and use the acknowledged revision for the next request. Missing or stale revisions return 409 without overwriting newer settings; refresh the profile and let the player reapply changes. Retrying an already applied save is safe after a lost response. Invalid values return 400, and expired or revoked sessions return 401. Device key bindings are never uploaded. Responses are not cached.</p>
  <p>Account deletion is available through the authenticated browser account page, with current-password confirmation and CSRF protection. It revokes sessions while preserving anonymous match and team scores. Hosted replay copies omit map author/contact metadata and replace removed player identities with <code>DELETED_PLAYER</code>. Public match reports for an already deleted account ID retain anonymous results; unknown account IDs are rejected.</p>

  <h3>Cloud friends and invitations</h3>
  <p>POST to <code>/account/api/</code> over HTTPS with a player <code>session</code>. <code>action=social</code> returns accepted friends, pending requests and received invitations. <code>friend_request</code>, <code>friend_accept</code>, <code>friend_remove</code>, <code>friend_block</code> and <code>friend_unblock</code> take <code>username</code>. Blocks remove relationships/invitations and prevent requests and invites in both directions. <code>invite</code> takes an accepted friend's <code>username</code>, a listed public <code>server</code> (owned ID, runtime ID or host:port), and <code>kind=join|watch</code>. <code>invite_dismiss</code> takes the recipient's <code>invite</code> ID. Mutations return the refreshed social snapshot and a short <code>notice</code>. Send <code>social_extended=1</code> to include the caller’s <code>blocked</code> count and <code>blocked0</code>… username fields (maximum 32); older replies retain their size limits. Invite expiry is 15 minutes; password-protected targets still need their password.</p>
  <p>Responses use <code>friends</code>, <code>requests</code> and <code>invites</code> counts with zero-based fields such as <code>friend0</code>, <code>request0</code>/<code>incoming0</code> and <code>invite0</code>/<code>sender0</code>/<code>host0</code>/<code>port0</code>/<code>server_name0</code>/<code>server0</code>/<code>kind0</code>/<code>password0</code>/<code>expires0</code>. Older login/profile replies remain unchanged unless <code>friends=1</code> is requested. Browser account exports require browser authentication, CSRF and the current password; they are not a player-session API endpoint.</p>

  <h2>Cloud map publishing and persistent careers</h2>
  <p>HTTPS POST to <code>/account/api/</code> with <code>action=map_publish</code>, a bearer <code>session</code>, map text, numeric <code>series</code> and <code>expected</code> (both 0 for a new map), and optional revision notes. Native validation and creator ownership are required. Stale revisions return 409; unchanged owned uploads return their existing revision. Form bodies are bounded at 650 KB and decoded map text at 200 KB.</p>
  <p>Gallery text requests with <code>paged=1&amp;details=1</code> append series, revision, visible latest ID, verified creator and latest revision to the original eight fields. Legacy requests retain their shape. Schema 27 maintains private career aggregates independently of expiring match details; account deletion and full reset erase those aggregates.</p>
  <h2>Private map library (schema 29)</h2>
  <p>HTTPS POST to <code>/account/api/</code> using your bearer <code>session</code>. <code>library</code> lists at most 20 private drafts and 64 map favorites. Supply <code>service</code> as the gallery URL for favorites (default: the official gallery); IDs remain pinned to their selected revision. Replies use key=value lines, including favorites as comma-separated IDs and draft_N_id, draft_N_name, draft_N_revision, draft_N_updated and draft_N_bytes.</p>
  <p><code>library_favorite</code> applies an idempotent change using positive <code>map_id</code> and <code>favorite</code> (1 or 0). The 64-favorite quota applies across all services. <code>library_save</code> backs up unfinished OFPMAP text using <code>map</code>, a client-generated 32-character lowercase hex <code>id</code> and <code>expected</code> revision (0 for a new draft). The account owns the ID; updates use compare-and-swap and stale edits return 409. A repeated save of identical bytes returns the existing revision after a lost reply. Drafts need not pass gameplay validation and never enter the public gallery.</p>
  <p><code>library_get</code> returns raw OFPMAP text for the authenticated owner's <code>id</code>; optional <code>expected</code> rejects a changed revision. <code>library_delete</code> requires the current expected revision. Save requests accept at most 650 KB encoded form data and 200 KB decoded map text. Other requests are limited to 4096 bytes. Private responses are not cached. Export includes drafts and favorites; deleting an account or resetting data erases them.</p>

  <h2>Recoverable server setup and delivery (schema 27)</h2>
  <p>The current daemon uses <code>server_pair_prepare</code> with a one-time PIN, random recovery <code>attempt</code> and a client-generated <code>credential_hash</code>. It saves the complete pending credential before calling <code>server_pair_commit</code>. <code>server_pair_resume</code> recovers metadata after a lost reply without returning a plaintext token. Prepared grants last 15 minutes; committed recovery lasts one day. Repeated commits do not reset expiry or runtime binding. Revocation and transfer cancel recovery.</p>
  <p><code>server_doctor</code> verifies the scoped owner ID/token over HTTPS without binding a runtime; replies contain validity, expiry and current public-listing status. The legacy <code>server_pair</code> endpoint remains for older daemons.</p>
  <p>Listing <code>match_delivery</code> adds <code>event_id</code> (32 lowercase hexadecimal characters) and original Unix <code>ended</code> time to the authenticated match form. Identical retries return <code>ok delivery EVENT_ID MATCH_ID</code>; changed payloads with the same ID return 409. Scores and receipt commit together. Original player columns remain compatible; optional trailing columns are damage, shots, tank hits, flags, checkpoints, objective seconds and rescued soldiers.</p>
  <p>Authenticated announcements may send <code>health</code> JSON format 1 with maintenance, match/moderation queue counts and ages, latest match upload, cloud contact and database-error counts. Only the owner can read this operational data through the account page; it is absent from public server lists.</p>
  <p>Account → Your maps publishes creator-owned revisions after game validation. Each revision keeps its immutable gallery ID and download; legacy anonymous uploads remain readable and cannot be claimed by matching an author name.</p>
  <h2 id="report">Dedicated-server reporting</h2>
  <p>Public dedicated servers redeem a ten-minute setup PIN from Account → My servers using <code>ofp_server --pair</code>. Public announcements, removal, match reports and live uploads require the scoped <code>owner_server</code>, <code>owner_token</code> and bound <code>server_id</code> over HTTPS, as well as a validated host/port. Hidden join-code announcements remain owner-optional. Player authentication uses a short-lived ticket checked by the separate HTTPS account API with the server credential.</p>
  <p>The game server handles these calls automatically when public listing and sharing are enabled. They are described here for integrations. Requests are bound to the caller’s public IP and UDP port. An optional <code>host</code> must resolve to that IP when hostname announcements are enabled. A listed server must announce before reporting a match or live replay.</p>
  <p>Announce about every 60 seconds. A normal announcement is checked by querying the game server over UDP; verified values replace the submitted status. The game port must be reachable. Entries expire after 180 seconds by default if announcements stop.</p>
  <pre class="code"><code>curl 'https://openfp.retrocs.org/api/' \
  --data-urlencode 'action=announce' \
  --data-urlencode 'owner_server=SERVER-ID-FROM-OWNER-LOGIN' \
  --data-urlencode 'owner_token=SCOPED-SERVER-CREDENTIAL' \
  --data-urlencode 'server_id=BOUND-RUNTIME-SERVER-ID' \
  --data-urlencode 'port=29870' \
  --data-urlencode 'name=My OpenFP server' \
  --data-urlencode 'mode=versus' \
  --data-urlencode 'goal=flag'</code></pre>
  <p>The dedicated server manages these credentials automatically. Avoid putting a real credential in shell history. The HTTPS account API accepts <code>server_pair</code> with a one-time <code>pin</code> and optional saved <code>server</code> ID. It atomically consumes the PIN and returns the stable server ID, scoped credential and Unix <code>expires</code> time (90 days). Existing entries must be selected on the website to preserve their ID/admins. Attempts are limited per IP and PIN. <code>server_login</code> is retired (HTTP 410). The remaining actions are <code>server_bind</code> at startup, <code>server_status</code> for owner/admin snapshots, and <code>server_event</code> for moderation command reports (32-character hex <code>event_id</code>, <code>event</code>, actor/target account IDs, reason, <code>outcome=completed|failed|interrupted</code> (omitted by older servers: <code>reported</code>), original Unix <code>occurred</code> time and optional Unix <code>expires</code> time; 0 means permanent). Events are <code>kick</code>, <code>ban</code>, <code>mute</code>, <code>unban</code> and <code>unmute</code>. Reusing an event ID is idempotent. Expired/revoked credentials cannot send announcements, reports or ticket checks; listings expire after the heartbeat window. Pairing does not grant public-list approval. Server credentials cannot change the admin list; that requires the owner’s browser session and CSRF token.</p>
  <h3>POST action=announce</h3>
  <div class="wrap-table"><table><thead><tr><th>Field</th><th>Meaning and limits</th></tr></thead><tbody>
    <tr><td><code>port</code></td><td>Required UDP port, 1–65535.</td></tr>
    <tr><td><code>host</code></td><td>Optional public hostname; must resolve to the caller’s public IP.</td></tr>
    <tr><td><code>name, build, players, max_players, password, running, mode, world, map</code></td><td>Status fields, checked against the UDP reply. Name ≤40 characters; map ≤31; world ≤15. Booleans use 0/1; mode is <code>versus</code> or <code>together</code>. Current matches support up to eight tanks, including bots.</td></tr>
    <tr><td><code>motd, matches, uptime, version</code></td><td>Message ≤200 characters; completed match count; uptime in seconds; numeric dotted release version, ≤15 characters.</td></tr>
    <tr><td><code>time_limit, time_rule</code></td><td>Time limit in seconds, clamped to 60–1800 (default 1200; 0 also uses 1200). Time rule is <code>draw</code> or <code>points</code> (default).</td></tr>
    <tr><td><code>bots, watching</code></td><td>Bots: <code>fill</code> or 0–7 (default 0). Watching: <code>off</code> or spectator delay in seconds, 0–999.</td></tr>
    <tr><td><code>maps, rotation, goal</code></td><td>Map count, 0–999; rotation <code>order</code> (default), <code>random</code> or <code>vote</code>; goal <code>flag</code> (default), <code>conquest</code>, <code>hardpoint</code>, <code>deathmatch</code>, <code>killconfirmed</code>, <code>annihilation</code> or <code>warlord</code>. Legacy <code>hill</code> is also accepted.</td></tr>
    <tr><td><code>elapsed, score_camp, score_fortress, people</code></td><td>Current match elapsed seconds, the two team scores, and comma-separated player names (≤15 characters each).</td></tr>
    <tr><td><code>leaders</code></td><td>Up to ten newline-separated leaderboard rows: <code>name&lt;TAB&gt;rating&lt;TAB&gt;wins&lt;TAB&gt;matches&lt;TAB&gt;score</code>. Score is optional; names ≤15, ratings 0–4000.</td></tr>
    <tr><td><code>hidden, stun</code></td><td><code>hidden=1</code> keeps the server out of public lists but allows a join code. Optional STUN value: <code>public-ip public-port</code>, with the same public IP as the caller. A hidden server with a valid STUN endpoint may register without a successful probe.</td></tr>
  </tbody></table></div>
  <p>Success: <code>ok listed as HOST:PORT code CODE</code>, or <code>ok known as HOST:PORT code CODE</code> for a hidden server. Failures include 403 for a mismatched hostname and 409 when the UDP probe gets no answer.</p>
  <h3>POST action=remove</h3>
  <p>Fields: <code>port</code> (required), <code>host</code> (optional). Removes the caller’s server listing. Success: <code>ok removed</code>.</p>
  <h3>POST action=match</h3>
  <p>Fields: <code>port</code>, optional <code>host</code>, <code>seconds</code>, <code>mode</code>, <code>world</code>, <code>map</code>, <code>goal</code>, <code>winner</code>, <code>players</code> and optional <code>replay</code>. Winner is <code>camp</code>, <code>fortress</code>, <code>draw</code> or <code>none</code>. The server must already be listed. At least one player result is required, with a maximum of eight.</p>
  <p>Each player occupies a newline-separated row with these tab-separated fields:</p>
  <pre class="code"><code>name  side  won  kills  score  rating  change  bot  tank  ach  account_id</code></pre>
  <p>Human results require the verified 32-character <code>account_id</code>; the canonical username replaces the submitted name. Bots leave this field empty. Side is <code>camp</code> or <code>fortress</code>; won and bot are 0/1. Name ≤15 characters, rating 0–4000, change −100 to 100. Optional legacy tank IDs are 0–2; <code>ach</code> is a 16-bit achievement mask. Replay text must begin with <code>OFPREPLAY 1</code> or <code>OFPREPLAY 2</code> and be ≤3,000,000 bytes. Invalid optional replay data is omitted while the match result is still stored. Success: <code>ok match ID</code>.</p>
  <h3>POST action=live</h3>
  <p>Fields: <code>port</code>, optional <code>host</code>, and <code>replay</code> (≤3,000,000 bytes, valid replay header). Replaces the listed server’s shared live replay. Send <code>over=1</code> instead of a replay when the match ends. Responses: <code>ok live</code> or <code>ok over</code>.</p>

  <h2 id="uploads">Maps and daily challenge runs</h2>
  <h3>POST action=map_upload</h3>
  <p>Send <code>map</code> as the complete <code>.ofpmap</code> text. Optional <code>author</code> is a fallback when the map has no author. The map header supplies its name, description, author, public contact details, world, time of day and game-mode metadata. Contact information becomes public when uploaded.</p>
  <pre class="code"><code>curl 'https://openfp.retrocs.org/api/' \
  --data-urlencode 'action=map_upload' \
  --data-urlencode 'map@my-map.ofpmap'</code></pre>
  <p>The map must begin with <code>OFPMAP 1</code> and contain a tiles section. Limits: 200,000 bytes, 640 structures, 2,000 line breaks and ten uploads per IP per day. The site runs the native map validator before publishing. A duplicate map returns its existing ID. Success: <code>ok map ID</code>, optionally followed by <code>(it was here already)</code>. Invalid files return 400; an unavailable validator returns 503.</p>
  <h3>POST action=daily_submit</h3>
  <p>Fields: <code>day=YYYYMMDD</code>, <code>name</code> (≤15 characters), <code>replay</code> (≤3,000,000 bytes). Only today’s or yesterday’s UTC challenge is accepted. The replay must pass the challenge checks; when the background verifier is enabled, the result is queued before final verification.</p>
  <pre class="code"><code>curl 'https://openfp.retrocs.org/api/' \
  --data-urlencode 'action=daily_submit' \
  --data-urlencode 'day=YYYYMMDD' \
  --data-urlencode 'name=YourName' \
  --data-urlencode 'replay@daily-run.ofprep'</code></pre>
  <p>Replace <code>YYYYMMDD</code> with the challenge date. Success is <code>ok place N of M</code>, possibly with <code>(being checked)</code>, or <code>ok kept (your earlier win was faster)</code>. Up to 20 queued runs per IP per ten minutes are accepted, subject to the shared request limit.</p>

  <h2 id="join">Join codes and NAT traversal</h2>
  <p>First use GET <code>action=join&amp;code=CODE</code> to resolve a server. These HTTP calls assist a UDP connection; they do not replace the game’s network handshake.</p>
  <dl>
    <dt>POST action=punch</dt><dd>Fields: <code>code</code> and <code>port</code>, or <code>ports</code> containing up to four comma-separated UDP ports (1–65535). The request’s public IP is used; a client cannot supply another IP. Success: <code>ok</code>. At most 20 pending endpoints per IP, removed after 60 seconds.</dd>
    <dt>POST action=punches</dt><dd>Server fields: <code>port</code> and optional <code>host</code>. Returns recent pending peers as <code>IP&lt;TAB&gt;PORT</code> lines, followed by <code>ok</code>. Polling consumes the returned entries. Only requests from the last 30 seconds are returned.</dd>
  </dl>

  <h2 id="errors">Errors, limits and compatibility</h2>
  <p>POST successes and errors use plain-text messages. Read endpoints also return plain text on failure, so check the HTTP status before parsing JSON. Most data endpoints require the listing database; the documentation and release-version endpoint remain available without it.</p>
  <div class="wrap-table"><table><thead><tr><th>Status</th><th>Meaning</th></tr></thead><tbody>
    <tr><td>200</td><td>Success. An empty list is a valid result.</td></tr>
    <tr><td>400</td><td>Invalid fields, unknown action, invalid map or rejected daily run.</td></tr>
    <tr><td>403</td><td>Caller identity does not match the announced host, or a server has not announced yet.</td></tr>
    <tr><td>404</td><td>Map, replay, live match or join code is not available.</td></tr>
    <tr><td>409</td><td>The listing could not reach the game server over UDP.</td></tr>
    <tr><td>429</td><td>Rate limit reached. Wait before retrying.</td></tr>
    <tr><td>503</td><td>The listing database or required validator is unavailable.</td></tr>
  </tbody></table></div>
  <p>The shared POST limit defaults to 60 requests per public IP per ten minutes, excluding punch/punches, which have their own queue limits. Uploads and daily runs have additional limits above. Server operators may configure different listing limits.</p>
  <p>Keep credentials out of API URLs. Gallery moderation and privacy requests use the separate session-protected admin page. There is no public token-in-query moderation endpoint.</p>
  <p>The listing API and the game’s UDP protocol are separate interfaces. Game clients and servers must use compatible protocol and rules versions. See the <a href="/source/">source and build guide</a> for the server configuration and native file formats.</p>
</section>
<?php page_end();
