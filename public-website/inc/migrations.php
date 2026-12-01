<?php
// SPDX-License-Identifier: MIT
// The listing's database, version by version (MariaDB / MySQL). Each step runs once, in
// order; the version reached is kept in the table ofp_meta. Run them with
//     php inc/migrate.php            (status: where the database is, what's to do)
//     php inc/migrate.php up         (do it)
// as a user that may create and alter tables: 'db_admin' in config.inc.php, or 'db'.
// With 'create_tables' => true the site does it by itself, with the 'db' user.

function ofp_migrations(): array
{
    return [
        1 => ['the servers, their player counts, the rate limit (0.1)', [
            "CREATE TABLE IF NOT EXISTS servers (
               host VARCHAR(128) NOT NULL, port INT UNSIGNED NOT NULL, name VARCHAR(48), build INT UNSIGNED,
               players TINYINT UNSIGNED, max_players TINYINT UNSIGNED, password TINYINT UNSIGNED, running TINYINT UNSIGNED,
               match_players TINYINT UNSIGNED, mode VARCHAR(12), world VARCHAR(16), map VARCHAR(32), motd VARCHAR(200),
               ping_ms INT UNSIGNED, matches INT UNSIGNED, started INT UNSIGNED, first_seen INT UNSIGNED, last_seen INT UNSIGNED,
               PRIMARY KEY (host, port), KEY last_seen (last_seen)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE TABLE IF NOT EXISTS samples (
               host VARCHAR(128) NOT NULL, port INT UNSIGNED NOT NULL, at INT UNSIGNED NOT NULL, players TINYINT UNSIGNED,
               running TINYINT UNSIGNED, KEY samples_srv (host, port, at), KEY samples_at (at)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE TABLE IF NOT EXISTS hits (ip VARCHAR(64) NOT NULL, at INT UNSIGNED NOT NULL, KEY hits_ip (ip, at))
               ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        ]],
        2 => ['leaderboards and the match history with replays (0.2)', [
            "CREATE TABLE IF NOT EXISTS leaders (
               host VARCHAR(128) NOT NULL, port INT UNSIGNED NOT NULL, server_name VARCHAR(48), name VARCHAR(16) NOT NULL,
               rating SMALLINT UNSIGNED, wins INT UNSIGNED, matches INT UNSIGNED, score BIGINT, updated INT UNSIGNED,
               PRIMARY KEY (host, port, name), KEY rating (rating)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE TABLE IF NOT EXISTS matches (
               id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT, host VARCHAR(128) NOT NULL, port INT UNSIGNED NOT NULL,
               server_name VARCHAR(48), ended INT UNSIGNED NOT NULL, seconds INT UNSIGNED, mode VARCHAR(12), world VARCHAR(16),
               map VARCHAR(32), winner VARCHAR(10), players TEXT, has_replay TINYINT UNSIGNED DEFAULT 0,
               PRIMARY KEY (id), KEY server_ended (host, port, ended), KEY ended (ended)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE TABLE IF NOT EXISTS replays (match_id BIGINT UNSIGNED NOT NULL, replay MEDIUMBLOB, PRIMARY KEY (match_id))
               ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        ]],
        3 => ['how each server\'s matches go, and its version (0.3)', [
            "ALTER TABLE servers ADD COLUMN IF NOT EXISTS time_limit INT UNSIGNED, ADD COLUMN IF NOT EXISTS time_rule VARCHAR(8),
               ADD COLUMN IF NOT EXISTS bots VARCHAR(8), ADD COLUMN IF NOT EXISTS watching VARCHAR(8),
               ADD COLUMN IF NOT EXISTS maps SMALLINT UNSIGNED, ADD COLUMN IF NOT EXISTS rotation VARCHAR(8),
               ADD COLUMN IF NOT EXISTS version VARCHAR(16)",
        ]],
        4 => ['who\'s on each server, and the map gallery (0.4)', [
            "ALTER TABLE servers ADD COLUMN IF NOT EXISTS people VARCHAR(400)",
            "CREATE TABLE IF NOT EXISTS gallery (
               id INT UNSIGNED NOT NULL AUTO_INCREMENT, name VARCHAR(40) NOT NULL, author VARCHAR(16), world VARCHAR(16),
               time VARCHAR(8), hash CHAR(40) NOT NULL, text MEDIUMTEXT NOT NULL, size INT UNSIGNED, uploaded INT UNSIGNED,
               downloads INT UNSIGNED DEFAULT 0, ip VARCHAR(64), hidden TINYINT UNSIGNED DEFAULT 0,
               PRIMARY KEY (id), UNIQUE KEY hash (hash), KEY name (name), KEY uploaded (uploaded)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        ]],
        5 => ['the match that\'s on: how far in, the score (0.9)', [
            "ALTER TABLE servers ADD COLUMN IF NOT EXISTS elapsed INT UNSIGNED, ADD COLUMN IF NOT EXISTS score_camp INT,
               ADD COLUMN IF NOT EXISTS score_fortress INT",
        ]],
        6 => ['the daily challenge (0.9)', [
            "CREATE TABLE IF NOT EXISTS daily (
               id INT UNSIGNED NOT NULL AUTO_INCREMENT, day INT UNSIGNED NOT NULL, name VARCHAR(16) NOT NULL,
               ticks INT UNSIGNED NOT NULL, verified TINYINT UNSIGNED DEFAULT 0, replay MEDIUMBLOB, at INT UNSIGNED, ip VARCHAR(64),
               PRIMARY KEY (id), UNIQUE KEY day_name (day, name), KEY day_ticks (day, ticks)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        ]],
        7 => ['the daily challenge: checked in the background, unusual times marked (0.9)', [
            "CREATE TABLE IF NOT EXISTS daily_queue (
               id INT UNSIGNED NOT NULL AUTO_INCREMENT, day INT UNSIGNED NOT NULL, name VARCHAR(16) NOT NULL,
               ticks INT UNSIGNED NOT NULL, replay MEDIUMBLOB, at INT UNSIGNED, ip VARCHAR(64),
               PRIMARY KEY (id), KEY at (at)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "ALTER TABLE daily ADD COLUMN IF NOT EXISTS flag VARCHAR(40)",
        ]],
        8 => ['matches live on the web site (0.9)', [
            "CREATE TABLE IF NOT EXISTS live (
               host VARCHAR(128) NOT NULL, port INT UNSIGNED NOT NULL, replay MEDIUMBLOB, updated INT UNSIGNED,
               PRIMARY KEY (host, port)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        ]],
        9 => ['each server\'s mode: capture the flag, conquest, the deathmatches (0.9)', [
            "ALTER TABLE servers ADD COLUMN IF NOT EXISTS goal VARCHAR(16)",
        ]],
        10 => ['each match\'s mode: the leaderboards per mode (0.1)', [
            "ALTER TABLE matches ADD COLUMN IF NOT EXISTS goal VARCHAR(16)",
            "CREATE INDEX IF NOT EXISTS matches_goal ON matches (goal, ended)",
        ]],
        11 => ['the gallery\'s pictures: worked out once for each map (0.1)', [
            "ALTER TABLE gallery ADD COLUMN IF NOT EXISTS thumb TEXT",
        ]],
        12 => ['servers reached by a join code only, not on the list (0.1)', [
            "ALTER TABLE servers ADD COLUMN IF NOT EXISTS hidden TINYINT UNSIGNED NOT NULL DEFAULT 0",
        ]],
        13 => ['NAT traversal: how a server is seen from the internet, and players who want in (0.1)', [
            "ALTER TABLE servers ADD COLUMN IF NOT EXISTS stun VARCHAR(64)",
            "CREATE TABLE IF NOT EXISTS punch (
               host VARCHAR(128) NOT NULL, port INT UNSIGNED NOT NULL, ip VARCHAR(64) NOT NULL, cport INT UNSIGNED NOT NULL,
               at INT UNSIGNED NOT NULL, KEY punch_server (host, port, at)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        ]],
        14 => ['cloud accounts, device sign-in and verified player statistics (0.1)', [
            "ALTER TABLE servers ADD COLUMN IF NOT EXISTS cloud_server VARCHAR(32)",
            "CREATE TABLE IF NOT EXISTS accounts (id CHAR(32) NOT NULL PRIMARY KEY, username VARCHAR(15) NOT NULL, username_key VARCHAR(15) NOT NULL UNIQUE, email VARCHAR(254) NOT NULL UNIQUE, password_hash VARCHAR(255) NOT NULL, player_key CHAR(64) NOT NULL, created BIGINT NOT NULL, password_changed BIGINT NOT NULL) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE TABLE IF NOT EXISTS account_sessions (token_hash CHAR(64) NOT NULL PRIMARY KEY, account_id CHAR(32) NOT NULL, expires BIGINT NOT NULL) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE TABLE IF NOT EXISTS account_tickets (token_hash CHAR(64) NOT NULL PRIMARY KEY, account_id CHAR(32) NOT NULL, server VARCHAR(32) NOT NULL, server_id CHAR(32) NOT NULL, nonce CHAR(16) NOT NULL, key_id CHAR(32) NOT NULL, expires BIGINT NOT NULL) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE TABLE IF NOT EXISTS account_resets (token_hash CHAR(64) NOT NULL PRIMARY KEY, account_id CHAR(32) NOT NULL, expires BIGINT NOT NULL) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE TABLE IF NOT EXISTS account_devices (token_hash CHAR(64) NOT NULL PRIMARY KEY, pin CHAR(8) NOT NULL UNIQUE, expires BIGINT NOT NULL, account_id CHAR(32)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE TABLE IF NOT EXISTS account_limits (bucket CHAR(64) NOT NULL PRIMARY KEY, started BIGINT NOT NULL, attempts INT NOT NULL) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE TABLE IF NOT EXISTS account_results (match_id BIGINT NOT NULL, account_id CHAR(32) NOT NULL, won INT NOT NULL, kills INT NOT NULL, score BIGINT NOT NULL, PRIMARY KEY(match_id, account_id)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE INDEX IF NOT EXISTS sessions_account ON account_sessions (account_id)",
            "CREATE INDEX IF NOT EXISTS results_account ON account_results (account_id)",
            "CREATE INDEX IF NOT EXISTS tickets_expires ON account_tickets (expires)",
            "CREATE INDEX IF NOT EXISTS sessions_expires ON account_sessions (expires)",

        ]],
        15 => ['optional email activation and single-use verification links (0.1)', [
            // Existing accounts stay active; new registrations explicitly set their activation state.
            "ALTER TABLE accounts ADD COLUMN IF NOT EXISTS email_verified TINYINT UNSIGNED NOT NULL DEFAULT 1",
            "CREATE TABLE IF NOT EXISTS account_verifications (token_hash CHAR(64) NOT NULL PRIMARY KEY, account_id CHAR(32) NOT NULL, expires BIGINT NOT NULL, KEY verification_account (account_id), KEY verification_expires (expires)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        ]],
        16 => ['cloud profile preferences and anonymous match history (0.1)', [
            "CREATE TABLE IF NOT EXISTS account_preferences (account_id CHAR(32) NOT NULL PRIMARY KEY, favorite_tank TINYINT UNSIGNED NOT NULL, avatar TINYINT UNSIGNED NOT NULL, steering TINYINT UNSIGNED NOT NULL) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE TABLE IF NOT EXISTS deleted_accounts (id CHAR(32) NOT NULL PRIMARY KEY, ladder_teams TEXT NOT NULL) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        ]],
        17 => ['steering preferences per client platform (0.1)', [
            "CREATE TABLE IF NOT EXISTS account_client_preferences (account_id CHAR(32) NOT NULL, client VARCHAR(12) NOT NULL, steering TINYINT UNSIGNED NOT NULL, PRIMARY KEY(account_id, client)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        ]],
        18 => ['confirmed account email changes (0.1)', [
            "CREATE TABLE IF NOT EXISTS account_email_changes (account_id CHAR(32) NOT NULL PRIMARY KEY, token_hash CHAR(64) NOT NULL UNIQUE, new_email VARCHAR(254) NOT NULL, expires BIGINT NOT NULL, KEY email_change_expires (expires)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        ]],
        19 => ['revocable browser and game sessions (0.1)', [
            "ALTER TABLE account_sessions ADD COLUMN IF NOT EXISTS public_id CHAR(32) NULL, ADD COLUMN IF NOT EXISTS device VARCHAR(40) NOT NULL DEFAULT 'Unknown client', ADD COLUMN IF NOT EXISTS created BIGINT NOT NULL DEFAULT 0, ADD COLUMN IF NOT EXISTS last_used BIGINT NOT NULL DEFAULT 0",
            "UPDATE account_sessions SET public_id = SUBSTRING(SHA2(token_hash, 256), 1, 32) WHERE public_id IS NULL",
            "CREATE UNIQUE INDEX IF NOT EXISTS sessions_public_id ON account_sessions(public_id)",
        ]],
        20 => ['cloud-owned public servers and delegated administrators (0.1)', [
            "CREATE TABLE IF NOT EXISTS owned_servers (id CHAR(32) NOT NULL PRIMARY KEY, owner_id CHAR(32) NOT NULL, token_hash CHAR(64) NULL UNIQUE, runtime_id CHAR(32) NULL, name VARCHAR(40) NOT NULL, created BIGINT NOT NULL, updated BIGINT NOT NULL, KEY owned_servers_owner(owner_id)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE TABLE IF NOT EXISTS owned_server_admins (server_id CHAR(32) NOT NULL, account_id CHAR(32) NOT NULL, PRIMARY KEY(server_id,account_id), KEY owned_admin_account(account_id)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        ]],
        21 => ['server ownership transfers, administration history and status (0.1)', [
            "ALTER TABLE owned_servers ADD COLUMN IF NOT EXISTS transfer_to CHAR(32) NULL, ADD COLUMN IF NOT EXISTS transfer_expires BIGINT NOT NULL DEFAULT 0, ADD COLUMN IF NOT EXISTS last_contact BIGINT NOT NULL DEFAULT 0, ADD COLUMN IF NOT EXISTS version VARCHAR(48) NOT NULL DEFAULT '', ADD COLUMN IF NOT EXISTS map VARCHAR(32) NOT NULL DEFAULT '', ADD COLUMN IF NOT EXISTS players INT NOT NULL DEFAULT 0, ADD COLUMN IF NOT EXISTS max_players INT NOT NULL DEFAULT 0, ADD COLUMN IF NOT EXISTS running INT NOT NULL DEFAULT 0, ADD COLUMN IF NOT EXISTS reported_online INT NOT NULL DEFAULT 0",
            "CREATE TABLE IF NOT EXISTS owned_server_events (seq BIGINT UNSIGNED NOT NULL AUTO_INCREMENT UNIQUE, server_id CHAR(32) NOT NULL, event_id CHAR(32) NOT NULL, at BIGINT NOT NULL, action VARCHAR(32) NOT NULL, actor_id CHAR(32) NULL, target_id CHAR(32) NULL, reason VARCHAR(160) NOT NULL DEFAULT '', PRIMARY KEY(server_id,event_id), KEY owned_events_time(server_id,at)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        ]],
        22 => ['cloud friends, invitations and moderation expiry (0.1)', [
            "CREATE TABLE IF NOT EXISTS account_friends (lo_id CHAR(32) NOT NULL, hi_id CHAR(32) NOT NULL, requester CHAR(32) NOT NULL, accepted TINYINT NOT NULL DEFAULT 0, created BIGINT NOT NULL, PRIMARY KEY(lo_id,hi_id), KEY friends_hi(hi_id)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE TABLE IF NOT EXISTS account_invites (id CHAR(32) NOT NULL PRIMARY KEY, sender_id CHAR(32) NOT NULL, recipient_id CHAR(32) NOT NULL, server_id CHAR(32) NOT NULL, kind VARCHAR(8) NOT NULL, created BIGINT NOT NULL, expires BIGINT NOT NULL, KEY invites_recipient(recipient_id,expires)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "ALTER TABLE owned_server_events ADD COLUMN IF NOT EXISTS expires BIGINT NOT NULL DEFAULT 0, ADD COLUMN IF NOT EXISTS occurred BIGINT NOT NULL DEFAULT 0",
            "CREATE TABLE IF NOT EXISTS owned_server_restrictions (server_id CHAR(32) NOT NULL, account_id CHAR(32) NOT NULL, kind VARCHAR(8) NOT NULL, expires BIGINT NOT NULL DEFAULT 0, reason VARCHAR(160) NOT NULL DEFAULT '', actor_id CHAR(32) NULL, PRIMARY KEY(server_id,account_id,kind)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        ]],
        23 => ['contact blocking and moderation outcomes (0.1)', [
            "CREATE TABLE IF NOT EXISTS account_blocks (account_id CHAR(32) NOT NULL, blocked_id CHAR(32) NOT NULL, created BIGINT NOT NULL, PRIMARY KEY(account_id,blocked_id), KEY blocks_target(blocked_id)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "ALTER TABLE owned_server_events ADD COLUMN IF NOT EXISTS outcome VARCHAR(16) NOT NULL DEFAULT 'reported'",
        ]],
        24 => ['one-time server setup PINs and expiring machine credentials (0.1)', [
            "ALTER TABLE owned_servers ADD COLUMN IF NOT EXISTS credential_expires BIGINT NOT NULL DEFAULT 0",
            "UPDATE owned_servers SET credential_expires=UNIX_TIMESTAMP()+7776000 WHERE token_hash IS NOT NULL AND credential_expires=0",
            "CREATE TABLE IF NOT EXISTS owned_server_pairings (id CHAR(32) NOT NULL PRIMARY KEY, pin_hash CHAR(64) NOT NULL UNIQUE, owner_id CHAR(32) NOT NULL, server_id CHAR(32) NULL, name VARCHAR(40) NOT NULL, created BIGINT NOT NULL, expires BIGINT NOT NULL, KEY server_pair_owner(owner_id), KEY server_pair_server(server_id), KEY server_pair_expiry(expires)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        ]],
        25 => ['durable match delivery receipts and resumable server setup (0.1)', [
            "CREATE TABLE IF NOT EXISTS match_receipts (server_id CHAR(32) NOT NULL, event_id CHAR(32) NOT NULL, payload_hash CHAR(64) NOT NULL, match_id BIGINT UNSIGNED NOT NULL, created BIGINT NOT NULL, PRIMARY KEY(server_id,event_id), KEY match_receipt_created(created)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE TABLE IF NOT EXISTS owned_server_setups (attempt_hash CHAR(64) NOT NULL PRIMARY KEY, owner_id CHAR(32) NOT NULL, server_id CHAR(32) NOT NULL, credential_hash CHAR(64) NOT NULL, base_hash CHAR(64) NULL, credential_expires BIGINT NOT NULL, expires BIGINT NOT NULL, committed TINYINT NOT NULL DEFAULT 0, is_new TINYINT NOT NULL DEFAULT 0, KEY server_setup_server(server_id), KEY server_setup_expiry(expires)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        ]],
        26 => ['owned map revisions and private server health (0.1)', [
            "ALTER TABLE owned_servers ADD health TEXT NULL, ADD health_updated BIGINT NOT NULL DEFAULT 0",
            "CREATE TABLE IF NOT EXISTS map_series (id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT PRIMARY KEY, owner_id CHAR(32) NULL, latest_id BIGINT UNSIGNED NOT NULL, created BIGINT NOT NULL, KEY map_series_owner(owner_id)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE TABLE IF NOT EXISTS map_versions (map_id BIGINT UNSIGNED NOT NULL PRIMARY KEY, series_id BIGINT UNSIGNED NOT NULL, revision INT UNSIGNED NOT NULL, note VARCHAR(240) NOT NULL DEFAULT '', analysis MEDIUMTEXT NULL, UNIQUE KEY map_series_revision(series_id,revision)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        ]],
        27 => ['persistent career statistics (0.1)', [
            "CREATE TABLE IF NOT EXISTS account_career (account_id CHAR(32) NOT NULL PRIMARY KEY, played BIGINT NOT NULL DEFAULT 0,won BIGINT NOT NULL DEFAULT 0,kills BIGINT NOT NULL DEFAULT 0,score BIGINT NOT NULL DEFAULT 0,measured BIGINT NOT NULL DEFAULT 0,damage BIGINT NOT NULL DEFAULT 0,shots BIGINT NOT NULL DEFAULT 0,hits BIGINT NOT NULL DEFAULT 0,flags BIGINT NOT NULL DEFAULT 0,checkpoints BIGINT NOT NULL DEFAULT 0,objective_seconds BIGINT NOT NULL DEFAULT 0,rescued BIGINT NOT NULL DEFAULT 0) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            static function(PDO $db): void {require_once __DIR__.'/career.php';ofp_career_backfill($db,true);},
        ]],
        28 => ['indexed gallery and private cloud map library (0.1)', [
            "CREATE TABLE IF NOT EXISTS gallery_meta (map_id BIGINT UNSIGNED NOT NULL PRIMARY KEY, header_author VARCHAR(80) NOT NULL, description TEXT NOT NULL, contact VARCHAR(254) NOT NULL, search_text VARCHAR(300) NOT NULL) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE TABLE IF NOT EXISTS gallery_modes (map_id BIGINT UNSIGNED NOT NULL, mode VARCHAR(24) NOT NULL, PRIMARY KEY(map_id,mode), KEY gallery_mode(mode,map_id)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE INDEX IF NOT EXISTS gallery_catalogue ON gallery(hidden,world,uploaded,id)",
            static function(PDO $db): void {require_once __DIR__.'/listing.php';ofp_gallery_backfill($db);},
            "CREATE TABLE IF NOT EXISTS account_map_favorites (account_id CHAR(32) NOT NULL, service VARCHAR(256) NOT NULL, map_id BIGINT UNSIGNED NOT NULL, PRIMARY KEY(account_id,service,map_id)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
            "CREATE TABLE IF NOT EXISTS account_map_drafts (id CHAR(32) NOT NULL PRIMARY KEY, account_id CHAR(32) NOT NULL, name VARCHAR(64) NOT NULL, text MEDIUMTEXT NOT NULL, revision INT UNSIGNED NOT NULL, updated BIGINT NOT NULL, KEY draft_owner(account_id,updated)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        ]],
        29 => ['bounded resumable account anonymization (0.1)', [
            "CREATE TABLE IF NOT EXISTS account_erasures (account_id CHAR(32) NOT NULL PRIMARY KEY,username_key VARCHAR(15) NOT NULL UNIQUE,payload TEXT NOT NULL,phase INT NOT NULL DEFAULT 0,cursor_id BIGINT UNSIGNED NOT NULL DEFAULT 0,cursor_host VARCHAR(128) NOT NULL DEFAULT '',cursor_port INT NOT NULL DEFAULT 0,scanned BIGINT UNSIGNED NOT NULL DEFAULT 0,created BIGINT NOT NULL,updated BIGINT NOT NULL) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        ]],
    ];
}

function ofp_schema_latest(): int { return max(array_keys(ofp_migrations())); }

// where a database is: from ofp_meta, or (made before there was one) from what's in it
function ofp_schema_version(PDO $db): int
{
    try {
        $v = $db->query("SELECT v FROM ofp_meta WHERE k = 'schema_version'")->fetchColumn();
        if ($v !== false) return (int)$v;
    } catch (Throwable $e) { }
    $tables = array_map('strtolower', $db->query('SHOW TABLES')->fetchAll(PDO::FETCH_COLUMN));
    if (!in_array('servers', $tables, true)) return 0;
    $cols = $db->query('SHOW COLUMNS FROM servers')->fetchAll(PDO::FETCH_COLUMN);
    if (in_array('version', $cols, true)) return 3;
    if (in_array('matches', $tables, true)) return 2;
    return 1;
}

// bring it up to date; returns what was done (one line a step)
function ofp_migrate(PDO $db, bool $dry = false): array
{
    $locked=false;$lock='openfp-schema:'.sha1((string)$db->query('SELECT DATABASE()')->fetchColumn());
    if(!$dry){$q=$db->prepare('SELECT GET_LOCK(?,30)');$q->execute([$lock]);if((int)$q->fetchColumn()!==1)throw new RuntimeException('Another schema migration is running. Try again later.');$locked=true;}
    try{
    $done = [];
    $now = ofp_schema_version($db);
    foreach (ofp_migrations() as $v => [$what, $steps]) {
        if ($v <= $now) continue;
        if ($dry) { $done[] = "$v: $what (to do)"; continue; }
        foreach ($steps as $sql) {if(is_callable($sql))$sql($db);else $db->exec($sql);}
        $db->exec('CREATE TABLE IF NOT EXISTS ofp_meta (k VARCHAR(32) NOT NULL PRIMARY KEY, v VARCHAR(64)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4');
        $db->prepare("REPLACE INTO ofp_meta (k, v) VALUES ('schema_version', ?)")->execute([(string)$v]);
        $done[] = "$v: $what";
    }
    return $done;
    }finally{if($locked){$q=$db->prepare('SELECT RELEASE_LOCK(?)');$q->execute([$lock]);}}
}
