<?php
// SPDX-License-Identifier: MIT
// Destructive checks run only against the explicitly named disposable database.
if (($argv[1]??'')==='--redeem') {
    require $argv[2].'/inc/accounts.php';
    file_put_contents($argv[2].'/ready-'.getmypid(),'ready');
    $until=microtime(true)+5;
    while (!is_file($argv[2].'/go') && microtime(true)<$until) usleep(10000);
    try { ofp_owned_server_pair_redeem(ofp_db(),$argv[3],'race-'.getmypid());echo 'won'; }
    catch (InvalidArgumentException $e) {echo 'lost';}
    exit;
}
$dsn=getenv('OFP_ACCOUNT_TEST_DSN')?:'';
if (!preg_match('/\Amysql:.*dbname=openfp_account_test(?:;|\z)/D',$dsn)) {fwrite(STDERR,"Set OFP_ACCOUNT_TEST_DSN to disposable openfp_account_test.\n");exit(77);}
$fixture=sys_get_temp_dir().'/ofp-server-pair-'.bin2hex(random_bytes(8));mkdir($fixture,0700);mkdir($fixture.'/inc',0700);
$config=['db'=>['dsn'=>$dsn,'user'=>getenv('OFP_ACCOUNT_TEST_USER')?:'root','password'=>getenv('OFP_ACCOUNT_TEST_PASSWORD')?:'','create_tables'=>true],
         'accounts'=>['require_email_verification'=>false]];
file_put_contents($fixture.'/config.inc.php','<?php return '.var_export($config,true).';');
foreach (['account-erasure','gallery-index','map-library','career','accounts','account-servers','account-social','account-export','smtp','listing','migrations','map-catalog','reset-plan'] as $name)
    copy(__DIR__.'/../public-website/inc/'.$name.'.php',$fixture.'/inc/'.$name.'.php');
