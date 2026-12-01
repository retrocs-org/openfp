<?php
// SPDX-License-Identifier: MIT
require_once __DIR__ . '/listing.php';

function ofp_account_config(): array {
    $c = array_merge(['enabled' => true, 'session_days' => 30, 'password_min_length' => 12,
        'require_email_verification' => true], ofp_settings()['accounts'] ?? []);
    $c['password_min_length'] = max(4, min(72, (int)$c['password_min_length']));
    return $c;
}
function ofp_account_active(array $account): bool {
    return !ofp_account_config()['require_email_verification'] || !empty($account['email_verified']);
}
function ofp_account_id_active(PDO $db, string $id): bool {
    $q = $db->prepare('SELECT email_verified FROM accounts WHERE id = ?'); $q->execute([$id]);
    $a = $q->fetch(PDO::FETCH_ASSOC);
    return $a && ofp_account_active($a);
}
function ofp_account_https(): bool {
    if (($_SERVER['HTTPS'] ?? '') !== '' && $_SERVER['HTTPS'] !== 'off') return true;
    // Forwarded TLS is trusted only from configured reverse proxies.
    foreach (ofp_config()['trusted_proxies'] as $proxy)
        if (ofp_ip_in($_SERVER['REMOTE_ADDR'] ?? '', [$proxy]) && ($_SERVER['HTTP_X_FORWARDED_PROTO'] ?? '') === 'https') return true;
    return false;
}
function ofp_account_password(string $password): string {
    $min = ofp_account_config()['password_min_length'];
    $length = preg_match_all('/./us', $password);
    if ($length === false || $length < $min || strlen($password) > 72 || str_contains($password, "\0"))
        throw new InvalidArgumentException("Use at least $min characters for your password, with a maximum of 72 bytes.");
    return password_hash($password, PASSWORD_DEFAULT);
}
function ofp_account_register(PDO $db, string $name, string $email, string $password): string {
    $name = trim($name); $email = strtolower(trim($email));
    if (!preg_match('/\A[A-Za-z][A-Za-z0-9_]{2,14}\z/D', $name))
        throw new InvalidArgumentException('Username: 3–15 letters, numbers or underscores; start with a letter.');
    if (strlen($email) > 254 || !filter_var($email, FILTER_VALIDATE_EMAIL)) throw new InvalidArgumentException('Enter a valid email address.');
    $reserved=$db->prepare('SELECT 1 FROM account_erasures WHERE username_key=?');$reserved->execute([strtolower($name)]);if($reserved->fetchColumn())throw new InvalidArgumentException('That username is temporarily unavailable.');
    $hash = ofp_account_password($password);
    $verify = (bool)ofp_account_config()['require_email_verification'];
    require_once __DIR__ . '/smtp.php';
    if ($verify && !ofp_smtp_ready())
        throw new InvalidArgumentException('Account creation is unavailable: email activation needs the site mail service.');
    $id = bin2hex(random_bytes(16));
    try {
        $db->prepare('INSERT INTO accounts(id, username, username_key, email, password_hash, player_key, created, password_changed, email_verified) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?)')
           ->execute([$id, $name, strtolower($name), $email, $hash, bin2hex(random_bytes(32)), time(), time(), $verify ? 0 : 1]);
    } catch (PDOException $e) {
        if (in_array((string)$e->getCode(), ['23000', '23505'], true)) throw new InvalidArgumentException('That username or email is already registered.');
        throw $e;
    }
    if ($verify) {
        try { ofp_account_activation_request($db, $email); }
        catch (Throwable $e) {
            error_log('OpenFP activation mail failed.');
            throw new InvalidArgumentException('Account created, but the activation email could not be sent. Try Resend activation email in a minute.');
        }
    }
    return $id;
}
function ofp_account_login(PDO $db, string $identifier, string $password, bool $byEmail = false): ?array {
    $q = $db->prepare($byEmail ? 'SELECT * FROM accounts WHERE email = ?' :
                                 'SELECT * FROM accounts WHERE username_key = ?');
    $q->execute([strtolower(trim($identifier))]);
    $a = $q->fetch(PDO::FETCH_ASSOC);
    // A missing user still pays the password-verification cost, at the cost real accounts use
    // (PASSWORD_DEFAULT: bcrypt 10 before PHP 8.4, 12 from 8.4; logins rehash old accounts to it),
    // so the time taken doesn't tell which usernames exist. Random passwords, never usable.
    $dummy = PHP_VERSION_ID >= 80400 ? '$2y$12$2Eb2H.BDZuWjEB7RrMgGU.Jo0ZK7yjLGa236Sp/.ZjNguWX5HkqmS'
                                     : '$2y$10$S/UWgNbjkSjAfTTIJcESk.2f1XHcQwt.rrfFHDwSz56m3ozvVtg0y';
    $hash = $a['password_hash'] ?? $dummy;
    $ok = strlen($password) <= 72 && !str_contains($password, "\0") && password_verify($password, $hash);
    if (!$ok || !$a) return null;
    if (!ofp_account_active($a))
        throw new InvalidArgumentException('Activate your account using the email link before signing in.');
    if (password_needs_rehash($a['password_hash'], PASSWORD_DEFAULT))
        $db->prepare('UPDATE accounts SET password_hash = ? WHERE id = ?')->execute([$a['password_hash'] = password_hash($password, PASSWORD_DEFAULT), $a['id']]);
    return $a;
}
function ofp_account_session(PDO $db, string $id, string $client = ''): string {
    if (!ofp_account_id_active($db, $id)) throw new InvalidArgumentException('Activate your account before signing in.');
    $token = bin2hex(random_bytes(32));
    $days = max(1, min(90, (int)ofp_account_config()['session_days']));
    $labels = ['web'=>'Web browser', 'macos'=>'macOS', 'windows'=>'Windows', 'linux'=>'Linux', 'amigaos'=>'AmigaOS', 'tvos'=>'Apple TV', ''=>'Game client'];
    $device = $labels[$client] ?? 'Game client';
    $db->prepare('INSERT INTO account_sessions(token_hash, account_id, expires, public_id, device, created, last_used) VALUES(?, ?, ?, ?, ?, ?, ?)')
       ->execute([hash('sha256', $token), $id, time() + $days * 86400, bin2hex(random_bytes(16)), $device, time(), time()]);
    return $token;
}
function ofp_account_from_token(PDO $db, string $token): ?array {
    if (!preg_match('/\A[0-9a-f]{64}\z/D', $token)) return null;
    $q = $db->prepare('SELECT a.* FROM accounts a JOIN account_sessions s ON s.account_id = a.id WHERE s.token_hash = ? AND s.expires > ?');
    $q->execute([hash('sha256', $token), time()]); $a = $q->fetch(PDO::FETCH_ASSOC);
    if (!$a || !ofp_account_active($a)) return null;
    $db->prepare('UPDATE account_sessions SET last_used = ? WHERE token_hash = ? AND last_used < ?')->execute([time(), hash('sha256', $token), time() - 60]);
    return $a;
}
function ofp_account_sessions(PDO $db, string $id, string $current = ''): array {
    $q = $db->prepare('SELECT public_id, device, created, last_used, expires, token_hash FROM account_sessions WHERE account_id = ? AND expires > ? ORDER BY last_used DESC, created DESC LIMIT 100');
    $q->execute([$id, time()]); $rows = $q->fetchAll(PDO::FETCH_ASSOC);
    foreach ($rows as &$row) { $row['current'] = $current !== '' && hash_equals($row['token_hash'], hash('sha256', $current)); unset($row['token_hash']); }
    return $rows;
}
function ofp_account_revoke_session(PDO $db, string $id, string $publicId): bool {
    if (!preg_match('/\A[0-9a-f]{32}\z/D', $publicId)) throw new InvalidArgumentException('Choose a valid signed-in device.');
    $db->beginTransaction();
    try {
        $q = $db->prepare('DELETE FROM account_sessions WHERE account_id = ? AND public_id = ?'); $q->execute([$id, $publicId]);
        $removed = $q->rowCount() > 0;
        if ($removed) $db->prepare('DELETE FROM account_tickets WHERE account_id = ?')->execute([$id]);
        $db->commit(); return $removed;
    } catch (Throwable $e) { $db->rollBack(); throw $e; }
}
function ofp_account_revoke_all(PDO $db, string $id): void {
    $db->beginTransaction();
    try {
        foreach (['account_sessions', 'account_tickets', 'account_devices'] as $table)
            $db->prepare("DELETE FROM $table WHERE account_id = ?")->execute([$id]);
        $db->prepare('DELETE FROM owned_server_pairings WHERE owner_id=?')->execute([$id]);
        $db->prepare('DELETE FROM owned_server_setups WHERE owner_id=? AND committed=0')->execute([$id]);
        $db->commit();
    } catch (Throwable $e) { $db->rollBack(); throw $e; }
}
function ofp_account_rate(PDO $db, string $scope, int $limit, int $seconds): bool {
    $key = hash('sha256', $scope);
    // Serialize each limiter bucket; works across PHP workers and ignores client sessions.
    $db->beginTransaction();
    try {
        $driver = $db->getAttribute(PDO::ATTR_DRIVER_NAME);
        $sql = $driver === 'sqlite' ? 'INSERT OR IGNORE INTO account_limits(bucket, started, attempts) VALUES(?, ?, 0)' :
               'INSERT IGNORE INTO account_limits(bucket, started, attempts) VALUES(?, ?, 0)';
        $db->prepare($sql)->execute([$key, time()]);
        $q = $db->prepare('SELECT started, attempts FROM account_limits WHERE bucket = ?' . ($driver === 'sqlite' ? '' : ' FOR UPDATE'));
        $q->execute([$key]); $v = $q->fetch(PDO::FETCH_ASSOC);
        $fresh = (int)$v['started'] <= time() - $seconds;
        $n = $fresh ? 1 : (int)$v['attempts'] + 1;
        $db->prepare('UPDATE account_limits SET started = ?, attempts = ? WHERE bucket = ?')->execute([$fresh ? time() : $v['started'], min(1000000, $n), $key]);
        $db->commit(); return $n <= $limit;
    } catch (Throwable $e) { $db->rollBack(); throw $e; }
}
require_once __DIR__ . '/account-servers.php';
function ofp_cloud_ticket(PDO $db, array $a, string $serverId, string $nonce, string $keyId): string {
    if (!ofp_account_id_active($db, $a['id'])) throw new InvalidArgumentException('Activate your account before joining a public server.');
    if (!preg_match('/\A[0-9a-f]{32}\z/D', $serverId) ||
        !preg_match('/\A[0-9a-f]{16}\z/D', $nonce) || !preg_match('/\A[0-9a-f]{32}\z/D', $keyId)) throw new InvalidArgumentException('Invalid server challenge.');
    $verifier = hash('sha256', hex2bin($a['player_key']) . hex2bin($serverId), true);
    if (!hash_equals(substr(hash('sha256', $verifier), 0, 32), $keyId)) throw new InvalidArgumentException('Profile key does not match the cloud account.');
    $token = bin2hex(random_bytes(32));
    $db->prepare('INSERT INTO account_tickets(token_hash, account_id, server, server_id, nonce, key_id, expires) VALUES(?, ?, ?, ?, ?, ?, ?)')
       ->execute([hash('sha256', $token), $a['id'], $serverId, $serverId, $nonce, $keyId, time() + 60]);
    return $token;
}
function ofp_cloud_verify(PDO $db, string $ticket, string $serverId, string $nonce, string $keyId): ?array {
    if (!preg_match('/\A[0-9a-f]{64}\z/D', $ticket) || !preg_match('/\A[0-9a-f]{32}\z/D', $serverId) ||
        !preg_match('/\A[0-9a-f]{16}\z/D', $nonce) || !preg_match('/\A[0-9a-f]{32}\z/D', $keyId)) return null;
    $db->beginTransaction();
    try {
        $q = $db->prepare('SELECT a.id, a.username, a.email_verified FROM accounts a JOIN account_tickets t ON a.id = t.account_id WHERE t.token_hash = ? AND t.server_id = ? AND t.nonce = ? AND t.key_id = ? AND t.expires > ?');
        $q->execute([hash('sha256', $ticket), $serverId, $nonce, $keyId, time()]); $a = $q->fetch(PDO::FETCH_ASSOC);
        if (!$a || !ofp_account_active($a)) { $db->rollBack(); return null; }
        $q = $db->prepare('DELETE FROM account_tickets WHERE token_hash = ?'); $q->execute([hash('sha256', $ticket)]);
        $used = $q->rowCount(); $db->commit(); return $a && $used === 1 ? $a : null;
    } catch (Throwable $e) { $db->rollBack(); throw $e; }
}
function ofp_account_activation_request(PDO $db, string $email): void {
    require_once __DIR__ . '/smtp.php';
    if (!ofp_smtp_ready()) throw new InvalidArgumentException('Activation email is unavailable. Contact the site administrator.');
    $email = strtolower(trim($email));
    $q = $db->prepare('SELECT id FROM accounts WHERE email = ? AND email_verified = 0'); $q->execute([$email]);
    $id = $q->fetchColumn();
    if (!$id || !ofp_account_rate($db, 'activation:' . $id, 1, 60)) return;
    $token = bin2hex(random_bytes(32));
    $db->beginTransaction();
    try {
        $db->prepare('DELETE FROM account_verifications WHERE account_id = ?')->execute([$id]);
        $db->prepare('INSERT INTO account_verifications(token_hash, account_id, expires) VALUES(?, ?, ?)')
           ->execute([hash('sha256', $token), $id, time() + 86400]);
        $db->commit();
    } catch (Throwable $e) { $db->rollBack(); throw $e; }
    $url = rtrim(ofp_settings()['site']['base_url'] ?? 'https://openfp.retrocs.org', '/') . '/account/?verify=' . $token;
    ofp_smtp_send($email, 'Activate your OpenFP account', "Confirm your email address to activate your OpenFP account. Open this link within 24 hours to activate your account and sign in:\n\n$url\n\nIf you did not create this account, ignore this email.");
}
function ofp_account_activate(PDO $db, string $token): ?array {
    if (!preg_match('/\A[0-9a-f]{64}\z/D', $token)) return null;
    $db->beginTransaction();
    try {
        $q = $db->prepare('SELECT a.id, a.username, a.password_hash FROM accounts a JOIN account_verifications v ON v.account_id = a.id WHERE v.token_hash = ? AND v.expires > ?' .
            ($db->getAttribute(PDO::ATTR_DRIVER_NAME) === 'sqlite' ? '' : ' FOR UPDATE'));
        $q->execute([hash('sha256', $token), time()]); $account = $q->fetch(PDO::FETCH_ASSOC);
        if (!$account) { $db->rollBack(); return null; }
        $id = $account['id'];
        $q = $db->prepare('UPDATE accounts SET email_verified = 1 WHERE id = ? AND email_verified = 0'); $q->execute([$id]);
        $changed = $q->rowCount() === 1;
        $db->prepare('DELETE FROM account_verifications WHERE account_id = ?')->execute([$id]);
        $db->commit(); return $changed ? $account : null;
    } catch (Throwable $e) { $db->rollBack(); throw $e; }
}
function ofp_account_reset_request(PDO $db, string $email): void {
    require_once __DIR__ . '/smtp.php';
    if (!ofp_smtp_ready()) return;
    $q = $db->prepare('SELECT id FROM accounts WHERE email = ?'); $q->execute([strtolower(trim($email))]); $id = $q->fetchColumn();
    if (!$id) return;
    $token = bin2hex(random_bytes(32));
    $db->prepare('DELETE FROM account_resets WHERE account_id = ?')->execute([$id]);
    $db->prepare('INSERT INTO account_resets(token_hash, account_id, expires) VALUES(?, ?, ?)')->execute([hash('sha256', $token), $id, time() + 1800]);
    $url = rtrim(ofp_settings()['site']['base_url'] ?? 'https://openfp.retrocs.org', '/') . '/account/?reset=' . $token;
    ofp_smtp_send($email, 'Reset your OpenFP password', "Use this link within 30 minutes to reset your OpenFP password:\n\n$url\n\nIf you did not request this, ignore this email.");
}
function ofp_account_reset(PDO $db, string $token, string $password): bool {
    $hash = ofp_account_password($password);
    if (!preg_match('/\A[0-9a-f]{64}\z/D', $token)) return false;
    $db->beginTransaction();
    try {
        $q = $db->prepare('SELECT account_id FROM account_resets WHERE token_hash = ? AND expires > ?' . ($db->getAttribute(PDO::ATTR_DRIVER_NAME) === 'sqlite' ? '' : ' FOR UPDATE'));
        $q->execute([hash('sha256', $token), time()]); $id = $q->fetchColumn();
        if (!$id) { $db->rollBack(); return false; }
        foreach (['account_sessions', 'account_tickets', 'account_resets', 'account_devices', 'account_verifications', 'account_email_changes'] as $table)
            $db->prepare("DELETE FROM $table WHERE account_id = ?")->execute([$id]);
        $db->prepare('UPDATE accounts SET password_hash = ?, password_changed = ? WHERE id = ?')->execute([$hash, time(), $id]);
        $db->prepare('DELETE FROM owned_server_pairings WHERE owner_id=?')->execute([$id]);
        $db->prepare('DELETE FROM owned_server_setups WHERE owner_id=? AND committed=0')->execute([$id]);
        $db->commit(); return true;
    } catch (Throwable $e) { $db->rollBack(); throw $e; }
}
// Call inside a transaction so credential changes serialize with deletion and profile edits.
function ofp_account_check_password(PDO $db, string $id, string $password): array {
    $q = $db->prepare('SELECT * FROM accounts WHERE id = ?' . ($db->getAttribute(PDO::ATTR_DRIVER_NAME) === 'sqlite' ? '' : ' FOR UPDATE'));
    $q->execute([$id]); $account = $q->fetch(PDO::FETCH_ASSOC);
    if (!$account || !ofp_account_active($account) || strlen($password) > 72 || str_contains($password, "\0") || !password_verify($password, $account['password_hash']))
        throw new InvalidArgumentException('Enter your current password to make this change.');
    return $account;
}
function ofp_account_change_password(PDO $db, string $id, string $current, string $password): array {
    $hash = ofp_account_password($password);
    $db->beginTransaction();
    try {
        $account = ofp_account_check_password($db, $id, $current);
        foreach (['account_sessions','account_tickets','account_resets','account_devices','account_verifications','account_email_changes'] as $table)
            $db->prepare("DELETE FROM $table WHERE account_id = ?")->execute([$id]);
        $db->prepare('UPDATE accounts SET password_hash = ?, password_changed = ? WHERE id = ?')->execute([$hash, time(), $id]);
        $account['password_hash'] = $hash;
        $db->prepare('DELETE FROM owned_server_pairings WHERE owner_id=?')->execute([$id]);
        $db->prepare('DELETE FROM owned_server_setups WHERE owner_id=? AND committed=0')->execute([$id]);
        $db->commit(); return $account;
    } catch (Throwable $e) { $db->rollBack(); throw $e; }
}
function ofp_account_email_request(PDO $db, string $id, string $password, string $email): void {
    require_once __DIR__ . '/smtp.php';
    $email = strtolower(trim($email));
    if (strlen($email) > 254 || !filter_var($email, FILTER_VALIDATE_EMAIL)) throw new InvalidArgumentException('Enter a valid email address.');
    if (!ofp_smtp_ready()) throw new InvalidArgumentException('Email changes are unavailable until the site mail service is configured.');
    $token = bin2hex(random_bytes(32)); $tokenHash = hash('sha256', $token);
    $db->beginTransaction();
    try {
        $account = ofp_account_check_password($db, $id, $password);
        if (!strcasecmp($account['email'], $email)) throw new InvalidArgumentException('Enter a different email address.');
        $q = $db->prepare('SELECT id FROM accounts WHERE email = ?'); $q->execute([$email]);
        if ($q->fetchColumn()) throw new InvalidArgumentException('That email address is already registered.');
        $db->commit();
    } catch (Throwable $e) { $db->rollBack(); throw $e; }
    if (!ofp_account_rate($db, 'email-change:' . $id, 1, 60)) throw new InvalidArgumentException('Wait one minute before requesting another confirmation email.');
    $db->beginTransaction();
    try {
        // Recheck after the limiter transaction in case the password/account changed meanwhile.
        ofp_account_check_password($db, $id, $password);
        $db->prepare('DELETE FROM account_email_changes WHERE account_id = ?')->execute([$id]);
        $db->prepare('INSERT INTO account_email_changes(account_id, token_hash, new_email, expires) VALUES(?, ?, ?, ?)')
            ->execute([$id, $tokenHash, $email, time() + 86400]);
        $db->commit();
    } catch (Throwable $e) { $db->rollBack(); throw $e; }
    $url = rtrim(ofp_settings()['site']['base_url'] ?? 'https://openfp.retrocs.org', '/') . '/account/?confirm_email=' . $token;
    try {
        ofp_smtp_send($email, 'Confirm your new OpenFP email address', "Confirm this new email address for your OpenFP account. Open this link within 24 hours to confirm the address and sign in:\n\n$url\n\nYour current email address stays active until you confirm. If you did not request this change, ignore this email.");
    } catch (Throwable $e) {
        $db->prepare('DELETE FROM account_email_changes WHERE account_id = ? AND token_hash = ?')->execute([$id, $tokenHash]);
        error_log('OpenFP email change confirmation delivery failed.');
        throw new InvalidArgumentException('The confirmation email could not be sent. Your email address is unchanged. Try again in a minute.');
    }
}
function ofp_account_confirm_email(PDO $db, string $token): ?array {
    if (!preg_match('/\A[0-9a-f]{64}\z/D', $token)) return null;
    $db->beginTransaction();
    try {
        $q = $db->prepare('SELECT a.id, a.username, a.password_hash, c.new_email FROM accounts a JOIN account_email_changes c ON c.account_id = a.id WHERE c.token_hash = ? AND c.expires > ?' .
            ($db->getAttribute(PDO::ATTR_DRIVER_NAME) === 'sqlite' ? '' : ' FOR UPDATE'));
        $q->execute([hash('sha256', $token), time()]); $change = $q->fetch(PDO::FETCH_ASSOC);
        if (!$change) { $db->rollBack(); return null; }
        $db->prepare('UPDATE accounts SET email = ?, email_verified = 1 WHERE id = ?')->execute([$change['new_email'], $change['id']]);
        foreach (['account_email_changes','account_resets','account_verifications'] as $table)
            $db->prepare("DELETE FROM $table WHERE account_id = ?")->execute([$change['id']]);
        $db->commit(); return $change;
    } catch (Throwable $e) {
        $db->rollBack();
        if ($e instanceof PDOException && in_array((string)$e->getCode(), ['23000','23505'], true))
            throw new InvalidArgumentException('That email address is already registered. Request a new email change from your account page.');
        throw $e;
    }
}
function ofp_device_start(PDO $db): array {
    $secret = bin2hex(random_bytes(32));
    $alphabet = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789'; $pin = '';
    for ($i = 0; $i < 8; $i++) $pin .= $alphabet[random_int(0, strlen($alphabet) - 1)];
    $db->prepare('INSERT INTO account_devices(token_hash, pin, expires, account_id) VALUES(?, ?, ?, NULL)')->execute([hash('sha256', $secret), $pin, time() + 600]);
    return ['device' => $secret, 'pin' => $pin];
}
function ofp_device_approve(PDO $db, string $pin, string $account): bool {
    if (!ofp_account_id_active($db, $account)) return false;
    $pin = strtoupper(str_replace(['-', ' '], '', trim($pin)));
    $q = $db->prepare('UPDATE account_devices SET account_id = ? WHERE pin = ? AND expires > ? AND account_id IS NULL');
    $q->execute([$account, $pin, time()]); return $q->rowCount() === 1;
}
function ofp_device_poll(PDO $db, string $secret): ?array {
    if (!preg_match('/\A[0-9a-f]{64}\z/D', $secret)) return null;
    $db->beginTransaction();
    try {
        $q = $db->prepare('SELECT a.* FROM account_devices d JOIN accounts a ON a.id = d.account_id WHERE d.token_hash = ? AND d.expires > ?');
        $q->execute([hash('sha256', $secret), time()]); $a = $q->fetch(PDO::FETCH_ASSOC);
        if ($a && ofp_account_active($a)) {
            $q = $db->prepare('DELETE FROM account_devices WHERE token_hash = ?'); $q->execute([hash('sha256', $secret)]);
            if ($q->rowCount() !== 1) $a = false;
        }
        $db->commit(); return $a && ofp_account_active($a) ? $a : null;
    } catch (Throwable $e) { $db->rollBack(); throw $e; }
}
function ofp_account_prune(PDO $db): void {
    if(!$db->inTransaction())try{ofp_erasure_run($db,4,0.05);}catch(Throwable $e){error_log('OpenFP account anonymization needs operator attention.');}

    foreach (['account_sessions', 'account_tickets', 'account_resets', 'account_devices', 'account_verifications', 'account_email_changes', 'owned_server_pairings', 'owned_server_setups'] as $t)
        $db->prepare("DELETE FROM $t WHERE expires <= ?")->execute([time()]);
    $db->prepare('DELETE FROM account_limits WHERE started < ?')->execute([time() - 86400]);
    $db->prepare('DELETE FROM account_invites WHERE expires<=?')->execute([time()]);
}

