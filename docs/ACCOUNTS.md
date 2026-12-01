# Cloud accounts

Local profiles work in local games and on private dedicated servers (`public = no` or `public = code`). Public servers (`public = yes`) require a cloud account, including spectators. Existing profiles remain local; they are not converted or uploaded automatically.

Cloud profiles show whether changes are saved, being sent or pending locally. Desktop profiles have **Retry cloud sync**. Expired sessions require signing in again. Revision conflicts offer **Use cloud settings** or **Keep this device’s settings**; retries do not overwrite newer settings. Amiga saves queue a separate network helper and retry from the menus after a minute, keeping pending changes on disk. Selecting **Save** again requests an immediate retry. Neither client waits for a cloud save inside the match loop.

## Players

On macOS, Windows and Linux, choose **Cloud profile** in the profile picker. Sign in with your username and password, or choose **Create cloud account** and enter a username, email and password. On AmigaOS, create or edit a profile, select **Profile type → Cloud**, then sign in or create an account. Avatar and favorite tank are shared cloud preferences. Steering syncs automatically for each client type: macOS, Windows, Linux, AmigaOS and Apple TV have separate preferences. Keyboard and controller bindings stay on each device.

Apple TV uses pairing instead of typing credentials on the television. Choose **Cloud profile**, open <https://openfp.retrocs.org/account/pin> on your phone or computer, enter the displayed PIN and sign in. The PIN expires after ten minutes and can only be approved once. A PIN alone cannot sign in to an account.

Usernames contain 3–15 letters, numbers or underscores and start with a letter. Passwords need at least 12 characters by default, with a maximum of 72 bytes. The site operator can lower or raise the minimum. The form shows the current rule and displays validation errors on the page. Account names are unique without regard to case. The account's username is used on public servers. One account can occupy one connection to a given server at a time; each split-screen player needs their own account.

New accounts require email activation by default. Opening the emailed link immediately verifies the address, signs you into that account and opens your cloud profile; game clients still use your username and password. Links expire after 24 hours and work once. **Resend activation email** issues a replacement link, at most once per minute. Pending accounts cannot sign in, join a public server or approve Apple TV pairing. Account creation in a game client displays an instruction to check your email. An expired link can be replaced on the website.

Clients store a login session and a player identity key, never the password. Sessions last 30 days by default. Protect the profile/settings files as account credentials. To renew an expired session, open **Cloud profile** and sign in again; the existing profile is updated. Deleting a profile on a device removes its local copy; it does not delete the central account.

Cloud sign-in requires verified HTTPS. AmigaOS needs AmiSSL 4.10 or newer in the 4.x series, the matching CPU library, current CA certificates in `AmiSSL:Certs`, a correct system clock and a working TCP/IP stack. There is no unencrypted fallback for account requests. Passwords go to the central account service, never to a game server. Public servers check short-lived, single-use tickets bound to their own connection challenge. The verifier is SHA-256 of the 32-byte player identity key followed by the 16-byte server ID; its key ID is the first 16 bytes of SHA-256 of that verifier. The ticket binds this key ID, server instance ID and challenge nonce together.

The Amiga public-list and sign-in screens distinguish a missing network stack,
DNS failure, missing AmiSSL master/CPU library, incompatible API, initialisation
failure, missing CA certificates, unreachable HTTPS host and TLS verification
failure. A verification failure suggests checking certificates and the clock;
it never offers to disable verification. Worker status codes contain no request
body, password or account session.


## Player settings and local caching

Sign in at <https://openfp.retrocs.org/account/> to choose your avatar and favorite tank with a visual picker and base tank stats. Selections save automatically; the status below the picker confirms when they are saved and offers a retry if the connection fails. Without JavaScript, a save button is available. Steering is changed in the client profile editor and automatically saved for that client platform; signing in on another platform does not change it. Rhino remains limited to enhanced worlds; Classic matches use the original tank classes.

