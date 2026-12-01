# Public web changelog

Changes to the OpenFP website, cloud account service and public listing API.
Version numbers follow the game releases. Game and dedicated-server changes
are recorded in the repository's [main changelog](../CHANGELOG.md).

## 0.1 — First release

### Replay viewer: water and bridges

- Rebuilt the browser core (`assets/ofp.wasm`) and its runtime inventory for shallow water, deep water that sinks tanks, bridges and wrecked bridges; replays recorded before deep water sank tanks (no `water_rules=1` line) still play back as recorded, and `assets/replay.js` passes the new flag through. Two recorded water matches (Jungle, Volcanic) join the native/browser parity fixtures. The viewer draws shallow water, bridges and wrecked bridges in their own colours (Volcanic: lava and its crust). Deploy together with the server's matching `ofp_match`.

### Replay viewer: scripted events

- Rebuilt the browser core (`assets/ofp.wasm`) and its runtime inventory so recorded matches on maps with triggers replay exactly as in the game; a recorded trigger match joins the native/browser parity fixtures. Deploy together with the server's matching `ofp_match`.

### Sign-in timing

- Sign-ins for unknown usernames verify against a dummy hash at the same bcrypt cost as real accounts (10 before PHP 8.4, 12 from 8.4). The old cost-12 dummy made unknown names about 4x slower on PHP 8.1–8.3, revealing which usernames exist.
- Refreshed the browser runtime inventory for the protocol 41 header; the WebAssembly core is unchanged.

### Map validation diagnostics

- Native map diagnostics now check every garage/spawn and include source-specific route metrics. Refreshed the matching browser runtime manifest; simulation and replay formats remain unchanged.

### Recovery, Amiga workflows and repeatable builds

- Added schema 29 and a resumable account-erasure worker. Credentials and private state are revoked immediately; bounded transactions scrub historical names while retaining anonymous team results.
- Large replay cleanup reads only a bounded header/map prefix and preserves input tails inside the database. Checkpoints survive worker/database interruptions and release private lookup data on completion.
- Global administrative account removal uses the same cleanup queue. Added CLI progress counts and deployment/scheduling guidance.

### Admin sessions, private maps and replay bookmarks

- Admin sessions expire, are invalidated by token rotation, require HTTPS and use database-backed login limits across browsers.
- Gallery filters use stored metadata. Administration searches and pages through all revisions, with independent revision and series visibility controls.
- Added a private cloud map library with bounded drafts, revision conflicts, retry-safe saves, export/deletion and service-scoped favorites. SDL clients (desktop and Apple TV) sync favorites automatically and offer editor backup/restore through Network. Restores create separate local copies.
- Added up to 16 named local replay bookmarks, controller navigation, browser bookmarks and links to hosted replay moments with a followed tank. Older replay metadata remains readable.
- Added a controlled-failure endurance runner covering outages, cancellation, account replacement, save failure, publication retry and virtual gamepad reconnects, with CSV memory samples and a JSON recovery report.

### Persistent statistics, map publishing and controller recovery

- Corrected per-server match retention and added schema-27 career totals that survive history/replay cleanup, with retained-history backfill, account export/deletion and full-reset support.
- Game galleries show creator/revision information and available updates. Cloud editor publishing supports immutable owned revisions, unchanged-request retries and stale-edit protection; downloaded versions remain separate. AmigaOS cloud publishing uses a separate HTTPS worker.
- Controller removal retains signed-in profiles and player assignments. Local play waits, online inputs stay neutral, reversed reconnections restore device slots and Start can claim a replacement; held inputs are suppressed until released.
- An offline AI report exporter and public dashboard compare map/mode/difficulty results, paired uncertainty, stalls and objective contributions with sanitized sample replays.
- A CLI website doctor checks schema, storage, browser assets, native validator compatibility and optional SMTP greeting/TLS without sending mail or exposing credentials.

### Map revisions, operational health and contribution reports

- Schema 26 adds creator-owned map series/revisions and private dedicated-server health. Account pages publish/update maps with CSRF and stale-edit protection; historical IDs remain downloadable and ordinary discovery shows the latest revision.
- Map detail pages show previews, capacity, modes, verified creator identity, native validation/fairness diagnostics and revision history. Hidden maps cannot be revived by publishing a revision. Account deletion detaches ownership and scrubs author/contact metadata and revision notes.
- Public match payloads optionally include weapon damage, shots, tank hits, flags, checkpoints, control time and rescues; old uploads keep their existing format and show unavailable contribution data.
- Browser playback supports all current world artwork and Rhino, background event indexing, cancellable seeking and checksum mismatch reporting. Public API documentation describes resumable pairing, diagnostics, delivery acknowledgements and health telemetry.

### Recoverable server setup and match delivery

- Schema 25 adds hashed setup recovery capabilities and match delivery receipts. Prepare/commit pairing preserves a working credential until the daemon saves its replacement; repeated commits preserve identity, expiry and runtime binding.
- Public result uploads use an authenticated delivery ID with a payload hash, transactionally storing scores and the receipt together. Identical retries return the original acknowledgement; conflicting payloads return HTTP 409.
- A scoped read-only server diagnostic endpoint verifies credentials and current listing status without binding or replacing the running instance.
- Pending setup grants are cancelled on rotation/revocation, transfer, global sign-out and account deletion; full reset clears setup and delivery records.