function ofp_account_client(string $client): string {
    if ($client !== '' && !in_array($client, ['macos','windows','linux','amigaos','tvos'], true))
        throw new InvalidArgumentException('Unknown client platform.');
    return $client;
}
class OfpProfileConflict extends InvalidArgumentException {}
function ofp_preferences_revision(array $values, string $client): string {
    // Scope the revision to shared appearance and this platform's steering.
    return hash('sha256', $client . ':' . json_encode($values));
}
function ofp_account_preferences(PDO $db, string $id, string $client = ''): array {
    ofp_account_client($client);
    $q = $db->prepare('SELECT favorite_tank, avatar, steering FROM account_preferences WHERE account_id = ?');
    $q->execute([$id]); $p = $q->fetch(PDO::FETCH_ASSOC);
    if (!$p) return ['preferences'=>0, 'revision'=>ofp_preferences_revision(['preferences'=>0], $client)];
    $result = ['preferences'=>1, 'favorite_tank'=>(int)$p['favorite_tank'], 'avatar'=>(int)$p['avatar'], 'steering'=>(int)$p['steering']];
    if ($client !== '') {
        $q = $db->prepare('SELECT steering FROM account_client_preferences WHERE account_id = ? AND client = ?');
        $q->execute([$id, $client]); $steering = $q->fetchColumn();
        $result['steering'] = $steering === false ? 0 : (int)$steering;
        $result['steering_saved'] = $steering === false ? 0 : 1;
    }
    $result['revision'] = ofp_preferences_revision($result, $client);
    return $result;
}
function ofp_account_save_preferences(PDO $db, string $id, array $values, string $client = '', ?string $expected = null): array {
    ofp_account_client($client); $p = [];
    foreach (['favorite_tank'=>3, 'avatar'=>9, 'steering'=>1] as $key=>$max) {
        if ($key === 'steering' && !array_key_exists($key, $values)) continue;
        $v = $values[$key] ?? null;
        if ((!is_int($v) && !is_string($v)) || !preg_match('/\A[0-9]\z/D', (string)$v) || (int)$v > $max)
            throw new InvalidArgumentException('Choose a valid avatar, favorite tank and steering mode.');
        $p[$key] = (int)$v;
    }
    $db->beginTransaction();
    try {
        $q = $db->prepare('SELECT id FROM accounts WHERE id = ?' . ($db->getAttribute(PDO::ATTR_DRIVER_NAME) === 'sqlite' ? '' : ' FOR UPDATE'));
        $q->execute([$id]);
        if (!$q->fetchColumn() || !ofp_account_id_active($db, $id)) throw new InvalidArgumentException('Sign in again to save your profile.');
        $current = ofp_account_preferences($db, $id, $client);
        $same = ($current['preferences'] ?? 0) && $p['favorite_tank'] === $current['favorite_tank'] && $p['avatar'] === $current['avatar'] &&
            (!isset($p['steering']) || (($current['steering_saved'] ?? 1) && $p['steering'] === $current['steering']));
        if ($expected !== null && !hash_equals($current['revision'], $expected) && !$same)
            throw new OfpProfileConflict('Profile changed on another device. Reload or sign in again before editing.');
        $previous = ofp_account_preferences($db, $id);
        // Browser edits and platform-aware clients must not overwrite legacy steering.
        $legacySteering = $client === '' && isset($p['steering']) ? $p['steering'] : ($previous['steering'] ?? 0);
        $db->prepare('DELETE FROM account_preferences WHERE account_id = ?')->execute([$id]);
        $db->prepare('INSERT INTO account_preferences(account_id, favorite_tank, avatar, steering) VALUES(?, ?, ?, ?)')
            ->execute([$id, $p['favorite_tank'], $p['avatar'], $legacySteering]);
        if ($client !== '' && isset($p['steering'])) {
            $db->prepare('DELETE FROM account_client_preferences WHERE account_id = ? AND client = ?')->execute([$id, $client]);
            $db->prepare('INSERT INTO account_client_preferences(account_id, client, steering) VALUES(?, ?, ?)')->execute([$id, $client, $p['steering']]);
        }
        $saved = ofp_account_preferences($db, $id, $client);
        $db->commit();
        return $saved;
    } catch (Throwable $e) { $db->rollBack(); throw $e; }
}

