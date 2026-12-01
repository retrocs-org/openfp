<?php
// SPDX-License-Identifier: MIT
require __DIR__ . '/../inc/site.php';
require_once __DIR__ . '/../inc/accounts.php';
require_once __DIR__ . '/../inc/smtp.php';
header('Cache-Control: no-store'); header('Referrer-Policy: no-referrer');
$secure = ofp_account_https();
session_name('ofp_account');
session_set_cookie_params(['secure'=>true, 'httponly'=>true, 'samesite'=>'Lax', 'path'=>'/account/']);
ini_set('session.use_strict_mode', '1'); session_start();
if (empty($_SESSION['csrf'])) $_SESSION['csrf'] = bin2hex(random_bytes(32));
function ofp_account_web_sign_in(array $account): void {
    if (!empty($_SESSION['account_token']))
        ofp_db()->prepare('DELETE FROM account_sessions WHERE token_hash = ?')->execute([hash('sha256', $_SESSION['account_token'])]);
    $_SESSION = []; session_regenerate_id(true);
    $_SESSION['csrf'] = bin2hex(random_bytes(32));
    $_SESSION['account'] = $account['id']; $_SESSION['username'] = $account['username'];
    $_SESSION['password_version'] = hash('sha256', $account['password_hash']);
    $_SESSION['account_token'] = ofp_account_session(ofp_db(), $account['id'], 'web');
}
if (!empty($_SESSION['account'])) {
    try {
        $q = ofp_db()->prepare('SELECT username, password_hash, email_verified FROM accounts WHERE id = ?');
        $q->execute([$_SESSION['account']]); $current = $q->fetch(PDO::FETCH_ASSOC);
        $tracked = ofp_account_from_token(ofp_db(), $_SESSION['account_token'] ?? '');
        if (!$tracked || $tracked['id'] !== $_SESSION['account'] || !$current || !ofp_account_active($current) ||
            !hash_equals(hash('sha256', $current['password_hash']), $_SESSION['password_version'] ?? '')) {
            $_SESSION = []; session_regenerate_id(true); $_SESSION['csrf'] = bin2hex(random_bytes(32));
        }
    } catch (Throwable $e) { $_SESSION = []; $_SESSION['csrf'] = bin2hex(random_bytes(32)); }
}
$get = fn($key) => is_string($_POST[$key] ?? null) ? $_POST[$key] : '';
$query = fn($key) => is_string($_GET[$key] ?? null) ? $_GET[$key] : '';
if(!empty($_SESSION['erasure_job']))try{ofp_erasure_run(ofp_db(),8,0.1,$_SESSION['erasure_job']);if(ofp_erasure_status(ofp_db(),$_SESSION['erasure_job'])===null){unset($_SESSION['erasure_job']);$_SESSION['notice']='Account deletion and historical anonymization are complete.';}}catch(Throwable $e){$_SESSION['notice']='Account access has been removed. Historical anonymization is pending; please try again later.';}
$message = is_string($_SESSION['notice'] ?? null) ? $_SESSION['notice'] : '';
unset($_SESSION['notice']);
// Autosave uses the same browser session and CSRF checks as ordinary forms.
$jsonSave = ($_SERVER['REQUEST_METHOD'] ?? 'GET') === 'POST' && $get('action') === 'profile_save' && $get('format') === 'json';
function ofp_account_json(array $data, int $status = 200): never {
    http_response_code($status); header('Content-Type: application/json; charset=utf-8');
    echo json_encode($data); exit;
}
$error = ''; $errorStatus = 400; $mode = $query('mode') ?: 'login';
if (!in_array($mode, ['login', 'register', 'recover', 'activation'], true)) $mode = 'login';
$reset = $get('reset_token') ?: $query('reset');
$verify = $get('verification_token') ?: $query('verify');
if ($reset !== '') $mode = 'reset';
elseif ($verify !== '') $mode = 'verify';
$emailToken = $get('email_change_token') ?: $query('confirm_email');
if ($emailToken !== '') $mode = 'confirm_email';
$pinPage = defined('OFP_PIN_PAGE');
// A valid emailed token confirms the address and signs in to its account in one visit.
function ofp_account_web_confirm(PDO $db, string $token, bool $emailChange): never {
    $account = $emailChange ? ofp_account_confirm_email($db, $token) : ofp_account_activate($db, $token);
    if (!$account) throw new InvalidArgumentException($emailChange
        ? 'This email change link has expired or was already used. Request a new link from your account page.'
        : 'This activation link has expired or was already used. Request a new activation email.');
    ofp_account_web_sign_in($account);
    $_SESSION['notice'] = $emailChange
        ? 'Your new email address is confirmed and you are signed in. Your username is unchanged.'
        : 'Email confirmed. Your account is active and you are signed in.';
    header('Location: /account/', true, 303); exit;
}
if (($_SERVER['REQUEST_METHOD'] ?? 'GET') === 'GET' && ($verify !== '' || $emailToken !== '')) {
    try {
        if (!$secure) throw new InvalidArgumentException('Use HTTPS to confirm your email and sign in.');
        if (!ofp_account_config()['enabled']) throw new InvalidArgumentException('Cloud accounts are disabled.');
        $db = ofp_db();
        if (!ofp_account_rate($db, 'email-link:' . ofp_client_ip(), 20, 600))
            throw new InvalidArgumentException('Too many attempts. Try again later.');
        ofp_account_web_confirm($db, $emailToken ?: $verify, $emailToken !== '');
    } catch (InvalidArgumentException $e) { $error = $e->getMessage(); }
      catch (Throwable $e) { error_log('OpenFP email confirmation failed: ' . $e->getMessage()); $error = 'Account service unavailable. Try again later.'; }
}
if (($_SERVER['REQUEST_METHOD'] ?? 'GET') === 'POST') {
    $action = $get('action');
    if ($action === 'register') $mode = 'register';
    if ($action === 'resend') $mode = 'activation';
    if ($action === 'recover') $mode = 'recover';
    try {
        if (!$secure) throw new InvalidArgumentException('Use HTTPS to sign in.');
        if (!ofp_account_config()['enabled']) throw new InvalidArgumentException('Cloud accounts are disabled.');
        if (!hash_equals($_SESSION['csrf'], $get('csrf'))) { $errorStatus = 403; throw new InvalidArgumentException('Reload the page and try again.'); }
        $db = ofp_db();
        if ($action === 'profile_save' && empty($_SESSION['account'])) { $errorStatus = 401; throw new InvalidArgumentException('Sign in again to save your profile.'); }
        $appearance = $action === 'profile_save';
        if (!ofp_account_rate($db, $appearance ? 'appearance:' . $_SESSION['account'] : 'web:' . ofp_client_ip(), $appearance ? 120 : 20, $appearance ? 60 : 600)) {
            $errorStatus = 429; throw new InvalidArgumentException('Too many attempts. Try again later.');
        }
        ofp_account_prune($db);
        if (in_array($action, ['profile_save', 'delete_account', 'change_email', 'cancel_email', 'change_password', 'revoke_session', 'revoke_all', 'server_pair_start', 'server_pair_cancel', 'server_add_admin', 'server_remove_admin', 'server_disconnect', 'server_transfer_offer', 'server_transfer_cancel', 'server_transfer_accept', 'server_transfer_decline', 'friend_request', 'friend_accept', 'friend_remove','friend_block','friend_unblock', 'invite', 'invite_dismiss', 'export_account'], true)) {
            if (empty($_SESSION['account'])) throw new InvalidArgumentException('Sign in to manage your profile.');
            if ($action==='export_account') {
                $db->beginTransaction();try {ofp_account_check_password($db,$_SESSION['account'],$get('current_password'));$db->commit();} catch (Throwable $e) {$db->rollBack();throw $e;}
                if (!ofp_account_rate($db,'export:'.$_SESSION['account'],1,300)) throw new InvalidArgumentException('Wait five minutes before downloading another export.');
                ofp_account_export($db,$_SESSION['account'],$get('current_password'),true);exit;
            } elseif (in_array($action,['friend_request','friend_accept','friend_remove','friend_block','friend_unblock','invite','invite_dismiss'],true)) {
                if (!ofp_account_rate($db,'social:'.$_SESSION['account'],40,600)) throw new InvalidArgumentException('Too many friend or invitation changes. Try again later.');
                if (str_starts_with($action,'friend_')) ofp_social_manage($db,$_SESSION['account'],substr($action,7),$get('friend_username'));
                elseif ($action==='invite') ofp_social_invite($db,$_SESSION['account'],$get('friend_username'),$get('invite_server'),$get('invite_kind'));
                else ofp_social_dismiss($db,$get('invite_id'),$_SESSION['account']);
                $_SESSION['notice']=ofp_social_notice($action);
            } elseif ($action==='server_pair_start') {
                $_SESSION['server_pairing']=ofp_owned_server_pair_start($db,$_SESSION['account'],$get('server_name'),$get('server_id'));
                $_SESSION['notice']='Setup PIN created. Use it on one dedicated server within ten minutes.';
                header('Location: /account/#my-servers',true,303);exit;
            } elseif ($action==='server_pair_cancel') {
                $cancelled=ofp_owned_server_pair_cancel($db,$_SESSION['account'],$get('pairing_id'));
                unset($_SESSION['server_pairing']);$_SESSION['notice']=$cancelled?'Setup PIN cancelled.':'This PIN is no longer pending. If it was used, revoke the server credential from My servers when needed.';
                header('Location: /account/#my-servers',true,303);exit;
            } elseif (str_starts_with($action,'server_transfer_')) {
                $transferAction=substr($action,16);
                ofp_owned_server_transfer($db,$get('server_id'),$_SESSION['account'],$transferAction,$get('transfer_username'),$get('current_password'));
                $_SESSION['notice']=match($transferAction) {'offer'=>'Ownership transfer offered. The recipient has seven days to accept.','accept'=>'Server ownership transferred to you.','decline'=>'Ownership transfer declined.',default=>'Ownership transfer cancelled.'};
            } elseif (in_array($action,['server_add_admin','server_remove_admin','server_disconnect'],true)) {
                ofp_owned_server_manage($db,$get('server_id'),$_SESSION['account'],
                    $action==='server_add_admin'?'add':($action==='server_remove_admin'?'remove':'disconnect'),
                    $action==='server_add_admin'?$get('admin_username'):$get('admin_id'));
                $_SESSION['notice']=$action==='server_disconnect'?'Credential revoked. Use Pair again to reconnect this server with its ID and administrators intact.':'Server administrators updated. Running servers receive changes within 30 seconds.';
            } elseif ($action === 'profile_save') {
                $saved = ofp_account_save_preferences($db, $_SESSION['account'], ['favorite_tank'=>$get('favorite_tank'), 'avatar'=>$get('avatar')], '', $get('revision'));
                if ($jsonSave) ofp_account_json(['status'=>'saved', 'revision'=>$saved['revision']]);
                $_SESSION['notice'] = 'Profile saved. Your game clients receive these settings when you next sign in.';
            } elseif ($action === 'revoke_session' || $action === 'revoke_all') {
                if ($action === 'revoke_all') ofp_account_revoke_all($db, $_SESSION['account']);
                elseif (!ofp_account_revoke_session($db, $_SESSION['account'], $get('session_id')))
                    throw new InvalidArgumentException('That device is already signed out or does not belong to your account.');
                if (!ofp_account_from_token($db, $_SESSION['account_token'] ?? '')) {
                    $_SESSION = []; session_regenerate_id(true); $_SESSION['csrf'] = bin2hex(random_bytes(32));
                    $_SESSION['notice'] = $action === 'revoke_all' ? 'All devices are signed out.' : 'This browser is signed out.';
                } else $_SESSION['notice'] = 'Device signed out. It must sign in again before using cloud services.';
            } elseif ($action === 'change_email') {
                ofp_account_email_request($db, $_SESSION['account'], $get('current_password'), $get('new_email'));
                $_SESSION['notice'] = 'Check your new email address for a confirmation link. Your current address stays active until you confirm.';
            } elseif ($action === 'cancel_email') {
                $db->prepare('DELETE FROM account_email_changes WHERE account_id = ?')->execute([$_SESSION['account']]);
                $_SESSION['notice'] = 'The pending email change has been cancelled. Your email address is unchanged.';
            } elseif ($action === 'change_password') {
                if ($get('new_password') !== $get('confirm_password')) throw new InvalidArgumentException('The new passwords do not match.');
                $updated = ofp_account_change_password($db, $_SESSION['account'], $get('current_password'), $get('new_password'));
                ofp_account_web_sign_in($updated);
                $_SESSION['notice'] = 'Password changed. You are still signed in here; sign in again on your other devices.';
            } else {
                if ($get('confirm_delete') !== 'yes') throw new InvalidArgumentException('Confirm that you want to permanently delete your account.');
                $erasure_id=$_SESSION['account'];$finished=ofp_account_delete($db,$erasure_id,$get('password'));
                $_SESSION = []; session_regenerate_id(true); $_SESSION['csrf'] = bin2hex(random_bytes(32));
                $_SESSION['erasure_job']=$finished?'':$erasure_id;
                $_SESSION['notice']=$finished?'Your account and personal details have been deleted. Match results remain anonymous.':'Your account access, private settings and sign-in credentials have been removed. Historical names are being anonymized; cleanup will resume automatically.';
            }
            header('Location: /account/', true, 303); exit;
        } elseif ($action === 'logout') {
            if (!empty($_SESSION['account_token'])) $db->prepare('DELETE FROM account_sessions WHERE token_hash = ?')->execute([hash('sha256', $_SESSION['account_token'])]);
            $_SESSION = []; session_regenerate_id(true); header('Location: /account/'); exit;
        } elseif ($action === 'confirm_email') {
            ofp_account_web_confirm($db, $emailToken, true);
        } elseif ($action === 'recover') {
            if (!ofp_smtp_ready()) throw new InvalidArgumentException('Password recovery is disabled.');
            if (!filter_var($get('email'), FILTER_VALIDATE_EMAIL)) throw new InvalidArgumentException('Enter a valid email address.');
            try { ofp_account_reset_request($db, $get('email')); }
            catch (Throwable $e) { error_log('OpenFP recovery mail failed.'); }
            $message = 'If that email is registered, a recovery link will be sent.';
        } elseif ($action === 'reset') {
            if (!ofp_smtp_ready() || !ofp_account_reset($db, $reset, $get('password')))
                throw new InvalidArgumentException('This reset link has expired or was already used.');
            $_SESSION = []; session_regenerate_id(true); $_SESSION['csrf'] = bin2hex(random_bytes(32));
            $message = 'Password changed. Sign in again on your devices.'; $mode = 'login'; $reset = '';
        } elseif ($action === 'activate') {
            ofp_account_web_confirm($db, $verify, false);
        } elseif ($action === 'resend') {
            if (!filter_var($get('email'), FILTER_VALIDATE_EMAIL)) throw new InvalidArgumentException('Enter a valid email address.');
            if (!ofp_smtp_ready()) throw new InvalidArgumentException('Activation email is unavailable. Contact the site administrator.');
            try { ofp_account_activation_request($db, $get('email')); }
            catch (Throwable $e) { error_log('OpenFP activation mail failed.'); throw new InvalidArgumentException('The activation email could not be sent. Try again in a minute.'); }
            $message = 'If that address has an account awaiting activation, an email will be sent. You can request another email after one minute.';
        } elseif (in_array($action, ['register', 'login', 'pair'], true)) {
            $awaitingActivation = false;
            if (empty($_SESSION['account'])) {
                if ($action === 'register') {
                    ofp_account_register($db, $get('username'), $get('email'), $get('password'));
                    $awaitingActivation = (bool)ofp_account_config()['require_email_verification'];
                }
                if ($awaitingActivation) {
                    $message = 'Account created. Check your email and use the activation link before signing in.';
                    $mode = 'activation';
                } else {
                    $a = ofp_account_login($db, $get('username'), $get('password'));
                    if (!$a) throw new InvalidArgumentException('Username or password is incorrect.');
                    ofp_account_web_sign_in($a);
                }
            }
            if (!$awaitingActivation) {
                if ($get('pin') !== '') {
                    if (!ofp_device_approve($db, $get('pin'), $_SESSION['account'])) throw new InvalidArgumentException('That PIN has expired, was already used, or is incorrect.');
                    $message = 'Apple TV connected. You can return to the game.';
                } else $message = 'You are signed in.';
            }
        } else throw new InvalidArgumentException('Choose an account action and try again.');
    } catch (OfpProfileConflict $e) { $error = $e->getMessage();http_response_code(409); if ($jsonSave) ofp_account_json(['error'=>$error, 'current'=>ofp_account_preferences($db, $_SESSION['account'])], 409); }
      catch (InvalidArgumentException $e) { $error = $e->getMessage();http_response_code($errorStatus); if ($jsonSave) ofp_account_json(['error'=>$error], $errorStatus); }
      catch (Throwable $e) { http_response_code(503);error_log('OpenFP account page failed: ' . $e->getMessage()); $error = 'Account service unavailable. Try again later.'; if ($jsonSave) ofp_account_json(['error'=>$error], 503); }
}
// Failed or non-GET link visits offer sign-in/resending, never a second confirmation step.
if ($mode === 'verify') $mode = 'activation';
elseif ($mode === 'confirm_email') $mode = 'login';
$titles = ['login'=>'Sign in', 'register'=>'Create your account', 'recover'=>'Reset your password',
    'reset'=>'Choose a new password', 'activation'=>'Activate your account'];
