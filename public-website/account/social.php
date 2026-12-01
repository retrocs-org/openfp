<?php
// SPDX-License-Identifier: MIT
// Private social panel refresh; browser authentication is checked on every request.
require __DIR__ . '/../inc/accounts.php';
require_once __DIR__.'/../inc/site.php';
require_once __DIR__.'/../inc/social-view.php';
header('Cache-Control: private, no-store');
header('Content-Type: application/json; charset=utf-8');
header('X-Content-Type-Options: nosniff');
header('Vary: Cookie');
$social = null;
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
                $requests=ofp_social_requests($db,$_SESSION['account']);$invites=ofp_social_invites($db,$_SESSION['account']);
                $pending=count(array_filter($requests,fn($r)=>$r['requester']!==$_SESSION['account']))+count($invites);
                ob_start();ofp_social_render($db,$_SESSION['account'],$_SESSION['csrf']);$html=ob_get_clean();
                $social=['pending'=>$pending,'html'=>$html];
                http_response_code(200);
            }
        } catch (Throwable $e) {
            error_log('OpenFP account header unavailable: ' . $e->getMessage());
            http_response_code(503);
        }
    }
}
echo json_encode(['social'=>$social]);