A cloud profile is cached locally with its identity, settings and session, so it can be selected without an internet connection for local split-screen and private servers. This does not bypass public-server authentication. Desktop clients refresh settings in the background when a cached profile is selected. Local edits are saved immediately and queued for cloud sync. The profile menu shows **Syncing profile**, **Saved in cloud**, **Waiting for connection**, or **Sign-in required**. Connection failures are retried in the background. A saved revision prevents pending edits from overwriting settings changed by another client or the website. **Cloud changed – choose settings** keeps the local copy and stops automatic writes. Open **Resolve cloud settings** in your profile to choose **Use cloud settings** or **Keep this device’s settings**. The latter fetches the current revision before queuing a normal save; if another device changes it again, another explicit choice is required. Changes made locally while a use-cloud fetch is in flight are retained and require a new choice. Expired or revoked credentials still require sign-in.

On AmigaOS, explicit cloud sign-in refreshes preferences, and **Save** uploads changes. If the service is unavailable, settings stay saved locally and the editor shows **Saved locally – cloud pending**; use **Save** again to retry. A conflicting revision offers the same two choices through **Resolve cloud settings** (the profile type row); an expired session still requires signing in again. Changing an unsaved draft displays **Save to sync changes**.

Update the website before these clients: profile reads return a revision and saves must include it. Stale or missing revisions receive HTTP 409; no database migration is required for revision checks. The website serializes automatic saves, displays conflicts and offers a retry after connection failures.

Sessions and identity keys are credentials: protect cached profile files. Account deletion cannot erase cached files on disconnected devices.

## Signed-in devices

The account page lists active website and game sessions by client platform,
with their sign-in time and approximate last activity in UTC. **This browser**
marks the current website session. **Sign out** revokes one session;
**Sign out everywhere** revokes all browser/game sessions and pending pairing
approvals, including the current browser. A revoked device must sign in again
before it can access cloud settings or obtain a new public-server join ticket.

These controls do not disconnect an already admitted match or remove cached
profiles from a device. Cached profiles still work in local and private games.
Activity is updated at most once per minute when the session accesses the
account service; it is not a live presence indicator. Only a coarse platform
label is stored for the device list, not an IP address or raw browser identifier.
Older game sessions appear as **Unknown client** until the next sign-in.

## Email and password

The username is permanent. Under **Account details**, choose **Change email** and enter the new address and current password. The current address remains active until you open the link in the confirmation email. Opening the link confirms the new address and signs you into that account automatically. Links last 24 hours and work once. Replacing or cancelling a pending request invalidates its old link. Email changes always require confirmation, even when registration activation is disabled; SMTP must be configured. Confirming an address invalidates outstanding password recovery links. A pending change is cancelled when the password is changed or reset.

**Change password** requires the current password and two matching copies of the new password. The current browser stays signed in; other browser and game sessions and pending pairing requests are revoked. Avatar, tank, per-client steering and match history remain unchanged.

## Delete an account

On the account page, choose **Permanently delete account**, enter the current password and confirm the checkbox. This deletes the username, email, password hash, identity key, preferences, sessions, activation/recovery links and pairing credentials. Existing browser and client sessions stop authenticating.

Scores, wins, sides and team results stay in match history under **Deleted player**. The website removes the old name from its leaderboard rows, live server lists and hosted replay player headers. Uploaded map author/contact metadata associated with the account is removed; personal daily challenge entries are removed. Replay inputs, terrain and verification checksums remain unchanged. Anonymous result IDs and ladder team associations remain so late match reports can preserve the team result without restoring the account. Normal match-history retention still applies.

Downloaded replays, independent dedicated-server records, logs and backups are separate copies. They cannot be remotely erased by account deletion; server operators must handle their own retention and backup policies. Public free-text content such as team names or map descriptions is not searched for personal information automatically.

## Website setup

Back up the existing MariaDB database, upload the updated website while retaining `config.inc.php`, then run:

```sh
cd /srv/www/vhosts/openfp.retrocs.org
php inc/migrate.php up
```

