<?php
// SPDX-License-Identifier: MIT
require_once __DIR__.'/accounts.php';
function ofp_admin_valid(array &$session,string $token,int $now,array $config=[]): bool {
    $ttl=max(60,min(86400,(int)($config['session_seconds']??3600)));
    $idle=max(60,min($ttl,(int)($config['idle_seconds']??1800)));
    $v=$session['admin_auth']??null;
    if($token===''||!is_array($v)||!is_string($v['version']??null)||
       !hash_equals(hash('sha256',$token),$v['version'])||
       ($v['created']??0)>$now||($v['seen']??0)>$now||
       $now-($v['created']??0)>=$ttl||$now-($v['seen']??0)>=$idle){
        unset($session['admin_auth'],$session['admin']);return false;
    }
    $session['admin_auth']['seen']=$now;return true;
}
function ofp_admin_login(PDO $db,array &$session,string $configured,string $supplied,string $ip,int $now): bool {
    // Check the persistent bucket before comparing even a correct password.
    if(!ofp_account_rate($db,'admin-login:'.$ip,5,300))
        throw new InvalidArgumentException('Too many attempts. Wait five minutes before trying again.');
    if($configured===''||!hash_equals($configured,$supplied))return false;
    $session['admin_auth']=['version'=>hash('sha256',$configured),'created'=>$now,'seen'=>$now];return true;
}