$heading = !empty($_SESSION['account']) ? 'Your cloud profile' : ($titles[$mode] ?? 'Sign in');
if ($pinPage && in_array($mode, ['login', 'register'], true)) $heading = 'Connect Apple TV';
$minimum = ofp_account_config()['password_min_length'];
page_start($pinPage ? 'Connect Apple TV' : 'Cloud account', 'account');
?>
<section class="wrap section account-page"><p class="eyebrow">OPENFP ACCOUNT</p><h1><?= h($heading) ?></h1>
<?php if (empty($_SESSION['account'])): ?>
<p class="account-intro">Play on public servers and keep your player settings and match statistics together. Local profiles work offline and on private servers.</p>
<?php else: ?>
<p class="account-intro">Your player settings, ready for your next game.</p>
<?php endif; ?>
<?php if (!$secure): ?><p class="notice">Open this page over HTTPS to use your account.</p><?php endif; ?>
<?php if ($message): ?><p class="notice" role="status"><?= h($message) ?></p><?php endif; ?>
<?php if ($error): ?><p class="notice account-error" role="alert"><?= h($error) ?></p><?php endif; ?>
<?php // Server validation always shows a visible error, including when a password is too short. ?>
<form method="post" class="account-form<?= !empty($_SESSION['account']) && !$pinPage ? ' account-session' : '' ?>" novalidate>
<input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>">
<?php if ($pinPage && in_array($mode, ['login', 'register'], true)): ?>
  <label>PIN shown on Apple TV <input name="pin" maxlength="9" autocomplete="off" value="<?= h($get('pin')) ?>" required></label>