Schema 23 adds contact blocking and explicit moderation outcomes. Schema 22 added mutual cloud friends, expiring invitations and timed moderation records. Schema 21 added ownership transfers, private administration history and last-known server status. Schema 20 added cloud-owned public servers and delegated administrators. Schema 19 added revocable browser/game sessions and device activity metadata. Existing game sessions remain usable, while browsers signed in before this upgrade must sign in once again so their sessions can be tracked. Schema 18 added pending email confirmations; schema 17 added steering per client platform; schema 16 added shared preferences and anonymous match-history support; schema 15 added email activation to the accounts introduced in schema 14. Existing accounts remain active during the upgrade. Existing match history is retained but is not retroactively assigned to accounts. The website needs PHP 8.1+, PDO MySQL, sessions and OpenSSL. Serve `/account/`, `/account/pin` and `/account/api/` over HTTPS. Behind a reverse proxy, configure only the actual proxy addresses in `listing.trusted_proxies` and forward `X-Forwarded-Proto: https`.

Copy the `accounts` and optional `smtp` sections from `public-website/config.inc.example.php` into the site's private configuration. `accounts.enabled` defaults to true; `accounts.session_days` defaults to 30 (range 1–90).

```php
'accounts' => [
    'enabled' => true,
    'session_days' => 30,
    'password_min_length' => 12,
    'require_email_verification' => true,
],
```

`password_min_length` accepts 4–72 characters (values outside that range are clamped); the 72-byte maximum still applies. Set it to `4` to permit a password such as `test`; the default remains `12`. The minimum applies to new accounts and password changes, not existing sign-ins. Set `require_email_verification` to `false` to allow immediate sign-in without activation or SMTP. New accounts created with verification disabled remain active if verification is enabled later. Disabling verification also allows currently pending accounts to sign in while it is off. With verification enabled, SMTP must be configured; registration shows a clear error if mail is unavailable instead of silently activating the account. If delivery fails after creation, the account stays pending and the player can request another email. Changing the minimum or activation policy takes effect on the next request.

## Cloud friends and invitations

Choose **Cloud friends** from the network menu, **F4** or the controller's upper
face button in the desktop/Apple TV server browser, or **F6** in the AmigaOS network
screen. Desktop/Apple TV lobbies also offer **Status → Friends**. The panel names
its signed-in account. The website account page offers the same friend actions.

Send a request using an existing cloud username. The other player must accept;
outgoing requests can be cancelled and incoming requests declined. Removing a
friend removes invitations between those accounts. Each account supports 24
accepted friends, 24 pending requests, 12 received invitations and 32 blocked
accounts. Use **Block player**, **Block username** or the website Block button to
stop friend requests and invitations in either direction. Blocking removes the
friendship and outstanding invitations atomically. The **Blocked** view offers
Unblock; it does not restore a friendship. The other account cannot remove your
block or see your private block list. Blocks cover requests and invitations.

Social lists refresh about every 30 seconds while open. Menu badges count incoming
requests and unexpired invitations; action messages confirm sends, acceptance,
blocking and dismissal. Game clients suppress social polling and notifications
during matches. Website refreshes preserve form drafts and keyboard focus, and
never replace email/password forms. Cached friend
names remain available offline; account changes and invitations need HTTPS.

Select an online public server in the browser before opening friends, or open
friends from its lobby, to invite someone to join or watch it. Invitations expire
after 15 minutes. Accepting uses the normal connection flow, including the server
password prompt, cloud authentication, capacity and spectator rules. Private and
join-code servers are not invitation targets. Invitations carry no passwords.

## Download your data

On the website, **Download your account data** requires the current password and
a signed-in browser. The private JSON attachment includes username, email, profile
and per-client settings, friends, blocked usernames, approximate device activity and your recorded
match statistics. Passwords, hashes, identity keys, sessions, tickets and dedicated
server credentials are excluded. Match rows stream without loading the entire
history into memory. Downloads are limited to one successful request per five
minutes. The site's normal match-retention policy still applies.

