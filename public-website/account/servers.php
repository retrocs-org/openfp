<?php
// SPDX-License-Identifier: MIT
// Owner-only live server status; no machine credentials are returned.
require __DIR__ . '/../inc/accounts.php';
header('Cache-Control: private, no-store');
header('Content-Type: application/json; charset=utf-8');
header('X-Content-Type-Options: nosniff');
header('Vary: Cookie');
$servers = []; $pairings = [];
http_response_code(401);
if (($_SERVER['REQUEST_METHOD'] ?? 'GET') !== 'GET') {
    header('Allow: GET'); http_response_code(405);
} elseif (ofp_account_https() && ofp_account_config()['enabled'] &&
          is_string($_COOKIE['ofp_account'] ?? null) && $_COOKIE['ofp_account'] !== '') {
    session_name('ofp_account');
    session_set_cookie_params(['secure'=>true, 'httponly'=>true, 'samesite'=>'Lax', 'path'=>'/account/']);
    ini_set('session.use_strict_mode', '1');
    session_start(['read_and_close'=>true]);
    if (is_string($_SESSION['account'] ?? null) && is_string($_SESSION['password_version'] ?? null)) {
        try {
            $db = ofp_db();
            $q = $db->prepare('SELECT username, password_hash, email_verified FROM accounts WHERE id = ?');
            $q->execute([$_SESSION['account']]); $account = $q->fetch(PDO::FETCH_ASSOC);
            $tracked = ofp_account_from_token($db, $_SESSION['account_token'] ?? '');
            if ($tracked && $tracked['id'] === $_SESSION['account'] && $account && ofp_account_active($account) &&
                hash_equals(hash('sha256', $account['password_hash']), $_SESSION['password_version'])) {
                $servers = array_map(static fn($s)=>array_intersect_key($s,array_flip(['id','state','last_contact','version','map','players','max_players','online','credential_expires','credential_warning','health','health_updated'])),ofp_owned_servers($db,$_SESSION['account']));
                $pairings=ofp_owned_server_pairings($db,$_SESSION['account']);
                http_response_code(200);
            }
        } catch (Throwable $e) {
            error_log('OpenFP account header unavailable: ' . $e->getMessage());
            http_response_code(503);
        }
    }
}
echo json_encode(['servers'=>$servers,'pairings'=>$pairings]);