<?php endif; ?>
<?php if ($mode === 'activation'): ?>
  <p>Activation links are valid for 24 hours. If the email has not arrived, check your spam folder or request a new link below.</p>
  <label>Email <input type="email" name="email" maxlength="254" autocomplete="email" value="<?= h($get('email')) ?>" required></label>
  <button class="btn" name="action" value="resend">Resend activation email</button>
<?php elseif ($mode === 'recover'): ?>
  <?php if (ofp_smtp_ready()): ?>
    <label>Email <input type="email" name="email" maxlength="254" autocomplete="email" value="<?= h($get('email')) ?>" required></label>
    <button class="btn" name="action" value="recover">Send recovery link</button>
  <?php else: ?><p>Password recovery is disabled until the site administrator configures SMTP.</p><?php endif; ?>
<?php elseif ($mode === 'reset'): ?>
  <input type="hidden" name="reset_token" value="<?= h($reset) ?>">
  <label>New password <input type="password" name="password" minlength="<?= $minimum ?>" maxlength="72" autocomplete="new-password" aria-describedby="password-help" required></label>
  <p id="password-help" class="account-hint">At least <?= $minimum ?> characters; maximum 72 bytes.</p>
  <button class="btn" name="action" value="reset">Change password</button>
<?php elseif (empty($_SESSION['account'])): ?>
  <label>Username <input name="username" minlength="3" maxlength="15" pattern="[A-Za-z][A-Za-z0-9_]{2,14}" autocomplete="username" <?= $mode === 'register' ? 'aria-describedby="username-help"' : '' ?> value="<?= h($get('username')) ?>" required></label>
  <?php if ($mode === 'register'): ?>
    <p id="username-help" class="account-hint">3–15 letters, numbers or underscores. Start with a letter.</p>
    <label>Email <input type="email" name="email" maxlength="254" autocomplete="email" value="<?= h($get('email')) ?>" required></label>
  <?php endif; ?>
  <label>Password <input type="password" name="password" <?= $mode === 'register' ? 'minlength="' . $minimum . '" aria-describedby="password-help"' : '' ?> maxlength="72" autocomplete="<?= $mode === 'register' ? 'new-password' : 'current-password' ?>" required></label>
  <?php if ($mode === 'register'): ?>
    <p id="password-help" class="account-hint">At least <?= $minimum ?> characters; maximum 72 bytes.</p>
    <?php if (ofp_account_config()['require_email_verification']): ?><p class="account-hint">We will email you an activation link. Activate your account before signing in.</p><?php endif; ?>
  <?php endif; ?>
  <button class="btn primary" name="action" value="<?= $mode === 'register' ? 'register' : 'login' ?>"><?= $mode === 'register' ? 'Create cloud account' : 'Sign in' ?></button>