## Dedicated servers

Updated setup is recoverable. The daemon generates its next token and a recovery
capability using system randomness, saves them privately in `owner_file.pairing`,
and then consumes the PIN. The service stores hashes only. Preparing a replacement
does not revoke the working token. After the complete replacement file is durably
saved, a separate commit activates it, preserving the server ID/admin list.

If a reply is lost or saving fails, fix disk/permissions and run `--pair` again as
the service user. Known pending setup resumes without another PIN; startup also
attempts recovery. Keep the `.pairing` file private and do not delete it just
because a request timed out. Prepared grants expire after 15 minutes; committed
recovery remains available for one day, with read-only token verification after
that. An expired draft needs a fresh PIN using **Pair again** for its existing
entry. Revoke/transfer cancels pending recovery so it cannot reactivate a revoked
credential. An unfinished new registration appears as **Awaiting setup**.


Public servers must be paired with an active cloud owner. Sign in on the website,
open **Account → My servers**, enter the new server name and choose **Create setup
PIN**. The website shows a random 10-character PIN for ten minutes. Each instance
needs its own pairing; do not clone its credential file to another server.

Update the website first and run `php inc/migrate.php up` (schema 29). Existing
accounts, server IDs, administrator lists and match results are preserved.
Existing active machine credentials get a 90-day transition period at migration.
Then build/update the dedicated server and, from its normal working directory, run:

```sh
ofp_server -c server.cfg --pair
ofp_server -c server.cfg --check
ofp_server -c server.cfg
```

Enter only the setup PIN at the prompt; terminal input is hidden. The owner signs
in only on the website. The PIN is exchanged over verified HTTPS, consumed once
in the same transaction that creates/updates the server, and never saved in the
server configuration or credential file. The database stores hashes of PINs and
machine tokens. Attempts are limited per source address and per PIN.

Run this as the same user that runs the service so its private credential remains
readable after a restart. The default configuration is:

```ini
public = yes
owner_file = server-owner.ini
listing_url = https://openfp.retrocs.org/api/
```

For the packaged systemd service, run pairing as `ofp-server` from
`/var/lib/ofp-server` with `-c /etc/ofp-server/server.cfg`. The refresh script
leaves an existing server running if first-time ownership is missing, and prints
a command using the freshly built setup binary. Complete that login and rerun
the refresh script. Keep a separate owner file and database for each instance.
Changing `owner_file` or public/private mode requires a restart.

At **Account → My servers**, the owner can add or remove existing,
activated cloud usernames as administrators. The owner is always an administrator
and cannot be removed. Delegated admins can use game administration tools but
cannot add admins, kick, ban or mute the owner, remove the owner or take ownership.
Public bans follow the authenticated profile rather than blocking everyone
sharing its address; the current verified owner is exempt from previous bans. Permissions use immutable
account IDs, so changing a display name or reusing a deleted username grants no
access. Online servers refresh permissions automatically; additions/removals
reach connected players within 30 seconds while the account service is reachable.
During a service outage, cached administrative grants expire after 45 seconds.

The account page shows **Online**, **Offline** or **Disconnected**, last successful
announcement, version, current map and player count. Online means a valid public
announcement arrived within the listing expiry window; registering or binding a
credential alone does not make a server online. Last contact/version remain after
an expiry; stale map/player counts are hidden. Status refreshes every 15 seconds
while the page is visible, through an owner-only endpoint that returns no secrets.

**Administration history** shows the latest 50 events from the past 90 days:
registration/reconnection, admin changes, disconnects, transfers and moderation
commands, with actor, target, reason, original time and optional expiry. Only the
current owner can read it. The active bans/mutes section reflects received reports;
changes made while offline appear after delivery.

