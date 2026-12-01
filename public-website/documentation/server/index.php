<?php
// SPDX-License-Identifier: MIT
require __DIR__ . '/../../inc/documentation.php';
documentation_start('server');
?>
<nav class="documentation-contents" aria-label="On this page"><a href="#start">Start a server</a><a href="#configuration">Configuration</a><a href="#network">Network access</a><a href="#service">System service</a><a href="#administration">Administration</a><a href="#updating">Updates</a></nav>
<h2 id="start">Start a server</h2>
<p>The Linux dedicated server runs without SDL or a desktop. openSUSE Leap 16 is the preferred Linux platform. Download the server archive for your architecture from <a href="/#server-downloads">Get the game</a>, or follow <a href="/source/#server">the compilation instructions</a>.</p>
<pre class="code"><code>sudo zypper install libcurl4 libsqlite3-0 ca-certificates
cd OpenFirePowerServer
cp -n server.cfg.example server.cfg
${EDITOR:-vi} server.cfg
./ofp_server -c server.cfg --pair
./ofp_server -c server.cfg --check
./ofp_server -c server.cfg</code></pre>
<p>The copy command is for a new installation and leaves an existing configuration alone. Keep running from this directory: map, database and log paths are relative to the server's working directory. Stop the foreground server with Ctrl+C.</p>
<h2 id="configuration">Configure your game</h2>
<p>The supplied example enables public listing, match sharing and replay sharing. For a private game, begin with:</p>
<pre class="code"><code>name = My OpenFP server
public = no
share_matches = no
share_replays = no
max_players = 8
min_players = 1
auto_start = no
start_after = 0
allow_bots = yes
bots = 0
fill_bots = yes
time_limit = 20
lives = 5</code></pre>
<p>Public servers accept cloud accounts authenticated by the <a href="/documentation/accounts/">website account service</a>. Generate a one-time setup PIN under Account → My servers, then run <code>--pair</code> and enter the PIN. Its cloud owner is automatically an administrator and manages other cloud admins under <a href="/account/">Account → My servers</a>. The server stores a private scoped credential lasting 90 days. My servers shows its expiry and supports re-pairing or revocation. Re-pairing preserves the server ID and administrators. Private and join-code servers accept local and cloud profiles. A configured join password is required in either case.</p>
<p>Run pairing as the service user from its working directory. Keep <code>owner_file</code> private (mode 600). Public servers use cloud admin permissions; <code>admin_password</code> continues to apply to private and join-code servers. Owners and admins must enter the join password too.</p>
<p>Add a <code>password</code> to restrict joining. For a public server, set <code>public = yes</code> and decide whether to enable result and replay sharing. Run <code>--check</code> after changes.</p>
<div class="documentation-table"><table><thead><tr><th>Settings</th><th>Purpose</th></tr></thead><tbody>
<tr><td><code>name</code>, <code>motd</code>, <code>password</code></td><td>Server identity, welcome message and optional join password.</td></tr>
<tr><td><code>owner_file</code></td><td>Private scoped server credential created by one-time cloud owner pairing. Required for public servers. Default: <code>server-owner.ini</code>.</td></tr>
<tr><td><code>port</code>, <code>public</code>, <code>public_host</code>, <code>listing_url</code></td><td>UDP port and public listing. The default port is 29870. <code>public = code</code> provides an unlisted join code.</td></tr>
<tr><td><code>max_players</code>, <code>min_players</code></td><td>Lobby capacity and humans needed to start. A match has at most eight tanks including bots, constrained by the map.</td></tr>
<tr><td><code>auto_start</code>, <code>countdown</code>, <code>start_after</code></td><td>Automatic start and waiting times. With auto-start disabled, the host or administrator starts once the other humans are ready.</td></tr>
<tr><td><code>allow_bots</code>, <code>bots</code>, <code>fill_bots</code>, <code>bot_level</code></td><td>Enable bots, reserve a fixed number or fill unused match seats, and choose their difficulty.</td></tr>
<tr><td><code>world</code>, <code>goal</code>, <code>map</code>, <code>maps</code>, <code>rotation</code></td><td>World and game objective, one fixed map or a map folder, and ordered, random or voted rotation. A fixed map supplies its own world and rules.</td></tr>
<tr><td><code>time_limit</code>, <code>lives</code>, <code>pickups</code></td><td>Matches last 1–30 minutes. Lives can be 1–99 or <code>unlimited</code>. Pickups apply only to enhanced worlds; Classic disables them.</td></tr>
<tr><td><code>afk_lobby</code>, <code>afk_match</code>, <code>afk_warning</code></td><td>Seconds without player activity: lobby away status defaults to 180, optional match return-to-lobby defaults to 0 (off), warning defaults to 30 seconds before timeout. Zero disables the setting. Away players do not block starts or retain the host role. Loading, catch-up and spectators are exempt; keepalives do not count as activity.</td></tr>
<tr><td><code>allow_watching</code>, <code>spectator_delay</code></td><td>Permit spectators and delay their view.</td></tr>
<tr><td><code>database</code>, <code>log_file</code>, <code>log_level</code>, <code>chat_log</code></td><td>Statistics, logging and chat history. Retention and backup controls are in the complete example.</td></tr>
<tr><td><code>replays</code>, <code>replays_keep</code>, <code>replays_max_mb</code></td><td>Replay directory and storage limits. An empty replay directory setting disables server replay storage.</td></tr>
</tbody></table></div>
<p>The <a href="https://github.com/retrocs-org/openfp/blob/main/server.cfg.example">complete configuration example</a> documents all settings, including logging, backups, metrics, webhooks and network traversal.</p>
<h2 id="network">Network access</h2>
<p>Allow the configured UDP port through the host firewall. For internet players behind a router, forward that port to the server. Public listing uses outbound HTTPS to <code>https://openfp.retrocs.org/api/</code>. Set <code>public_host</code> when the advertised address must differ from the detected address.</p>
<p>AmigaOS uses IPv4. To accept AmigaOS clients, make sure the server has a reachable IPv4 address. A visible public listing does not by itself prove that inbound game traffic can reach the UDP port.</p>
<h2 id="service">Run as a system service</h2>
<p>The source package includes a service installer. After building and configuring the server, run these commands from the source root. The <code>--from</code> directory must contain the configuration and data you intend to use.</p>
<pre class="code"><code>sudo sh tools/install_server_service.sh --from "$PWD" --no-start
sudo systemctl enable --now ofp-server
sudo systemctl status ofp-server
sudo tail -F /var/lib/ofp-server/ofp_server.log</code></pre>
<p>The service uses <code>/etc/ofp-server/server.cfg</code> and stores runtime data under <code>/var/lib/ofp-server/</code>. With <code>--quiet</code>, routine game messages go to the configured log file. Service startup failures appear in <code>journalctl -u ofp-server</code>.</p>
<h2 id="administration">Lobby and administration</h2>
<p>The first connected human is the lobby host. If that player leaves, the longest-connected human takes over. The first human to choose a team leads that team; leadership passes to the next human on that team when they leave or switch.</p>
<p>The host or an authenticated administrator can start a manual match. Team leaders can rename their own team; the host and administrator can rename either team. Enhanced team-order features do not apply under Classic rules.</p>
<p>On public servers, the cloud owner and delegated cloud admins receive administration automatically. Delegated admins cannot kick or ban the owner. Only the owner can change the cloud admin list on the account website. The owner can view server status and administration history, and offer ownership to another account, which must accept before control changes. On private/code servers, set <code>admin_password</code> and use <code>/login PASSWORD</code> in client chat. The console's <code>help</code> command lists commands such as <code>status</code>, <code>players</code>, <code>say</code>, <code>kick</code>, <code>maps</code> and <code>restart</code>.</p>
<h2 id="updating">Update the running server</h2>
<p>Use matching client and server releases. Rebuilding in a source directory does not replace the service's executable. Check its actual path before installing an update:</p>
<pre class="code"><code>systemctl show -p ExecStart --value ofp-server
/usr/bin/ofp_server --version</code></pre>
<p>Install the newly built executable at the path shown by the service, preserve your configuration and database, and restart the service. Confirm the installed version and check the log. Use <code>systemctl reload ofp-server</code> for configuration changes supported by reload; changing the UDP port requires a restart.</p>
<h2>Health and diagnostics</h2>
<p><code>/health</code> is available to admins; console <code>health</code> and <code>status</code> show queue depth, unfinished moderation, oldest wait, cloud contact and database errors. A private <code>diagnostics.json</code> snapshot is written every 30 seconds by default. Configure <code>diagnostics_file</code> to change or disable it, or use console <code>diagnostics FILE</code> for an immediate export. Exports exclude credentials and player identities.</p>
<h2>Moderation</h2>
<p>Public restriction changes require SQLite and commit a receipt with the restriction. History identifies completed, failed, interrupted and legacy reported actions. Failed writes do not appear as active restrictions; interrupted kicks have an uncertain result.</p>
<p>Owners/admins can use <strong>Admin</strong> in the game lobby or chat commands such as <code>/tempban NAME 10m REASON</code>, <code>/mute NAME 10m REASON</code>, <code>/unban NAME</code> and <code>/unmute NAME</code>. Durations accept seconds, minutes, hours or days up to seven days. <code>/bans PAGE</code> and <code>/mutes PAGE</code> list active restrictions. SQLite retains restrictions over restarts; public servers journal commands privately before applying them and retry website delivery after outages.</p>

<?php documentation_end();