<?php else: ?>
  <p>Signed in as <strong><?= h($_SESSION['username']) ?></strong>.</p>
  <?php if ($pinPage): ?><button class="btn primary" name="action" value="pair">Connect Apple TV</button><?php endif; ?>
  <button class="btn" name="action" value="logout" formnovalidate>Sign out</button>
<?php endif; ?>
</form>
<?php if (!empty($_SESSION['account']) && !$pinPage):
try {
    $preferences = ofp_account_preferences(ofp_db(), $_SESSION['account']) + ['avatar'=>0, 'favorite_tank'=>1, 'steering'=>0];
    $avatars = ['Helmet', 'Red beret', 'Field hat', 'Pilot', 'Headset', 'Green beret', 'Hood', 'Visor', 'Mohawk', 'Officer'];
?>
<section class="account-panel account-settings" aria-labelledby="player-settings-title">
<header class="account-panel-heading"><h2 id="player-settings-title">Player settings</h2>
<p>Your avatar and favorite tank follow you across clients, with a local copy for offline play.</p></header>
<form method="post" class="account-form account-profile-form">
<input type="hidden" name="action" value="profile_save">
<input type="hidden" name="revision" value="<?= h($preferences['revision']) ?>">
<input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>">
<div class="account-customization">
<div class="account-appearance">
<fieldset class="avatar-picker"><legend>Avatar</legend>
<?php foreach ($avatars as $index=>$label): ?>
<label><input type="radio" name="avatar" value="<?= $index ?>" <?= $preferences['avatar']===$index?'checked':'' ?>>
<span class="profile-avatar" style="--avatar:<?= $index ?>" aria-hidden="true"></span><span><?= h($label) ?></span></label>
<?php endforeach; ?></fieldset>

</div>
<fieldset class="tank-picker" aria-describedby="tank-help">
<legend>Favorite tank</legend>
<div class="tank-picker-nav" hidden>
<button type="button" data-tank-step="-1" aria-label="Previous tank">←</button>
<span class="tank-picker-position" aria-live="polite" aria-atomic="true"></span>
<button type="button" data-tank-step="1" aria-label="Next tank">→</button>
</div>
<div class="tank-options">
<?php
$tanks = [
    ['Jackal','Fast, light scout',0,0.7,12,30,10,10,12],
    ['Bison','The all-rounder',1,0.8,10,50,15,10,15],
    ['Mammoth','Slow, heavy armour',2,1,7,80,20,10,19],
    ['Rhino','Heavy rocket launcher',2,1,7,80,20,18,34],
];
$rack = ['1111111111','1232323231','1232323231','1454545451','1454545451','1454545451','1454545451','1454545451','1454545451','1454545451','1454545451','1454545451','1422222241','1111111111'];
$rackColors = ['','#16181c','#9c9d8b','#393c37','#5d6556','#c7af65'];
foreach ($tanks as $index=>[$name,$description,$chassis,$scale,$speed,$armour,$rescue,$damage,$reload]): $rate = number_format(50 / $reload, 1); ?>
<label class="tank-choice">
<span class="tank-choice-title"><input type="radio" name="favorite_tank" value="<?= $index ?>" <?= $preferences['favorite_tank']===$index?'checked':'' ?>> <strong><?= h($name) ?></strong></span>
<span class="tank-visual" aria-hidden="true"><span class="tank-sprite" style="--chassis:<?= $chassis ?>;--scale:<?= $scale ?>">
<?php if ($index===3): ?><svg class="tank-rack" viewBox="0 0 32 32" width="176" height="176" focusable="false"><?php foreach ($rack as $y=>$row) for ($x=0;$x<10;$x++): ?><rect x="<?= 11+$x ?>" y="<?= 5+$y ?>" width="1" height="1" fill="<?= $rackColors[(int)$row[$x]] ?>"/><?php endfor; ?></svg><?php endif; ?>
</span></span>
<span class="tank-description"><?= h($description) ?></span>
<span class="tank-stat"><span>Speed <b><?= $speed ?></b></span><meter min="0" max="12" value="<?= $speed ?>" aria-label="Speed <?= $speed ?> out of 12"><?= $speed ?>/12</meter></span>
<span class="tank-stat"><span>Armour <b><?= $armour ?></b></span><meter min="0" max="80" value="<?= $armour ?>" aria-label="Armour <?= $armour ?> out of 80"><?= $armour ?>/80</meter></span>
<span class="tank-stat"><span>Damage <b><?= $damage ?></b></span><meter min="0" max="18" value="<?= $damage ?>" aria-label="Damage <?= $damage ?> per hit"><?= $damage ?> per hit</meter></span>
<span class="tank-stat"><span>Rate of fire <b><?= $rate ?>/s</b></span><meter min="0" max="5" value="<?= $rate ?>" aria-label="Rate of fire <?= $rate ?> shots per second"><?= $rate ?> shots/s</meter></span>
<span class="tank-capacity">Rescue capacity: <?= $rescue ?> soldiers</span>
</label>
<?php endforeach; ?></div>
<p id="tank-help" class="account-hint">Standard weapon damage per hit and shots per second; temporary bonuses are excluded. Base stats vary by world. Rhino is available in enhanced worlds only.</p>
</fieldset>
</div>
<div class="account-save">
<p class="account-save-status" role="status" aria-live="polite" aria-atomic="true">Changes save automatically.</p>
<button type="button" class="btn account-save-retry" hidden>Retry saving</button>
<div class="account-save-conflict" hidden>
<button type="button" class="btn" data-profile-choice="cloud">Use cloud settings</button>
<button type="button" class="btn" data-profile-choice="local">Keep this device's settings</button>
</div>
<noscript><p>JavaScript is off. Save your selections below.</p><button class="btn primary">Save player settings</button></noscript>
</div>
</form></section>
<script src="<?= h(site_asset('assets/account.js')) ?>" defer></script>
<?php
    require_once __DIR__.'/../inc/career.php'; $stats=ofp_career(ofp_db(),$_SESSION['account']);
?>
<section class="account-matches" aria-labelledby="account-matches-title"><h2 id="account-matches-title">Your public matches</h2>
<dl class="account-stats">
<?php foreach (['played'=>'Matches played', 'won'=>'Wins', 'kills'=>'Tanks destroyed', 'score'=>'Points'] as $key=>$label): ?>
<div><dt><?= h($label) ?></dt><dd><?= number_format((int)$stats[$key]) ?></dd></div>
<?php endforeach; ?>
</dl>
<?php if($stats['measured']): ?><p><?= h(site_contributions(['contributions'=>$stats])) ?></p><p class="account-hint">Contributions from <?= $stats['measured'] ?> measured matches.</p><?php endif; ?>
<p class="account-hint">Career totals survive history cleanup. Totals start with matches available at the statistics upgrade; earlier deleted history cannot be recovered.</p></section>
<?php
    $q = ofp_db()->prepare('SELECT email FROM accounts WHERE id = ?'); $q->execute([$_SESSION['account']]); $email = $q->fetchColumn();
    $q = ofp_db()->prepare('SELECT new_email FROM account_email_changes WHERE account_id = ? AND expires > ?');
    $q->execute([$_SESSION['account'], time()]); $pendingEmail = $q->fetchColumn();
?>
<section class="account-panel account-security" aria-labelledby="account-details-title">
<header class="account-panel-heading"><h2 id="account-details-title">Account details</h2>
<p>Manage your email address and password.</p></header>
<dl class="account-identity"><div><dt>Username <span>Cannot be changed</span></dt><dd><?= h($_SESSION['username']) ?></dd></div>
<div><dt>Email address</dt><dd><?= h($email) ?></dd></div></dl>
<?php if ($pendingEmail): ?>
<div class="account-pending"><p>Waiting for confirmation at <strong><?= h($pendingEmail) ?></strong>. Your current email is still active. The link expires after 24 hours.</p>
<form method="post"><input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>"><button class="btn" name="action" value="cancel_email">Cancel email change</button></form></div>
<?php endif; ?>
<div class="account-credentials">
<details <?= $get('action')==='change_email' && $error ? 'open' : '' ?>><summary>Change email <span aria-hidden="true">+</span></summary>
<?php if (ofp_smtp_ready()): ?>
<form method="post" class="account-form" novalidate>
<input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>">
<p>Confirm the new address by email before it replaces your current one.</p>
<label>New email address <input type="email" name="new_email" maxlength="254" autocomplete="email" value="<?= h($get('action')==='change_email' ? $get('new_email') : '') ?>" required></label>
<label>Current password <input type="password" name="current_password" maxlength="72" autocomplete="current-password" required></label>
<button class="btn" name="action" value="change_email">Send confirmation email</button>
</form>
<?php else: ?><p class="account-hint">Email changes are unavailable until the site mail service is configured.</p><?php endif; ?>
</details>
<details <?= $get('action')==='change_password' && $error ? 'open' : '' ?>><summary>Change password <span aria-hidden="true">+</span></summary>
<form method="post" class="account-form" novalidate>
<input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>">
<label>Current password <input type="password" name="current_password" maxlength="72" autocomplete="current-password" required></label>
<label>New password <input type="password" name="new_password" minlength="<?= $minimum ?>" maxlength="72" autocomplete="new-password" aria-describedby="change-password-help" required></label>
<p id="change-password-help" class="account-hint">At least <?= $minimum ?> characters; maximum 72 bytes.</p>
<label>Confirm new password <input type="password" name="confirm_password" maxlength="72" autocomplete="new-password" required></label>
<p class="account-hint">Your other devices will need to sign in again.</p>
<button class="btn" name="action" value="change_password">Change password</button>
</form></details>
</div></section>
<?php $transfers=ofp_owned_server_transfers(ofp_db(),$_SESSION['account']); if ($transfers): ?>
<section class="account-panel" aria-labelledby="server-transfers-heading"><h2 id="server-transfers-heading">Server ownership offers</h2>
<?php foreach ($transfers as $offer): ?>
<article class="account-owned-server"><h3><?= h($offer['name']) ?></h3><p><?= h($offer['owner']) ?> has offered you ownership of this server. Accepting gives you control of its cloud administrators. The previous owner loses cloud administration rights; whoever operates the hosting machine still controls that machine.</p>
<form method="post" class="account-form"><input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>"><input type="hidden" name="server_id" value="<?= h($offer['id']) ?>">
<label>Your current password <input type="password" name="current_password" autocomplete="current-password" maxlength="72" required></label>
<div class="account-server-actions"><button class="btn" name="action" value="server_transfer_accept">Accept ownership</button><button class="btn" name="action" value="server_transfer_decline">Decline</button></div></form></article>
<?php endforeach; ?></section><?php endif; ?>
<section id="my-servers" class="account-panel account-servers" aria-labelledby="owned-servers-heading">
<header class="account-panel-heading"><h2 id="owned-servers-heading">My servers</h2>
<p>You are automatically an administrator on servers you own. Only you can add or remove their cloud administrators. Changes reach a running server within 30 seconds.</p></header>
<form method="post" class="account-server-add"><input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>">
<label>New server name <input name="server_name" maxlength="40" required autocomplete="off"></label><button class="btn" name="action" value="server_pair_start">Create setup PIN</button></form>
<p class="account-hint">On the server, run <code>ofp_server -c server.cfg --pair</code> and enter the PIN when prompted. Each instance needs its own pairing. Pairing assigns ownership; public listing still follows the normal listing rules.</p>
<?php $pairing=is_array($_SESSION['server_pairing']??null)?$_SESSION['server_pairing']:null;unset($_SESSION['server_pairing']);
if ($pairing && (int)$pairing['expires']>time()): ?>
<div class="notice account-pairing" data-server-pairing="<?= h($pairing['id']) ?>" role="status"><h3>Setup PIN for <?= h($pairing['name']) ?></h3>
<p><code class="account-pairing-code"><?= h($pairing['pin']) ?></code></p><p data-pairing-status>Valid until <?= h(gmdate('Y-m-d H:i:s',(int)$pairing['expires'])) ?> UTC. The PIN can be used once and is only shown on this visit.</p></div>
<?php endif; $pendingPairings=ofp_owned_server_pairings(ofp_db(),$_SESSION['account']);if ($pendingPairings): ?>
<details open><summary>Pending setup PINs</summary><ul class="account-server-admins">
<?php foreach ($pendingPairings as $pending): ?><li><span><?= h($pending['name']) ?> · Expires <?= h(gmdate('H:i:s',(int)$pending['expires'])) ?> UTC</span><form method="post"><input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>"><input type="hidden" name="pairing_id" value="<?= h($pending['id']) ?>"><button class="btn" name="action" value="server_pair_cancel">Cancel PIN</button></form></li><?php endforeach; ?></ul></details>
<?php endif; $ownedServers=ofp_owned_servers(ofp_db(),$_SESSION['account']);foreach ($ownedServers as $owned): ?>
<article class="account-owned-server" data-owned-server="<?= h($owned['id']) ?>"><h3><?= h($owned['name']) ?></h3>
<p class="account-hint">Owner: <?= h($_SESSION['username']) ?> · Server ID: <code><?= h($owned['id']) ?></code></p>
<dl class="account-server-status">
<div><dt>Status</dt><dd data-server-state><?= h($owned['state']) ?></dd></div>
<div><dt>Last contact</dt><dd data-server-contact><?= $owned['last_contact']?h(gmdate('Y-m-d H:i:s',(int)$owned['last_contact'])).' UTC':'Never' ?></dd></div>
<div><dt>Credential expires</dt><dd data-server-expiry><?= $owned['credential_expires']?h(gmdate('Y-m-d H:i:s',(int)$owned['credential_expires'])).' UTC':'Revoked' ?></dd></div>
<div><dt>Version</dt><dd data-server-version><?= h($owned['version']?:'Unknown') ?></dd></div>
<div><dt>Map</dt><dd data-server-map><?= h($owned['online']?($owned['map']?:'Random'):'—') ?></dd></div>
<div><dt>Players</dt><dd data-server-players><?= $owned['online']?(int)$owned['players'].' / '.(int)$owned['max_players']:'—' ?></dd></div>
</dl>
<p class="account-hint" data-server-health><?= h(ofp_server_health_label($owned)) ?></p>
<p class="account-hint" data-server-warning role="status"><?= h($owned['credential_warning']) ?></p>
<p class="account-hint" data-server-refresh>Updates automatically every 15 seconds. Offline servers show their last known version.</p>
<ul class="account-server-admins"><li><strong><?= h($_SESSION['username']) ?></strong> <span>Owner · administrator</span></li>
<?php foreach (ofp_owned_server_admins(ofp_db(),$owned['id'],$_SESSION['account']) as $admin): ?>
<li><span><?= h($admin['username']) ?></span><form method="post"><input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>"><input type="hidden" name="server_id" value="<?= h($owned['id']) ?>"><input type="hidden" name="admin_id" value="<?= h($admin['id']) ?>"><button class="btn" name="action" value="server_remove_admin">Remove admin</button></form></li>
<?php endforeach; ?></ul>
<form method="post" class="account-server-add"><input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>"><input type="hidden" name="server_id" value="<?= h($owned['id']) ?>">
<label>Cloud username <input name="admin_username" minlength="3" maxlength="15" autocomplete="off" required></label><button class="btn" name="action" value="server_add_admin">Add admin</button></form>
<details><summary>Active bans and mutes</summary><p>Restrictions reported by this server. Use its in-game administration panel or <code>/unban NAME</code> and <code>/unmute NAME</code> to remove a restriction. Temporary restrictions expire automatically.</p><ul class="account-server-admins">
<?php foreach (ofp_owned_server_restrictions(ofp_db(),$owned['id'],$_SESSION['account']) as $restriction): ?><li><?= h($restriction['username']) ?> · <?= $restriction['kind']==='mute'?'Muted':'Banned' ?> · <?= $restriction['expires']?'Until '.h(gmdate('Y-m-d H:i:s',(int)$restriction['expires'])).' UTC':'Permanent' ?> · <?= h($restriction['reason']) ?></li><?php endforeach; ?></ul></details>
<details><summary>Administration history</summary><p class="account-hint">The latest 50 events from the past 90 days. Moderation events are reported by your dedicated server; its local log remains available during an account-service outage.</p>
<div class="account-device-table"><table><thead><tr><th>Recorded (UTC)</th><th>Action</th><th>By</th><th>Player</th><th>Reason</th></tr></thead><tbody>
<?php $eventLabels=['register'=>'Server registered','reconnect'=>'Server reconnected','disconnect'=>'Server disconnected','admin_add'=>'Admin added','admin_remove'=>'Admin removed','kick'=>'Player kicked','ban'=>'Player banned','mute'=>'Player muted','unmute'=>'Player unmuted','unban'=>'Player unbanned','transfer_offer'=>'Ownership offered','transfer_accept'=>'Ownership accepted','transfer_cancel'=>'Transfer cancelled','transfer_decline'=>'Transfer declined'];
foreach (ofp_owned_server_history(ofp_db(),$owned['id'],$_SESSION['account']) as $event): ?>
<tr><td><?= h(gmdate('Y-m-d H:i:s',(int)($event['occurred']?:$event['at']))) ?></td><td><?= h($eventLabels[$event['action']]??$event['action']) ?></td><td><?= h($event['actor']) ?></td><td><?= h($event['target']) ?></td><td><?= h($event['reason']) ?><?= $event['expires']?' · Until '.h(gmdate('Y-m-d H:i:s',(int)$event['expires'])).' UTC':'' ?></td></tr>
<?php endforeach; ?></tbody></table></div></details>
<details><summary>Transfer ownership</summary>
<?php if ($owned['transfer_to'] && (int)$owned['transfer_expires']>time()): ?>
<p>Waiting for <?= h($owned['transfer_name']??'Deleted player') ?> to accept. Expires <?= h(gmdate('Y-m-d H:i',(int)$owned['transfer_expires'])) ?> UTC. You remain the owner until acceptance.</p>
<form method="post"><input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>"><input type="hidden" name="server_id" value="<?= h($owned['id']) ?>"><button class="btn" name="action" value="server_transfer_cancel">Cancel transfer</button></form>
<?php else: ?><p>Offer this server to another cloud account. They must accept within seven days. You lose cloud administration rights when they accept; existing delegated admins remain.</p>
<form method="post" class="account-form"><input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>"><input type="hidden" name="server_id" value="<?= h($owned['id']) ?>">
<label>New owner's cloud username <input name="transfer_username" minlength="3" maxlength="15" autocomplete="off" required></label><label>Your current password <input type="password" name="current_password" autocomplete="current-password" maxlength="72" required></label><button class="btn" name="action" value="server_transfer_offer">Offer ownership</button></form><?php endif; ?></details>
<details><summary>Pair again / rotate credential</summary><p>Create a new setup PIN for this existing server. Its ID, administrators and history stay the same. The current credential remains valid until the replacement is saved and committed. Stop the server, run <code>--pair</code>, then start it again.</p><form method="post"><input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>"><input type="hidden" name="server_id" value="<?= h($owned['id']) ?>"><button class="btn" name="action" value="server_pair_start">Create replacement PIN</button></form></details>
<details><summary>Revoke server credential</summary><p>The running server stops when it next checks its credential. Its listing ages out after the heartbeat window. Its ID and administrator list are kept for re-pairing.</p><form method="post"><input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>"><input type="hidden" name="server_id" value="<?= h($owned['id']) ?>"><button class="btn" name="action" value="server_disconnect">Revoke credential</button></form></details>
</article>
<?php endforeach; ?></section>
<script src="<?= h(site_asset('assets/servers.js')) ?>" defer></script>
<div data-social-panel><?php require_once __DIR__.'/../inc/social-view.php';ofp_social_render(ofp_db(),$_SESSION['account'],$_SESSION['csrf']); ?></div>
<script src="<?= h(site_asset('assets/social.js')) ?>" defer></script>
<section class="account-panel"><h2>Your maps</h2><p><a href="/account/library/">Private drafts and map favorites</a></p><p><a href="/account/maps/">Publish maps and manage revisions</a></p></section>
<section class="account-panel"><h2>Download your account data</h2><p>Download your profile settings, cloud friends and match statistics as JSON. Passwords, sign-in tokens and server credentials are excluded.</p><form method="post" class="account-form"><input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>"><label>Current password <input type="password" name="current_password" autocomplete="current-password" maxlength="72" required></label><button class="btn" name="action" value="export_account">Download account data</button></form></section>
<section class="account-panel account-devices" aria-labelledby="devices-heading">
<h2 id="devices-heading">Signed-in devices</h2>
<p>Sign out a lost or unused device. Last activity is approximate. Signing out stops future cloud access; a match already in progress and cached offline profiles remain available.</p>
<div class="account-device-table"><table><thead><tr><th>Device</th><th>Signed in</th><th>Last activity</th><th>Action</th></tr></thead><tbody>
<?php foreach (ofp_account_sessions(ofp_db(), $_SESSION['account'], $_SESSION['account_token'] ?? '') as $device): ?>
<tr><td><?= h($device['device']) ?><?= $device['current'] ? ' · This browser' : '' ?></td>
<td><?= (int)$device['created'] ? h(gmdate('Y-m-d H:i', (int)$device['created'])) . ' UTC' : 'Unknown' ?></td>
<td><?= (int)$device['last_used'] ? h(gmdate('Y-m-d H:i', (int)$device['last_used'])) . ' UTC' : 'Unknown' ?></td>
<td><form method="post"><input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>"><input type="hidden" name="session_id" value="<?= h($device['public_id']) ?>"><button class="btn" name="action" value="revoke_session">Sign out</button></form></td></tr>
<?php endforeach; ?>
</tbody></table></div>
<form method="post" class="account-form"><input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>"><button class="btn" name="action" value="revoke_all">Sign out everywhere</button></form>
</section>
<details class="account-delete"><summary><span>Delete account</span><span aria-hidden="true">+</span></summary>
<div class="account-delete-content">
<p>Permanently removes your username, email, password, cloud preferences and sign-in credentials. Match scores and team results remain under <strong>Deleted player</strong>. Your name is removed from the site's leaderboards and hosted replays.</p>
<p>Deleting this account also disconnects public servers you own and removes your delegated admin grants. Other people's downloaded copies and independent game server records cannot be changed by this website. Remove cached profiles from your devices separately.</p>
<form method="post" class="account-form">
<input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>">
<label>Current password <input type="password" name="password" maxlength="72" autocomplete="current-password" required></label>
<label class="account-confirm"><input type="checkbox" name="confirm_delete" value="yes" required> I understand this permanently deletes my account.</label>
<button class="btn" name="action" value="delete_account">Permanently delete account</button>
</form></div></details>
<?php
} catch (Throwable $e) {
    error_log('OpenFP account settings: ' . $e->getMessage());
    echo '<p class="notice account-error" role="alert">Your player settings could not be loaded. Please try again.</p>';
} endif; ?>
<?php if (empty($_SESSION['account'])): ?>
<nav class="account-links" aria-label="Account options">
  <a href="<?= $pinPage ? '/account/pin' : '/account/' ?>?mode=register">Create an account</a>
  <a href="<?= $pinPage ? '/account/pin' : '/account/' ?>">Sign in</a>
  <?php if (ofp_account_config()['require_email_verification']): ?><a href="/account/?mode=activation">Resend activation email</a><?php endif; ?>
  <?php if (ofp_smtp_ready()): ?><a href="/account/?mode=recover">Forgot password?</a><?php else: ?><span>Password recovery is disabled.</span><?php endif; ?>
</nav>
<?php endif; ?>
</section>
<?php page_end();