// Only presentation metadata changes; replay inputs, terrain and checksums stay intact.
function ofp_map_forget_author(string $text, string $name, string $email): string {
    if (preg_match('/^author=([^\r\n]*)/m', $text, $m) && !strcasecmp(trim($m[1]), $name) ||
        $email !== '' && preg_match('/^contact=([^\r\n]*)/m', $text, $m) && stripos($m[1], $email) !== false)
        return preg_replace('/^(author|contact)=[^\r\n]*/m', '$1=', $text);
    return $text;
}
function ofp_replay_map(string $replay, callable $transform): string {
    if (!preg_match('/^map=(\d+)\r?\n/m', $replay, $m, PREG_OFFSET_CAPTURE)) return $replay;
    $start=$m[0][1]; $offset=$start+strlen($m[0][0]); $length=(int)$m[1][0];
    if ($length<1 || $length>=1000000 || $offset+$length>strlen($replay)) return $replay;
    $map=$transform(substr($replay,$offset,$length));
    return substr($replay,0,$start).'map='.strlen($map)."\n".$map.substr($replay,$offset+$length);
}
function ofp_replay_forget_name(string $replay, string $name): string {
    return preg_replace_callback('/^(player=[^\r\n]*\bname=)([^\s]+)(\r?)$/m',
        fn($m) => $m[1] . (!strcasecmp(str_replace('_', ' ', $m[2]), str_replace('_', ' ', $name)) ? 'DELETED_PLAYER' : $m[2]) . $m[3], $replay);
}
require_once __DIR__.'/account-erasure.php';
function ofp_account_delete(PDO $db,string $id,string $password,int $budget=48): bool {
    $db->beginTransaction();try{
        $q=$db->prepare('SELECT * FROM accounts WHERE id=? FOR UPDATE');$q->execute([$id]);$a=$q->fetch(PDO::FETCH_ASSOC);
        if(!$a||strlen($password)>72||str_contains($password,"\0")||!password_verify($password,$a['password_hash']))throw new InvalidArgumentException('Enter your current password to delete your account.');
        ofp_erasure_enqueue($db,$a);$db->commit();
    }catch(Throwable $e){if($db->inTransaction())$db->rollBack();throw $e;}
    try{ofp_erasure_run($db,$budget,0.25,$id);}catch(Throwable $e){error_log('OpenFP account anonymization is pending; resume the erasure worker.');}
    return ofp_erasure_status($db,$id)===null;
}