Dedicated-server commands first commit to `<owner_file>.events/<server-id>/`,
with private directory/file permissions, then upload in order. Stable event IDs
make retries safe, including after a restart. Back up this directory with the
owner file and database; never package or share it. Up to 4096 unacknowledged
events are retained. If the journal is full or unwritable, the command is refused
and no moderation action is taken. Corrupt journal records are retained and stop
startup rather than being discarded.

New intents begin **pending** and are never uploaded in that state. A public
restriction and its event receipt commit in the same SQLite transaction. Recovery
marks an intent **completed** only if its receipt exists; an attempt without a
receipt becomes **interrupted**. A normal database failure is **failed**, rolls
back the restriction, and never changes the website's active restriction list.
The server retries unfinished journal finalization between commands. Public
ban/mute changes therefore need an enabled database; private servers may still
use the in-memory fallback. An interrupted kick has an uncertain outcome and is
not presented as completed. Older records/servers retain the explicit **reported**
label. Website account administration events commit with their changes.
Deleted accounts display as **Deleted player**, and their associated moderation
reasons are erased, including reports received after deletion.

**Health and diagnostics.** Console/admin chat `health` (or `/health`) shows queue
depth, unfinished intents, oldest wait, cloud freshness/contact age and database
error count/code. Console `status` includes this summary. `status_file` JSON also
contains queue/contact/error fields. `diagnostics_file` defaults to
`diagnostics.json`, written privately every 30 seconds; set it blank to disable.
Console `diagnostics [FILE]` writes a snapshot immediately. These exports include
version/revision, anonymous counts, timestamps and error codes, with no passwords,
tokens, keys, account IDs, player names, addresses or database paths. Database
errors are cumulative since process start; the write timestamp represents SQL
write activity, not proof that a particular moderation transaction committed.
The transaction receipt determines that outcome. Exports are excluded from Git
and release packages by their default names.

**Transfer ownership** requires the current owner's password and another active
cloud username. The recipient sees an offer on their account page and must enter
their own password to accept or decline within seven days. The owner can cancel
before acceptance. Acceptance is atomic: the new owner receives full rights,
the previous owner loses all cloud admin access, and other delegated admins stay.
The machine credential, server identity and listing stay intact; no daemon restart
is needed. The person operating the hosting machine retains control of that
machine. Transferring a website registration does not transfer host access.

Machine credentials expire after 90 days. My servers shows their expiry and warns
within fourteen days; the server logs warnings at fourteen, seven and one day
remaining. To rotate, recover a lost file or reconnect an expired server, choose
**Pair again / rotate credential** on that existing entry. Stop the service, run
`--pair` with the replacement PIN as its service user, then restart it. Issuing a
PIN leaves the current credential valid; committing its saved replacement rotates it while
keeping the server ID, administrator list and history. A PIN issued for a new server
cannot silently replace the identity in an existing credential file.

**Revoke server credential** immediately invalidates it at the account service;
the running public server stops at its next permission refresh. Its public listing
ages out after the normal heartbeat window because it cannot send authenticated
announcements. Outstanding replacement PINs for that server are cancelled. Use
Pair again to reconnect it without changing its identity or delegated admins. Deleting the owner account
revokes and removes its server credentials and all ownership/admin associations.
Deleting a delegated account removes its grants. Browser/game sign-out and
password changes do not disconnect dedicated servers; use the explicit server
control when needed.

`public = yes` accepts only authenticated cloud players and spectators. The owner
and delegated admins receive their rights automatically after signing in through
any supported game client. A configured server join password is still required
for everyone. Public servers use the cloud admin list; `admin_password` is ignored.
Private and join-code servers (`public = no` / `public = code`) continue accepting
local and cloud profiles without an owner credential; their existing password
administration remains available. Join-code servers stay outside public cloud
statistics and live replays.

Build the public dedicated server with libcurl. It authenticates its scoped
credential at startup and sends it only over HTTPS for ticket verification,
announcements, match reports and live replay uploads. Player usernames/passwords
are still authenticated only by the public-web service. Verification and role
refresh run outside the match loop. Network protocol 40 is unchanged, so existing
protocol-40 game clients remain compatible. Obsolete `cloud_server` and
`cloud_secret` settings remain ignored; no manually registered shared secret is
needed. The owner credential is created automatically by pairing and must not be
committed or included in release packages.

