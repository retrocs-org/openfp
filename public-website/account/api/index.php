<?php
// SPDX-License-Identifier: MIT
require __DIR__ . '/../../inc/accounts.php';
header('Cache-Control: no-store'); header('Content-Type: text/plain; charset=utf-8'); header('X-Content-Type-Options: nosniff');
function account_reply(int $status, array $values): never {
    http_response_code($status);
    foreach ($values as $k=>$v) echo $k,'=',str_replace(["\r","\n"],' ',(string)$v),"\n";
    exit;
}
if (!ofp_account_https()) account_reply(426,['error'=>'Cloud accounts require HTTPS.']);
if (($_SERVER['REQUEST_METHOD']??'')!=='POST') account_reply(405,['error'=>'POST required.']);
if ((int)($_SERVER['CONTENT_LENGTH']??0)>(in_array($_POST['action']??'', ['map_publish','library_save'],true)?650000:4096)) account_reply(413,['error'=>'Request too large.']);
if (!ofp_account_config()['enabled']) account_reply(503,['error'=>'Cloud accounts are disabled.']);
try {
    $db=ofp_db(); $action=is_string($_POST['action']??null)?$_POST['action']:''; $ip=ofp_client_ip();
    $get=fn($k)=>is_string($_POST[$k]??null)?$_POST[$k]:'';
    $client=ofp_account_client($get('client'));
    if (!in_array($action,['library','library_favorite','library_save','library_get','library_delete','map_publish','register','login','device_start','device_poll','ticket','logout','verify','profile','profile_save','server_login','server_pair','server_pair_prepare','server_pair_resume','server_pair_commit','server_doctor','server_bind','server_status','server_event','social','friend_request','friend_accept','friend_remove','friend_block','friend_unblock','invite','invite_dismiss'],true)) account_reply(400,['error'=>'Unknown action.']);
    if ($action==='server_login') {
        account_reply(410,['error'=>'Server setup now uses a one-time PIN from Account > My servers. Update the server and run --pair.']);
    }
    if ($action==='server_pair') {
        account_reply(200,ofp_owned_server_pair_redeem($db,$get('pin'),$ip,$get('server')));
    }
    if ($action==='server_pair_prepare') {
        if ($get('attempt')==='' || $get('credential_hash')==='') account_reply(400,['error'=>'Setup recovery details are required.']);
        account_reply(200,ofp_owned_server_pair_redeem($db,$get('pin'),$ip,$get('server'),$get('attempt'),$get('credential_hash')));
    }
    if (in_array($action,['server_pair_resume','server_pair_commit'],true)) {
        if (!ofp_account_rate($db,'server-setup:'.$ip,120,600)) account_reply(429,['error'=>'Too many setup requests.']);
        $setup=ofp_owned_server_setup($db,$get('attempt'),$action==='server_pair_commit');
        account_reply($setup?200:404,$setup??['error'=>'Setup is unknown, cancelled or expired.']);
    }
    if ($action==='server_doctor') {
        if (!ofp_account_rate($db,'server-doctor:'.$ip,120,600)) account_reply(429,['error'=>'Too many diagnostic requests.']);
        $owned=ofp_owned_server_auth($db,$get('owner_server'),$get('owner_token'),'',false,true);
        if (!$owned) account_reply(403,['error'=>'Server credential is revoked, expired or invalid.']);
        $q=$db->prepare('SELECT 1 FROM servers WHERE cloud_server=? AND hidden=0 AND last_seen>=?');$q->execute([$owned['id'],time()-ofp_config()['expire_after']]);
        account_reply(200,['status'=>'valid','expires'=>(int)$owned['credential_expires'],'listed'=>$q->fetchColumn()?1:0]);
    }
    if (in_array($action,['server_bind','server_status','server_event','verify'],true)) {
        if (!ofp_account_rate($db,"server-api:$action:$ip",1200,600)) account_reply(429,['error'=>'Too many server requests.']);
        $owned=ofp_owned_server_auth($db,$get('owner_server'),$get('owner_token'),$get('server_id'),$action==='server_bind');
        if (!$owned) account_reply(403,['error'=>'Server credential is revoked, expired or invalid. Get a setup PIN in My servers and run --pair.']);
        if ($action==='server_event') {
            ofp_owned_server_report_event($db,$owned,$get('event_id'),$get('event'),$get('actor'),$get('target'),$get('reason'),$get('expires'),$get('occurred'),$get('outcome'));
            account_reply(200,['status'=>'recorded']);
        }
        if ($action!=='verify') account_reply(200,ofp_owned_server_snapshot($db,$owned));
    }
    if ($action==='verify') {
        if (!ofp_account_rate($db,"api:verify:$ip",600,600)) account_reply(429,['error'=>'Too many attempts. Try again later.']);
        $a=ofp_cloud_verify($db,$get('ticket'),$get('server_id'),$get('nonce'),$get('key_id'));
        if (!$a) account_reply(403,['error'=>'Cloud ticket expired or invalid.']);
        account_reply(200,['id'=>$a['id'],'username'=>$a['username']]);
    }
    $limit=in_array($action,['login','register'],true)?12:120;
    if (!ofp_account_rate($db,"api:$action:$ip",$limit,600)) account_reply(429,['error'=>'Too many attempts. Try again later.']);
    ofp_account_prune($db);
    if ($action==='login' || $action==='register') {
        $emailLogin = $action === 'login' && trim($get('email')) !== '';
        $identifier = $emailLogin ? strtolower(trim($get('email'))) : $get('username');
        $rateKey = $emailLogin ? 'login-email:'.hash('sha256',$identifier) : 'username:'.strtolower(substr($identifier,0,15));
        if (!ofp_account_rate($db,$rateKey,40,600)) account_reply(429,['error'=>'Too many attempts. Try again later.']);
        if ($action==='register') {
            ofp_account_register($db,$get('username'),$get('email'),$get('password'));
            if (ofp_account_config()['require_email_verification'])
                account_reply(202,['status'=>'verification_required','message'=>'Check your email to activate your account, then sign in.']);
        }
        $a=ofp_account_login($db,$identifier,$get('password'),$emailLogin);
        if (!$a) account_reply(401,['error'=>$emailLogin ? 'Email or password is incorrect.' : 'Username or password is incorrect.']);
    } elseif ($action==='device_start') {
        account_reply(200,ofp_device_start($db)+['url'=>'https://openfp.retrocs.org/account/pin']);
    } elseif ($action==='device_poll') {
        $a=ofp_device_poll($db,$get('device'));
        if (!$a) account_reply(202,['status'=>'pending']);
    } else {
        $a=ofp_account_from_token($db,$get('session'));
        if (!$a) account_reply(401,['error'=>'Sign in to your cloud profile again.']);
        if (in_array($action,['social','friend_request','friend_accept','friend_remove','friend_block','friend_unblock','invite','invite_dismiss'],true)) {
            if ($action!=='social' && !ofp_account_rate($db,'social:'.$a['id'],40,600)) account_reply(429,['error'=>'Too many friend or invitation changes. Try again later.']);
            if (str_starts_with($action,'friend_')) ofp_social_manage($db,$a['id'],substr($action,7),$get('username'));
            elseif ($action==='invite') ofp_social_invite($db,$a['id'],$get('username'),$get('server'),$get('kind'));
            elseif ($action==='invite_dismiss') ofp_social_dismiss($db,$get('invite'),$a['id']);
            account_reply(200,ofp_social_fields($db,$a['id'],$get('social_extended')==='1')+['notice'=>ofp_social_notice($action)]);
        }
        if(str_starts_with($action,'library')){
            require_once __DIR__.'/../../inc/map-library.php';
            if(!ofp_account_rate($db,'library:'.$a['id'],300,600))account_reply(429,['error'=>'Too many library requests. Try again later.']);
            $service=$get('service')?:'https://openfp.retrocs.org/api/';
            if($action==='library_get'){$d=ofp_library_get($db,$a['id'],$get('id'));if($get('expected')!==''&&(int)$get('expected')!==(int)$d['revision'])account_reply(409,['error'=>'This draft changed. Refresh the library.']);echo $d['text'];exit;}
            if($action==='library_save')account_reply(200,ofp_library_save($db,$a['id'],$get('id'),(int)$get('expected'),$get('map')));
            if($action==='library_delete')ofp_library_delete($db,$a['id'],$get('id'),(int)$get('expected'));
            if($action==='library_favorite')ofp_library_favorite($db,$a['id'],$service,(int)$get('map_id'),$get('favorite')==='1');
            account_reply(200,ofp_library_fields(ofp_library_list($db,$a['id'],$service)));
        }
        if($action==='map_publish'){
            require_once __DIR__.'/../../inc/map-community.php';
            $result=ofp_map_publish($db,$a['id'],$get('map'),max(0,(int)$get('series')),max(0,(int)$get('expected')),$get('note'));
            account_reply(200,$result);
        }
        if ($action==='profile') account_reply(200, ['username'=>$a['username'],'key'=>$a['player_key'],'session'=>$get('session')] + ofp_account_preferences($db, $a['id'], $client) + ($get('friends')==='1'?ofp_social_friend_fields($db,$a['id']):[]));
        if ($action==='profile_save') {
            $values=['favorite_tank'=>$get('favorite_tank'), 'avatar'=>$get('avatar')];
            if (array_key_exists('steering', $_POST)) $values['steering']=$get('steering');
            if (!preg_match('/\A[a-f0-9]{64}\z/D', $get('revision')))
                account_reply(409, ['error'=>'Refresh your cloud profile before saving.']);
            $saved = ofp_account_save_preferences($db, $a['id'], $values, $client, $get('revision'));
            account_reply(200, ['status'=>'saved', 'revision'=>$saved['revision']]);
        }
        if ($action==='logout') {
            $db->prepare('DELETE FROM account_sessions WHERE token_hash = ?')->execute([hash('sha256',$get('session'))]);
            account_reply(200,['status'=>'signed out']);
        }
        if ($action==='ticket') account_reply(200,['ticket'=>ofp_cloud_ticket($db,$a,$get('server_id'),$get('nonce'),$get('key_id'))]);
        account_reply(400,['error'=>'Unknown action.']);
    }
    account_reply(200,['id'=>$a['id'],'username'=>$a['username'],'key'=>$a['player_key'],'session'=>ofp_account_session($db,$a['id'],$client)] + ofp_account_preferences($db, $a['id'], $client) + ($get('friends')==='1'?ofp_social_friend_fields($db,$a['id']):[]));
} catch (OfpServerPairRate $e) { account_reply(429,['error'=>$e->getMessage()]); }
catch (OfpProfileConflict $e) { account_reply(409,['error'=>$e->getMessage()]); }
catch (OfpLibraryConflict $e) { account_reply(409,['error'=>$e->getMessage()]); }
catch (OfpMapConflict $e) { account_reply(409,['error'=>$e->getMessage()]); }
catch (InvalidArgumentException $e) { account_reply(400,['error'=>$e->getMessage()]); }
catch (Throwable $e) { error_log('OpenFP account API failed: '.$e->getMessage()); account_reply(503,['error'=>'Account service unavailable. Try again later.']); }