require $fixture.'/inc/accounts.php';require $fixture.'/inc/reset-plan.php';
function paired_check(bool $value,string $message): void {if (!$value) throw new RuntimeException($message);}
function paired_reject(callable $action,string $message): void {try {$action();} catch (InvalidArgumentException $e) {return;}throw new RuntimeException($message);}
try {
    $db=ofp_db();ofp_reset_data($db);
    $owner=ofp_account_register($db,'PinOwner','pin-owner@example.invalid','fixture-password-123');
    $other=ofp_account_register($db,'PinOther','pin-other@example.invalid','fixture-password-123');
    // An existing version-23 server gets a finite transition period, preserving its ID/token.
    $old=bin2hex(random_bytes(16));$token=bin2hex(random_bytes(32));
    $db->prepare('INSERT INTO owned_servers(id,owner_id,token_hash,name,created,updated) VALUES(?,?,?,?,?,?)')->execute([$old,$owner,hash('sha256',$token),'Legacy',time(),time()]);
    $db->exec('ALTER TABLE owned_servers DROP COLUMN health, DROP COLUMN health_updated');$db->exec('ALTER TABLE owned_servers DROP COLUMN credential_expires');$db->exec('DROP TABLE owned_server_pairings');
    $db->exec("UPDATE ofp_meta SET v='23' WHERE k='schema_version'");$before=time();
    paired_check(count(ofp_migrate($db))===6 && ofp_schema_version($db)===29,'schema 23 upgrades once');
    $legacy=ofp_owned_server_auth($db,$old,$token,str_repeat('01',16),true);
    paired_check($legacy && (int)$legacy['credential_expires']>=$before+90*86400,'migration preserves credentials for 90 days');
    paired_check(ofp_migrate($db)===[],'migration never renews an existing token a second time');
    $transferPin=ofp_owned_server_pair_start($db,$owner,'',$old);
    ofp_owned_server_transfer($db,$old,$owner,'offer','PinOther','fixture-password-123');
    ofp_owned_server_transfer($db,$old,$other,'accept','','fixture-password-123');
    paired_reject(fn()=>ofp_owned_server_pair_redeem($db,$transferPin['pin'],'former-owner'),'ownership transfer cancels the previous owner PIN');

    $pair=ofp_owned_server_pair_start($db,$owner,'PIN fixture');
    paired_check(strlen(ofp_owned_server_pin($pair['pin']))===10 && $pair['expires']>=time()+590,'ten-character PIN and ten-minute lifetime');
    $stored=$db->query('SELECT * FROM owned_server_pairings')->fetch(PDO::FETCH_ASSOC);
    paired_check($stored['pin_hash']===ofp_owned_server_pin_hash(ofp_owned_server_pin($pair['pin'])) && !in_array($pair['pin'],$stored,true),'only a PIN hash is stored');
    paired_check((int)$db->query('SELECT COUNT(*) FROM servers')->fetchColumn()===0,'pairing creates no public-list approval or announcement');
    ofp_owned_server_pair_cancel($db,$other,$pair['id']);paired_check(count(ofp_owned_server_pairings($db,$owner))===1,'another owner cannot cancel a PIN');
    paired_reject(fn()=>ofp_owned_server_pair_redeem($db,$pair['pin'],'wrong-target',str_repeat('a',32)),'wrong existing identity is rejected');
    $machine=ofp_owned_server_pair_redeem($db,strtolower($pair['pin']),'first');$id=$machine['server'];$runtime=str_repeat('ab',16);
    paired_check(strlen($id)===32 && $id[12]==='4' && in_array($id[16],['8','9','a','b'],true),'new persistent ID contains UUIDv4 bits');
    paired_check(strlen($machine['credential'])===64 && $machine['expires']>=time()+90*86400-2,'scoped credential lasts 90 days');
    $q=$db->prepare('SELECT token_hash FROM owned_servers WHERE id=?');$q->execute([$id]);
    paired_check($q->fetchColumn()===hash('sha256',$machine['credential']),'machine token is hashed');
    paired_reject(fn()=>ofp_owned_server_pair_redeem($db,$pair['pin'],'replay'),'a consumed PIN cannot be replayed');
    paired_check((bool)ofp_owned_server_auth($db,$id,$machine['credential'],$runtime,true),'paired server binds');
    $db->prepare('INSERT INTO servers(host,port,name,last_seen,hidden,cloud_server) VALUES(?,?,?,?,?,?)')->execute(['127.0.0.1',29926,'Hidden listing',time(),1,$id]);
    ofp_owned_server_manage($db,$id,$owner,'add','PinOther');
    paired_reject(fn()=>ofp_owned_server_pair_start($db,$other,'Hijack',$id),'another account cannot issue a replacement');
    $rotation=ofp_owned_server_pair_start($db,$owner,'',$id);
    paired_check((bool)ofp_owned_server_auth($db,$id,$machine['credential'],$runtime),'issuing a PIN does not revoke a working credential');
    $replacement=ofp_owned_server_pair_start($db,$owner,'',$id);
    paired_reject(fn()=>ofp_owned_server_pair_redeem($db,$rotation['pin'],'old-pin'),'replacement PIN supersedes its predecessor');
    $renewed=ofp_owned_server_pair_redeem($db,$replacement['pin'],'renew',$id);
    paired_check($renewed['server']===$id && $renewed['credential']!==$machine['credential'],'rotation keeps identity');
    paired_check(count(ofp_owned_server_admins($db,$id,$owner))===1,'rotation keeps administrators');
    paired_check((int)$db->query('SELECT hidden FROM servers WHERE port=29926')->fetchColumn()===1,'pairing does not unhide a moderated listing');
    $db->exec('DELETE FROM servers WHERE port=29926');
    paired_check(!ofp_owned_server_auth($db,$id,$machine['credential'],$runtime,true),'old credential is revoked');
    paired_check((bool)ofp_owned_server_auth($db,$id,$renewed['credential'],$runtime,true),'replacement credential binds');
    $cancelledByLogout=ofp_owned_server_pair_start($db,$owner,'',$id);ofp_account_revoke_all($db,$owner);
    paired_reject(fn()=>ofp_owned_server_pair_redeem($db,$cancelledByLogout['pin'],'signed-out'),'sign out everywhere cancels pending PINs');
    paired_check((bool)ofp_owned_server_auth($db,$id,$renewed['credential'],$runtime),'sign out everywhere keeps paired servers connected');
    $db->prepare('UPDATE owned_servers SET credential_expires=1,reported_online=1,last_contact=? WHERE id=?')->execute([time(),$id]);
    paired_check(!ofp_owned_server_auth($db,$id,$renewed['credential'],$runtime),'expired credentials cannot authenticate');
    $rows=array_column(ofp_owned_servers($db,$owner),null,'id');paired_check($rows[$id]['state']==='Expired' && !$rows[$id]['online'],'expiry is visible to owner');
    $rotation=ofp_owned_server_pair_start($db,$owner,'',$id);$renewed=ofp_owned_server_pair_redeem($db,$rotation['pin'],'recover-expired',$id);
    $db->prepare('INSERT INTO servers(host,port,name,last_seen,cloud_server) VALUES(?,?,?,?,?)')->execute(['127.0.0.1',29927,'Existing listing',time(),$id]);
    $rotation=ofp_owned_server_pair_start($db,$owner,'',$id);ofp_owned_server_manage($db,$id,$owner,'disconnect');
    paired_check(!ofp_owned_server_auth($db,$id,$renewed['credential'],$runtime,true),'revocation rejects the token');
    paired_reject(fn()=>ofp_owned_server_pair_redeem($db,$rotation['pin'],'revoked-pin'),'revocation cancels outstanding replacement PINs');
    paired_check((int)$db->query('SELECT COUNT(*) FROM servers')->fetchColumn()===1,'listing ages out instead of being refreshed by a revoked token');
    paired_check(count(ofp_owned_server_admins($db,$id,$owner))===1,'revocation preserves administrators');

    $db->exec('DELETE FROM account_limits');
    $expired=ofp_owned_server_pair_start($db,$owner,'Expired PIN');
    $db->prepare('UPDATE owned_server_pairings SET expires=1 WHERE id=?')->execute([$expired['id']]);
    paired_reject(fn()=>ofp_owned_server_pair_redeem($db,$expired['pin'],'expired'),'expired PIN rejected');
    $cancel=ofp_owned_server_pair_start($db,$owner,'Cancelled');ofp_owned_server_pair_cancel($db,$owner,$cancel['id']);
    paired_reject(fn()=>ofp_owned_server_pair_redeem($db,$cancel['pin'],'cancelled'),'cancelled PIN rejected');
    $limited=ofp_owned_server_pair_start($db,$owner,'Limit');
    for ($i=0;$i<12;$i++) paired_reject(fn()=>ofp_owned_server_pair_redeem($db,sprintf('%010d',$i),'limited-ip'),'invalid PIN rejected');
    try {ofp_owned_server_pair_redeem($db,$limited['pin'],'limited-ip');throw new RuntimeException('IP limit missing');} catch (OfpServerPairRate $e) {}
    for ($i=0;$i<5;$i++) paired_reject(fn()=>ofp_owned_server_pair_redeem($db,$limited['pin'],'pin-limit-'.$i,str_repeat('a',32)),'identity mismatch rejected');
    try {ofp_owned_server_pair_redeem($db,$limited['pin'],'fresh-ip');throw new RuntimeException('PIN limit missing');} catch (OfpServerPairRate $e) {}

    $db->exec('DELETE FROM account_limits');$race=ofp_owned_server_pair_start($db,$owner,'Race');$count=(int)$db->query('SELECT COUNT(*) FROM owned_servers')->fetchColumn();$children=[];
    for ($i=0;$i<2;$i++) {
        $pipes=[];$process=proc_open([PHP_BINARY,__FILE__,'--redeem',$fixture,$race['pin']],[0=>['pipe','r'],1=>['pipe','w'],2=>['pipe','w']],$pipes);
        paired_check(is_resource($process),'start competing PHP worker');fclose($pipes[0]);$children[]=[$process,$pipes];
    }
    $until=microtime(true)+5;while(count(glob($fixture.'/ready-*'))<2 && microtime(true)<$until)usleep(10000);
    paired_check(count(glob($fixture.'/ready-*'))===2,'both workers reached barrier');file_put_contents($fixture.'/go','go');$results=[];
    foreach ($children as [$process,$pipes]) {$results[]=stream_get_contents($pipes[1]);$error=stream_get_contents($pipes[2]);fclose($pipes[1]);fclose($pipes[2]);paired_check(proc_close($process)===0,'race child: '.$error);}
    sort($results);paired_check($results===['lost','won'],'only one competing server can redeem the PIN');
    paired_check((int)$db->query('SELECT COUNT(*) FROM owned_servers')->fetchColumn()===$count+1,'race creates exactly one server');
    $db->exec('DELETE FROM account_limits');
    // Prepare can lose its HTTP reply: the same recovery capability returns
    // the stable identity and no plaintext credential, without another PIN.
    $pin=ofp_owned_server_pair_start($db,$owner,'Recoverable');$attempt=bin2hex(random_bytes(32));$newToken=bin2hex(random_bytes(32));
    $draft=ofp_owned_server_pair_redeem($db,$pin['pin'],'prepare','',$attempt,hash('sha256',$newToken));
    paired_check($draft['credential']==='' && $draft['state']==='prepared','prepare never returns plaintext credential');
    paired_check(!ofp_owned_server_auth($db,$draft['server'],$newToken,$runtime,true),'uncommitted token cannot authenticate');
    $rows=array_column(ofp_owned_servers($db,$owner),null,'id');paired_check($rows[$draft['server']]['state']==='Awaiting setup','unfinished setup is visible');
    $recovered=ofp_owned_server_setup($db,$attempt);paired_check($recovered['server']===$draft['server'] && $recovered['state']==='prepared','lost prepare reply can be resumed');
    paired_check(ofp_owned_server_setup($db,bin2hex(random_bytes(32)))===null,'unknown recovery capability has no access');
    $stored=$db->query('SELECT * FROM owned_server_setups')->fetch(PDO::FETCH_ASSOC);
    paired_check(!in_array($newToken,$stored,true)&&!in_array($attempt,$stored,true),'only token and capability hashes in database');
    $done=ofp_owned_server_setup($db,$attempt,true);paired_check($done['state']==='committed','durably saved token can be committed');
    paired_check((bool)ofp_owned_server_auth($db,$done['server'],$newToken,$runtime,true),'committed token binds');
    paired_check(ofp_owned_server_setup($db,$attempt,true)===$done,'lost commit reply is idempotent');
    paired_check((bool)ofp_owned_server_auth($db,$done['server'],$newToken,$runtime),'retrying commit does not clear an active runtime');
    $before=$db->query("SELECT runtime_id FROM owned_servers WHERE id='".$done['server']."'")->fetchColumn();
    paired_check((bool)ofp_owned_server_auth($db,$done['server'],$newToken,'',false,true),'doctor verifies without requiring runtime');
    paired_check($db->query("SELECT runtime_id FROM owned_servers WHERE id='".$done['server']."'")->fetchColumn()===$before,'doctor does not bind or disturb runtime');
    $pin=ofp_owned_server_pair_start($db,$owner,'',$done['server']);$second=bin2hex(random_bytes(32));$replacement=bin2hex(random_bytes(32));
    ofp_owned_server_pair_redeem($db,$pin['pin'],'replace',$done['server'],$second,hash('sha256',$replacement));
    paired_check((bool)ofp_owned_server_auth($db,$done['server'],$newToken,$runtime),'working token survives incomplete replacement');
    paired_check(!ofp_owned_server_auth($db,$done['server'],$replacement,$runtime,true),'replacement remains inactive before commit');
    ofp_owned_server_manage($db,$done['server'],$owner,'disconnect');
    paired_check(ofp_owned_server_setup($db,$second,true)===null,'revocation cancels pending recovery and cannot resurrect a token');
    $pin=ofp_owned_server_pair_start($db,$owner,'Expire draft');$third=bin2hex(random_bytes(32));
    ofp_owned_server_pair_redeem($db,$pin['pin'],'expire','',$third,hash('sha256',$replacement));
    $db->prepare('UPDATE owned_server_setups SET expires=1 WHERE attempt_hash=?')->execute([ofp_owned_server_attempt_hash($third)]);
    paired_check(ofp_owned_server_setup($db,$third,true)===null,'expired draft cannot activate');
    $pin=ofp_owned_server_pair_start($db,$owner,'Cancel draft');$fourth=bin2hex(random_bytes(32));
    ofp_owned_server_pair_redeem($db,$pin['pin'],'logout','',$fourth,hash('sha256',$replacement));ofp_account_revoke_all($db,$owner);
    paired_check(ofp_owned_server_setup($db,$fourth,true)===null,'global signout cancels uncommitted setups');
    ofp_owned_server_pair_start($db,$owner,'Deletion');ofp_account_delete($db,$owner,'fixture-password-123');
    paired_check(!ofp_owned_server_pairings($db,$owner),'account deletion removes pending setup PINs');
    ofp_reset_data($db);paired_check(!(int)$db->query('SELECT COUNT(*) FROM owned_server_pairings')->fetchColumn(),'full reset clears PINs');
    echo "server pairing: resumable prepare/commit, read-only doctor, migration grace, one-time/expiring PINs, concurrent redemption, stable IDs/admins, rotation/revocation, expiry, rate limits and privacy cleanup passed\n";
} finally {
    foreach (glob($fixture.'/inc/*') as $file) unlink($file);
    foreach (glob($fixture.'/*') as $file) if(is_file($file))unlink($file);
    rmdir($fixture.'/inc');rmdir($fixture);
}