### Dedicated-server PIN pairing

- Schema 24 adds hashed ten-minute setup PINs with transactional single-use redemption, per-IP/PIN limits, expiring hashed machine credentials, owner rotation/revocation controls and privacy cleanup. Existing active credentials receive a 90-day migration transition; pairing and public listing remain separate.

### Community map catalogue

- Added paged catalogue requests, literal name/author search and visible-ID
  favourites filters. Search/world/mode/favourites apply before pagination, so
  older matching maps remain discoverable. The original unpaged format remains
  available; paged text replies add a version marker and compatible mode keys.

### Server documentation

- Documented configurable lobby and match AFK handling, private warnings and
  the distinction between loading/catch-up and player inactivity.

### Blocking, notifications and moderation outcomes

- Schema 23 adds per-account contact blocks and moderation outcome states.
- Blocking is enforced for both friend requests and invitations, clears existing
  relationships/invites and does not restore them when unblocked. Blocks follow
  immutable account IDs and are erased on account deletion/full reset.
- Signed-in navigation shows pending social activity. Account social lists refresh
  without replacing other account forms or interrupting focused/unfinished inputs.
- The owner history distinguishes completed, failed, interrupted and legacy
  reported actions; only completed/legacy reports change active restrictions.
- Account exports include the owner's block list and retain credential exclusions.

### Friends, account exports and moderation

- Schema 22 adds mutually accepted cloud friendships, expiring public-server
  invitations and active moderation records with original event/expiry times.
- Accounts can accept, decline, cancel or remove friendships and send join/watch
  invitations. Invites last 15 minutes and never include server passwords.
- Password-confirmed JSON downloads include profile settings, friends, device
  activity and match statistics, excluding credentials and identity keys.
- Retry event IDs cannot restore a restriction after a later unban/unmute.
- Account deletion erases friendships/invitations and associated restriction data.

### Server ownership and administration

- Schema 21 adds private server administration history, last-known status and
  ownership offers requiring passwords and acceptance by the new owner.
- Owners see live online/offline/disconnected status, last contact, version,
  map and player counts; stale gameplay details are hidden.
- Owner-only history records admin changes, disconnects, ownership changes
  and duplicate-safe moderation reports without storing username snapshots.
- Account deletion anonymizes history and erases related moderation reasons;
  owned server deletion and complete data resets remove their event history.

### Website and downloads

- Public pages for the game, screenshots, clients and controls, documentation,
  source, servers, maps, statistics and credits.
- Platform-specific requirements and grouped architecture download links.
- Stable tagged GitHub releases supply client/server downloads, source links
  and checksums; drafts and prereleases are excluded.
- Cached release metadata and visible unavailable/stale states during outages.
- The client version endpoint uses the same release information and works
  without the listing database.
- Signed-in navigation shows the player's avatar and links to their account.

### Cloud accounts and player settings

- Schema 20 records cloud-owned public servers and per-server cloud admins.
- The owner account page adds/removes administrators and disconnects server
  credentials. Ownership cannot be delegated or removed by another admin.
- Scoped machine credentials authenticate public listings, reports and ticket
  checks; credentials are hashed in the database and cannot access player sessions.
- Account deletion and full data resets remove server ownership/admin associations
  and invalidate their machine credentials without erasing anonymous match results.

- Username/password registration and sign-in, with permanent usernames,
  configurable password requirements and visible validation messages.
- Configurable email activation, activation resending and automatic website
  sign-in when an activation or email-change link is verified.
- Configurable SMTP relay, port, encryption, authentication and sender address;
  password recovery is disabled when mail is not configured.
- Confirmed email replacement, cancellation of pending email changes, and
  password changes that revoke other sessions.
- Apple TV PIN pairing through the account website.
- Avatar and favourite-tank pickers with tank artwork, speed, armour, damage
  and rate of fire; selections save automatically.
- Shared appearance preferences and separate steering preferences for each
  client platform, with revision checks against stale saves.
- Preference conflicts offer **Use cloud settings** or **Keep this device's
  settings** without requiring another sign-in; saves retain revision checks.
- Signed-in browsers and game clients are listed with approximate activity,
  individual session revocation and sign-out everywhere.
- Account deletion removes central private account data, keeps anonymised
  match/team results and removes the player's name from hosted replay headers.

### Servers, statistics and community maps

- Public server announcements, expiry, UDP probing and trusted-proxy/NAT
  configuration, with player counts and server information.
- Public-server join tickets are issued and verified by the account service;
  dedicated servers do not need a website registration or shared server secret.
- Match history, ratings, leaderboards, configured seasonal ladders and hosted
  replay downloads.
- Activity charts and optional event webhooks.
- Bundled and community map galleries with previews, world/game-mode filters,
  map downloads and map sharing from the editor.

### Administration and deployment

- Configuration in `config.inc.php`, including database, account, SMTP,
  listing, proxy, ladder and webhook settings.
- Versioned CLI database migrations through schema 24, with optional separate
  migration credentials and tracked browser/game sessions.
- An explicit reset tool for accounts and community/statistics data while
  retaining the database schema and site configuration.
- Website refresh tooling preserves private configuration, uploaded data and
  existing downloads, and checks incoming PHP before copying it into place.
- Account/API, migration, release-download and browser autosave regression
  checks use isolated fixtures rather than the deployed service.