// Public replay streams may arrive after an account was removed while a match ran.
function ofp_public_replay_names(PDO $db, string $replay): string {
    $replay=ofp_replay_map($replay, fn($map)=>preg_replace('/^(author|contact)=[^\r\n]*/m', '$1=', $map));
    return preg_replace_callback('/^(player=[^\r\n]*\bname=)([^\s]+)(\r?)$/m', function($m) use($db) {
        if (preg_match('/\bbot=[1-9][0-9]*\b/', $m[1])) return $m[0];
        $q=$db->prepare('SELECT username FROM accounts WHERE username_key = ?' . ($db->inTransaction() ? ' FOR UPDATE' : ''));
        $q->execute([strtolower($m[2])]); $name=$q->fetchColumn();
        return $m[1] . ($name ?: 'DELETED_PLAYER') . $m[3];
    }, $replay);
}
function ofp_public_people(PDO $db, string $names): string {
    $out=[];
    foreach(explode(',', $names) as $name) {
        $q=$db->prepare('SELECT username FROM accounts WHERE username_key = ?' . ($db->inTransaction() ? ' FOR UPDATE' : ''));$q->execute([strtolower(trim($name))]);
        if($name=$q->fetchColumn()) $out[]=$name;
    }
    return implode(',', $out);
}

require_once __DIR__."/account-social.php";
require_once __DIR__."/account-export.php";