Pairing grants ownership, not public-list approval: it does not create or unhide a
listing. The existing listing policy remains separate. The legacy `--owner-login`
command is an alias for PIN pairing; it no longer asks for an account password.
The old password-based `server_login` API returns an update-required response.
Password resets/changes and Sign out everywhere also cancel unredeemed server
PINs. Already paired server credentials remain independent of player sessions.

## SMTP and recovery

An empty `smtp.host` or invalid/empty `smtp.from` disables password recovery automatically. Existing active accounts can still sign in. Creating an account without SMTP requires `accounts.require_email_verification = false`. The recovery link appears only when SMTP is configured.

```php
'smtp' => [
    'host' => 'mail.example.org',
    'port' => 587,
    'encryption' => 'starttls', // starttls, tls, or none
    'username' => '',          // optional relay authentication
    'password' => '',
    'from' => 'openfp@example.org',
    'from_name' => 'OpenFP',
    'ehlo' => 'openfp.example.org', // sending host name or [IP]
    'bind' => '',              // optional local source IP:port, e.g. 192.0.2.10:0
    'timeout' => 10,
],
```

Use `tls` for implicit TLS (commonly port 465), or `starttls` for a TLS upgrade. Certificates are verified. `none` supports a trusted unencrypted relay when explicitly configured. Recovery links expire after 30 minutes, are single-use, and revoke all client sessions and pending device pairings when used. The website's base URL must be the public HTTPS address.

## Reset all website user data

This tool is CLI-only and previews affected row counts by default:

```sh
php inc/reset-data.php
```

To deliberately start over, stop dedicated servers and website background workers, take a database backup, then run:

```sh
php inc/reset-data.php --confirm ERASE-ALL-USER-DATA
```

It deletes all accounts, sessions, activation links, pairing requests, account statistics, leaderboards, match history, replays, daily results, community maps and transient server-list data in a transaction. It preserves the schema, configuration and built-in map files. It does not modify databases/logs stored separately by dedicated servers; reset those separately if a complete service reset is intended.

## Verification

`ctest --test-dir build -R 'cloud|lobby|net' --output-on-failure` covers the native account parser and server admission rules. PHP account tests use only an explicitly named disposable MariaDB database:

```sh
OFP_ACCOUNT_TEST_DSN='mysql:host=127.0.0.1;dbname=openfp_account_test;charset=utf8mb4' \
OFP_ACCOUNT_TEST_USER=testuser OFP_ACCOUNT_TEST_PASSWORD=... php tests/test_accounts.php
```

Run `python3 tests/test_account_http.py` with the same database environment to verify shared preferences, confirmed account deletion, anonymous results and replay metadata, visible form errors, configurable passwords, email activation and expiry/resending, browser sign-in, device metadata and revocation, sign-out everywhere, CSRF protection, Apple TV PIN approval, one-use join tickets and SMTP password recovery through a temporary local website. It does not use the deployed site.

Never point the test at a production database. The test refuses database names other than `openfp_account_test`.

Cloud sign-in runs outside the menu loop on desktop and AmigaOS. Back/Escape
closes a pending sign-in immediately and discards its eventual result. On Amiga,
the helper receives credentials in a temporary file consumed before networking;
passwords are not placed in Shell arguments. A previous cancelled request may
need to finish before another account request starts. Desktop and Amiga replay
library scans likewise run outside drawing and can be cancelled. Native helpers
are reaped and their temporary results removed by the main loop.

On the website, an autosave conflict presents the same two choices without
signing in again. Choosing the cloud copy updates the avatar/tank picker without
a write; choosing the device copy posts against the returned current revision.
The authenticated conflict response contains preference values and a revision,
not account credentials. No database migration is required for these changes.
