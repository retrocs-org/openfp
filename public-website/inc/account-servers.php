<?php
// SPDX-License-Identifier: MIT
// Scoped machine credentials are independent of browser/game sessions. Only
// the account owner can delegate administration; the machine cannot delegate.
const OFP_SERVER_ADMINS_MAX = 32;
function ofp_owned_server_lock(PDO $db): string { return $db->getAttribute(PDO::ATTR_DRIVER_NAME)==='sqlite'?'':' FOR UPDATE'; }
const OFP_SERVER_PAIR_SECONDS = 600;
const OFP_SERVER_TOKEN_SECONDS = 90 * 86400;
class OfpServerPairRate extends InvalidArgumentException {}
function ofp_owned_server_pin(string $pin): string {
    $pin = strtoupper(str_replace([' ', '-'], '', trim($pin)));
    return preg_match('/\A[0-9A-HJKMNP-TV-Z]{10}\z/D', $pin) ? $pin : '';
}
function ofp_owned_server_pin_hash(string $pin): string { return hash('sha256', 'openfp-server-pair:' . $pin); }
function ofp_owned_server_pair_start(PDO $db, string $owner, string $name='', string $server=''): array {
    if (!ofp_account_rate($db, 'server-pair-create:' . $owner, 10, 600)) throw new OfpServerPairRate('Too many setup PINs. Try again later.');
    if ($server!=='' && !preg_match('/\A[a-f0-9]{32}\z/D', $server)) throw new InvalidArgumentException('Invalid server identity.');
    $db->beginTransaction();
    try {
        $q=$db->prepare('SELECT id FROM accounts WHERE id=?'.ofp_owned_server_lock($db));$q->execute([$owner]);
        if (!$q->fetchColumn() || !ofp_account_id_active($db,$owner)) throw new InvalidArgumentException('An active cloud account is required.');
        if ($server!=='') {
            $q=$db->prepare('SELECT owner_id,name FROM owned_servers WHERE id=?'.ofp_owned_server_lock($db));$q->execute([$server]);$existing=$q->fetch(PDO::FETCH_ASSOC);
            if (!$existing || $existing['owner_id']!==$owner) throw new InvalidArgumentException('Only this server owner can pair it again.');
            $name=$existing['name'];
            $db->prepare('DELETE FROM owned_server_pairings WHERE server_id=?')->execute([$server]);
            $db->prepare('DELETE FROM owned_server_setups WHERE server_id=? AND committed=0')->execute([$server]);
        } else {
            $name=ofp_clean($name,40);if ($name==='') throw new InvalidArgumentException('Choose a server name.');
            $q=$db->prepare('SELECT COUNT(*) FROM owned_servers WHERE owner_id=?');$q->execute([$owner]);
            if ((int)$q->fetchColumn()>=64) throw new InvalidArgumentException('This account already owns 64 servers.');
        }
        $db->prepare('DELETE FROM owned_server_pairings WHERE owner_id=? AND expires<=?')->execute([$owner,time()]);
        $q=$db->prepare('SELECT COUNT(*) FROM owned_server_pairings WHERE owner_id=?');$q->execute([$owner]);
        if ((int)$q->fetchColumn()>=16) throw new InvalidArgumentException('Cancel an unused setup PIN before creating another.');
        $alphabet='0123456789ABCDEFGHJKMNPQRSTVWXYZ';$random=random_bytes(10);$pin='';
        for ($i=0;$i<10;$i++) $pin.=$alphabet[ord($random[$i]) & 31];
        $id=bin2hex(random_bytes(16));$expires=time()+OFP_SERVER_PAIR_SECONDS;
        $db->prepare('INSERT INTO owned_server_pairings(id,pin_hash,owner_id,server_id,name,created,expires) VALUES(?,?,?,?,?,?,?)')
           ->execute([$id,ofp_owned_server_pin_hash($pin),$owner,$server?:null,$name,time(),$expires]);
        $db->commit();return ['id'=>$id,'pin'=>substr($pin,0,5).'-'.substr($pin,5),'expires'=>$expires,'name'=>$name,'server'=>$server];
    } catch (Throwable $e) { if ($db->inTransaction()) $db->rollBack();throw $e; }
}
function ofp_owned_server_pairings(PDO $db,string $owner): array {
    $q=$db->prepare('SELECT id,server_id,name,expires FROM owned_server_pairings WHERE owner_id=? AND expires>? ORDER BY created,id');
    $q->execute([$owner,time()]);return $q->fetchAll(PDO::FETCH_ASSOC);
}
function ofp_owned_server_pair_cancel(PDO $db,string $owner,string $id): bool {
    $q=$db->prepare('DELETE FROM owned_server_pairings WHERE id=? AND owner_id=?');$q->execute([$id,$owner]);return $q->rowCount()===1;
}
function ofp_owned_server_pair_redeem(PDO $db,string $pin,string $ip,string $expected='',string $attempt='',string $credentialHash=''): array {
    $staged=$attempt!=='';
    if ($staged && (!preg_match('/\A[a-f0-9]{64}\z/D',$attempt) || !preg_match('/\A[a-f0-9]{64}\z/D',$credentialHash))) throw new InvalidArgumentException('Invalid setup request.');
    if (!ofp_account_rate($db,'server-pair-ip:'.$ip,12,600)) throw new OfpServerPairRate('Too many setup attempts. Try again later.');
    $pin=ofp_owned_server_pin($pin);$hash=ofp_owned_server_pin_hash($pin);
    if (!ofp_account_rate($db,'server-pair-pin:'.$hash,5,600)) throw new OfpServerPairRate('Too many attempts for this setup PIN. Create a new PIN.');
    if (!$pin || ($expected!=='' && !preg_match('/\A[a-f0-9]{32}\z/D',$expected))) throw new InvalidArgumentException('Setup PIN is invalid, expired or already used.');
    $q=$db->prepare('SELECT owner_id FROM owned_server_pairings WHERE pin_hash=?');$q->execute([$hash]);$owner=$q->fetchColumn();
    if (!$owner) throw new InvalidArgumentException('Setup PIN is invalid, expired or already used.');
    $db->beginTransaction();
    try {
        // Use the same account -> pairing/server lock order for parallel PHP workers.
        $q=$db->prepare('SELECT * FROM accounts WHERE id=?'.ofp_owned_server_lock($db));$q->execute([$owner]);$account=$q->fetch(PDO::FETCH_ASSOC);
        if (!$account || !ofp_account_active($account)) throw new InvalidArgumentException('The owner account is unavailable.');
        $q=$db->prepare('SELECT * FROM owned_server_pairings WHERE pin_hash=?'.ofp_owned_server_lock($db));$q->execute([$hash]);$pair=$q->fetch(PDO::FETCH_ASSOC);
        if (!$pair || (int)$pair['expires']<=time() || $pair['owner_id']!==$owner) throw new InvalidArgumentException('Setup PIN is invalid, expired or already used.');
        $id=$pair['server_id']??'';
        if ($expected!=='' && $expected!==$id) throw new InvalidArgumentException('Choose Pair again for this existing server in My servers. Its ID will be kept.');
        if ($id!=='') {
            $q=$db->prepare('SELECT owner_id,token_hash FROM owned_servers WHERE id=?'.ofp_owned_server_lock($db));$q->execute([$id]);$old=$q->fetch(PDO::FETCH_ASSOC);
            if (!$old || $old['owner_id']!==$owner) throw new InvalidArgumentException('Only the current owner can pair this server.');
        } else {
            $q=$db->prepare('SELECT COUNT(*) FROM owned_servers WHERE owner_id=?');$q->execute([$owner]);
            if ((int)$q->fetchColumn()>=64) throw new InvalidArgumentException('This account already owns 64 servers.');
            $uuid=random_bytes(16);$uuid[6]=chr((ord($uuid[6]) & 15)|64);$uuid[8]=chr((ord($uuid[8]) & 63)|128);$id=bin2hex($uuid);
        }
        $token=$staged?'':bin2hex(random_bytes(32));$expires=time()+OFP_SERVER_TOKEN_SECONDS;
        if ($staged) {
            // The new token already exists durably on the daemon. Keep the old
            // credential usable until its replacement is saved and committed.
            $db->prepare('DELETE FROM owned_server_setups WHERE server_id=?')->execute([$id]);
            if (!$pair['server_id']) $db->prepare('INSERT INTO owned_servers(id,owner_id,token_hash,credential_expires,name,created,updated) VALUES(?,?,NULL,0,?,?,?)')->execute([$id,$owner,$pair['name'],time(),time()]);
            $db->prepare('INSERT INTO owned_server_setups(attempt_hash,owner_id,server_id,credential_hash,base_hash,credential_expires,expires,is_new) VALUES(?,?,?,?,?,?,?,?)')
               ->execute([ofp_owned_server_attempt_hash($attempt),$owner,$id,$credentialHash,$old['token_hash']??null,$expires,time()+900,$pair['server_id']?0:1]);
        } else {
            $db->prepare('DELETE FROM owned_server_setups WHERE server_id=?')->execute([$id]);
            if ($pair['server_id']) $db->prepare('UPDATE owned_servers SET token_hash=?,credential_expires=?,runtime_id=NULL,updated=? WHERE id=?')->execute([hash('sha256',$token),$expires,time(),$id]);
            else $db->prepare('INSERT INTO owned_servers(id,owner_id,token_hash,credential_expires,name,created,updated) VALUES(?,?,?,?,?,?,?)')->execute([$id,$owner,hash('sha256',$token),$expires,$pair['name'],time(),time()]);
            ofp_owned_server_record($db,$id,$pair['server_id']?'reconnect':'register',$owner);
        }
        $db->prepare('DELETE FROM owned_server_pairings WHERE id=?')->execute([$pair['id']]);
        $db->commit();return ['server'=>$id,'credential'=>$token,'expires'=>$expires,'owner'=>$owner,'owner_name'=>$account['username'],'state'=>$staged?'prepared':'committed'];
    } catch (Throwable $e) { if ($db->inTransaction()) $db->rollBack();throw $e; }
}
function ofp_owned_server_attempt_hash(string $attempt): string { return hash('sha256','openfp-server-setup:'.$attempt); }
// A recovery capability never returns a token, and cannot replace a token that
// has since been rotated/revoked or transferred to another account.
function ofp_owned_server_setup(PDO $db,string $attempt,bool $commit=false): ?array {
    if (!preg_match('/\A[a-f0-9]{64}\z/D',$attempt)) throw new InvalidArgumentException('Invalid setup recovery request.');
    $hash=ofp_owned_server_attempt_hash($attempt);
    $q=$db->prepare('SELECT owner_id,server_id FROM owned_server_setups WHERE attempt_hash=?');$q->execute([$hash]);$hint=$q->fetch(PDO::FETCH_ASSOC);
    if (!$hint) return null;
    $db->beginTransaction();
    try {
        $q=$db->prepare('SELECT * FROM accounts WHERE id=?'.ofp_owned_server_lock($db));$q->execute([$hint['owner_id']]);$a=$q->fetch(PDO::FETCH_ASSOC);
        $q=$db->prepare('SELECT * FROM owned_servers WHERE id=?'.ofp_owned_server_lock($db));$q->execute([$hint['server_id']]);$s=$q->fetch(PDO::FETCH_ASSOC);
        $q=$db->prepare('SELECT * FROM owned_server_setups WHERE attempt_hash=?'.ofp_owned_server_lock($db));$q->execute([$hash]);$setup=$q->fetch(PDO::FETCH_ASSOC);
        if (!$setup || (int)$setup['expires']<=time()) {$db->commit();return null;}
        if (!$a || !ofp_account_active($a) || !$s || $s['owner_id']!==$setup['owner_id']) throw new InvalidArgumentException('Setup was cancelled or ownership changed.');
        $expected=$setup['committed']?$setup['credential_hash']:$setup['base_hash'];
        if ($expected!==$s['token_hash']) throw new InvalidArgumentException('Setup was cancelled or the credential changed.');
        if ($commit && !$setup['committed']) {
            $db->prepare('UPDATE owned_servers SET token_hash=?,credential_expires=?,runtime_id=NULL,updated=? WHERE id=?')->execute([$setup['credential_hash'],$setup['credential_expires'],time(),$s['id']]);
            $db->prepare('UPDATE owned_server_setups SET committed=1,expires=? WHERE attempt_hash=?')->execute([time()+86400,$hash]);
            ofp_owned_server_record($db,$s['id'],$setup['is_new']?'register':'reconnect',$a['id']);
            $setup['committed']=1;
        }
        $db->commit();return ['server'=>$s['id'],'owner'=>$a['id'],'owner_name'=>$a['username'],'expires'=>(int)$setup['credential_expires'],'state'=>$setup['committed']?'committed':'prepared'];
    } catch (Throwable $e) {if ($db->inTransaction()) $db->rollBack();throw $e;}
}
function ofp_owned_server_auth(PDO $db,string $id,string $token,string $runtime,bool $bind=false,bool $probe=false): ?array {
    if (($probe&&$bind)||!preg_match('/\A[a-f0-9]{32}\z/D',$id)||!preg_match('/\A[a-f0-9]{64}\z/D',$token)||(!$probe&&!preg_match('/\A[a-f0-9]{32}\z/D',$runtime))) return null;
    $db->beginTransaction();
    try {
        $q=$db->prepare('SELECT s.*, a.username, a.email_verified FROM owned_servers s JOIN accounts a ON a.id=s.owner_id WHERE s.id=?'.ofp_owned_server_lock($db));$q->execute([$id]);$s=$q->fetch(PDO::FETCH_ASSOC);
        if (!$s || !$s['token_hash'] || (int)$s['credential_expires']<=time() || !hash_equals($s['token_hash'],hash('sha256',$token)) || !ofp_account_active($s) || (!$bind && !$probe && !hash_equals($s['runtime_id']??'', $runtime))) {$db->rollBack();return null;}
        if ($bind) $db->prepare('UPDATE owned_servers SET runtime_id=?,updated=? WHERE id=?')->execute([$runtime,time(),$id]);
        $db->commit();return $s;
    } catch (Throwable $e) {$db->rollBack();throw $e;}
}
function ofp_owned_server_snapshot(PDO $db,array $server): array {
    $out=['owner'=>$server['owner_id'],'owner_name'=>$server['username'],'expires'=>(int)$server['credential_expires']];$n=0;
    $q=$db->prepare('SELECT a.id,a.email_verified FROM owned_server_admins d JOIN accounts a ON a.id=d.account_id WHERE d.server_id=? ORDER BY a.username_key');$q->execute([$server['id']]);
    foreach ($q->fetchAll(PDO::FETCH_ASSOC) as $a) if (ofp_account_active($a)) $out['admin'.$n++]=$a['id'];
    $out['admins']=$n;return $out;
}
function ofp_owned_servers(PDO $db,string $owner): array {
    $q=$db->prepare('SELECT s.id,s.name,s.created,s.updated,s.transfer_to,s.transfer_expires,s.last_contact,s.version,s.map,s.players,s.max_players,s.running,s.reported_online,s.credential_expires,s.health,s.health_updated,(s.token_hash IS NOT NULL) AS connected,t.username AS transfer_name FROM owned_servers s LEFT JOIN accounts t ON t.id=s.transfer_to WHERE s.owner_id=? ORDER BY s.name,s.id');$q->execute([$owner]);$rows=$q->fetchAll(PDO::FETCH_ASSOC);
    foreach ($rows as &$row) { $expired=(int)$row['credential_expires']<=time();$row['online']=(bool)($row['connected'] && !$expired && $row['reported_online'] && (int)$row['last_contact']>=time()-ofp_config()['expire_after']); $q=$db->prepare('SELECT 1 FROM owned_server_setups WHERE server_id=? AND committed=0 AND expires>?');$q->execute([$row['id'],time()]);$preparing=(bool)$q->fetchColumn();$row['state']=!$row['connected']?($preparing?'Awaiting setup':'Revoked'):($expired?'Expired':($row['online']?'Online':'Offline'));$row['credential_warning']=$row['connected'] && !$expired && (int)$row['credential_expires']<=time()+14*86400?'Credential expires soon. Pair again before expiry.':''; } unset($row);return $rows;
}
function ofp_owned_server_admins(PDO $db,string $id,string $owner): array {
    $q=$db->prepare('SELECT a.id,a.username FROM owned_server_admins d JOIN accounts a ON a.id=d.account_id JOIN owned_servers s ON s.id=d.server_id WHERE d.server_id=? AND s.owner_id=? ORDER BY a.username_key');$q->execute([$id,$owner]);return $q->fetchAll(PDO::FETCH_ASSOC);
}
function ofp_owned_server_manage(PDO $db,string $id,string $actor,string $action,string $target=''): void {
    $db->beginTransaction();
    try {
        $q=$db->prepare('SELECT owner_id FROM owned_servers WHERE id=?'.ofp_owned_server_lock($db));$q->execute([$id]);
        if ($q->fetchColumn()!==$actor) throw new InvalidArgumentException('Only the server owner can manage its administrators.');
        if ($action==='disconnect') {
            $db->prepare('UPDATE owned_servers SET token_hash=NULL,credential_expires=0,runtime_id=NULL,reported_online=0 WHERE id=?')->execute([$id]);
            ofp_owned_server_record($db,$id,'disconnect',$actor);
            $db->prepare('DELETE FROM owned_server_pairings WHERE server_id=?')->execute([$id]);
            $db->prepare('DELETE FROM owned_server_setups WHERE server_id=?')->execute([$id]);
            // Existing listing rows age out normally; revoked credentials cannot refresh them.
        } elseif ($action==='add') {
            $q=$db->prepare('SELECT id,email_verified FROM accounts WHERE username_key=?'.ofp_owned_server_lock($db));$q->execute([strtolower(trim($target))]);$a=$q->fetch(PDO::FETCH_ASSOC);
            if (!$a || !ofp_account_active($a)) throw new InvalidArgumentException('Choose an existing, activated cloud username.');
            if ($a['id']===$actor) throw new InvalidArgumentException('The owner is already an administrator.');
            $q=$db->prepare('SELECT 1 FROM owned_server_admins WHERE server_id=? AND account_id=?');$q->execute([$id,$a['id']]);
            if (!$q->fetchColumn()) {
                $q=$db->prepare('SELECT COUNT(*) FROM owned_server_admins WHERE server_id=?');$q->execute([$id]);
                if ((int)$q->fetchColumn()>=OFP_SERVER_ADMINS_MAX) throw new InvalidArgumentException('This server already has 32 additional administrators.');
                $db->prepare('INSERT INTO owned_server_admins(server_id,account_id) VALUES(?,?)')->execute([$id,$a['id']]);
                ofp_owned_server_record($db,$id,'admin_add',$actor,$a['id']);
            }
        } elseif ($action==='remove') {
            if ($target===$actor) throw new InvalidArgumentException('The owner always remains an administrator.');
            $q=$db->prepare('DELETE FROM owned_server_admins WHERE server_id=? AND account_id=?');$q->execute([$id,$target]);
            if ($q->rowCount()) ofp_owned_server_record($db,$id,'admin_remove',$actor,$target);
        } else throw new InvalidArgumentException('Unknown server action.');
        $db->commit();
    } catch (Throwable $e) {$db->rollBack();throw $e;}
}

// Events contain account IDs, never snapshots of usernames, emails or credentials.
// Display names follow account deletion. Free-form moderation reasons are private
// to the owner and removed when an involved account is deleted.
function ofp_owned_server_record(PDO $db,string $server,string $action,string $actor='',string $target='',string $reason='',string $event='',int $expires=0,int $occurred=0,string $outcome='completed'): void {
    $event=$event?:bin2hex(random_bytes(16));
    $q=$db->prepare('SELECT 1 FROM owned_server_events WHERE server_id=? AND event_id=?');$q->execute([$server,$event]);
    if ($q->fetchColumn()) return;
    $db->prepare('INSERT INTO owned_server_events(server_id,event_id,at,action,actor_id,target_id,reason,expires,occurred,outcome) VALUES(?,?,?,?,?,?,?,?,?,?)')
       ->execute([$server,$event,time(),$action,$actor?:null,$target?:null,ofp_clean($reason,160),$expires,$occurred?:time(),$outcome]);
    $db->prepare('DELETE FROM owned_server_events WHERE server_id=? AND at<?')->execute([$server,time()-90*86400]);
}
function ofp_owned_server_history(PDO $db,string $id,string $owner): array {
    $q=$db->prepare("SELECT e.at,e.occurred,e.expires,e.outcome,e.action,e.reason,CASE WHEN e.actor_id IS NULL THEN 'Server console' ELSE COALESCE(a.username,'Deleted player') END AS actor,COALESCE(t.username,CASE WHEN e.target_id IS NULL THEN '' ELSE 'Deleted player' END) AS target FROM owned_server_events e JOIN owned_servers s ON s.id=e.server_id LEFT JOIN accounts a ON a.id=e.actor_id LEFT JOIN accounts t ON t.id=e.target_id WHERE s.id=? AND s.owner_id=? AND e.at>=? ORDER BY e.at DESC,e.seq DESC LIMIT 50");
    $q->execute([$id,$owner,time()-90*86400]);return $q->fetchAll(PDO::FETCH_ASSOC);
}
function ofp_owned_server_report_event(PDO $db,array $server,string $event,string $action,string $actor,string $target,string $reason,string $expiry='',string $when='',string $outcome=''): void {
    $outcome=$outcome?:'reported';
    if (!in_array($outcome,['reported','completed','failed','interrupted'],true)) throw new InvalidArgumentException('Invalid moderation outcome.');
    if (!preg_match('/\A[a-f0-9]{32}\z/D',$event) || !in_array($action,['kick','ban','mute','unmute','unban'],true) ||
        ($actor!=='' && !preg_match('/\A[a-f0-9]{32}\z/D',$actor)) || ($target!=='' && !preg_match('/\A[a-f0-9]{32}\z/D',$target)))
        throw new InvalidArgumentException('Invalid moderation event.');
    $occurred=$when===''?time():(int)$when;$expires=$expiry===''?0:(int)$expiry;
    if (($when!=='' && (!ctype_digit($when)||strlen($when)>11)) || ($expiry!=='' && (!ctype_digit($expiry)||strlen($expiry)>11)) || $occurred>time()+300 || $occurred<1 || ($expires && ($expires<$occurred || $expires>$occurred+604800)) || (in_array($action,['kick','unban','unmute'],true)&&$expires)) throw new InvalidArgumentException('Invalid moderation expiry.');
    $db->beginTransaction();
    try {
        $q=$db->prepare('SELECT owner_id FROM owned_servers WHERE id=?'.ofp_owned_server_lock($db));$q->execute([$server['id']]);
        if ($q->fetchColumn()!==$server['owner_id']) throw new InvalidArgumentException('Refresh server permissions before reporting events.');
        // This is a report from the authenticated dedicated server, not a browser
        // command. A queued report remains valid after an admin loses their grant.
        $q=$db->prepare('SELECT 1 FROM owned_server_events WHERE server_id=? AND event_id=?');$q->execute([$server['id'],$event]);
        if ($q->fetchColumn()) {$db->commit();return;}
        $q=$db->prepare('SELECT 1 FROM deleted_accounts WHERE id IN (?,?)');$q->execute([$actor,$target]);
        $deleted=(bool)$q->fetchColumn();if ($deleted) $reason='';
        ofp_owned_server_record($db,$server['id'],$action,$actor,$target,$reason,$event,$expires,$occurred,$outcome);
        $q=$db->prepare('SELECT 1 FROM deleted_accounts WHERE id=?');$q->execute([$target]);$targetDeleted=(bool)$q->fetchColumn();
        if ($target!=='' && !$targetDeleted && in_array($outcome,['reported','completed'],true)) {
            if (in_array($action,['ban','mute'],true)) {
                $db->prepare('DELETE FROM owned_server_restrictions WHERE server_id=? AND account_id=? AND kind=?')->execute([$server['id'],$target,$action]);
                $db->prepare('INSERT INTO owned_server_restrictions VALUES(?,?,?,?,?,?)')->execute([$server['id'],$target,$action,$expires,ofp_clean($reason,160),$actor?:null]);
            } elseif (in_array($action,['unban','unmute'],true)) $db->prepare('DELETE FROM owned_server_restrictions WHERE server_id=? AND account_id=? AND kind=?')->execute([$server['id'],$target,substr($action,2)]);
        }
        $db->commit();
    } catch (Throwable $e) {$db->rollBack();throw $e;}
}
function ofp_owned_server_transfers(PDO $db,string $account): array {
    $q=$db->prepare('SELECT s.id,s.name,a.username AS owner FROM owned_servers s JOIN accounts a ON a.id=s.owner_id WHERE s.transfer_to=? AND s.transfer_expires>? ORDER BY s.name');
    $q->execute([$account,time()]);return $q->fetchAll(PDO::FETCH_ASSOC);
}
function ofp_owned_server_transfer(PDO $db,string $id,string $actor,string $action,string $username='',string $password=''): void {
    $db->beginTransaction();
    try {
        $q=$db->prepare('SELECT * FROM owned_servers WHERE id=?'.ofp_owned_server_lock($db));$q->execute([$id]);$s=$q->fetch(PDO::FETCH_ASSOC);
        if (!$s) throw new InvalidArgumentException('That server is unavailable.');
        if (in_array($action,['offer','cancel'],true)) {
            if ($s['owner_id']!==$actor) throw new InvalidArgumentException('Only the server owner can transfer ownership.');
            if ($action==='offer') {
                ofp_account_check_password($db,$actor,$password);
                $q=$db->prepare('SELECT id,email_verified FROM accounts WHERE username_key=?'.ofp_owned_server_lock($db));$q->execute([strtolower(trim($username))]);$target=$q->fetch(PDO::FETCH_ASSOC);
                if (!$target || !ofp_account_active($target) || $target['id']===$actor) throw new InvalidArgumentException('Choose another existing, activated cloud username.');
                $db->prepare('UPDATE owned_servers SET transfer_to=?,transfer_expires=? WHERE id=?')->execute([$target['id'],time()+7*86400,$id]);
                ofp_owned_server_record($db,$id,'transfer_offer',$actor,$target['id']);
            } else {
                $db->prepare('UPDATE owned_servers SET transfer_to=NULL,transfer_expires=0 WHERE id=?')->execute([$id]);
                if ($s['transfer_to']) ofp_owned_server_record($db,$id,'transfer_cancel',$actor,$s['transfer_to']);
            }
        } elseif (in_array($action,['accept','decline'],true)) {
            if ($s['transfer_to']!==$actor || (int)$s['transfer_expires']<=time()) throw new InvalidArgumentException('This transfer is unavailable or expired.');
            ofp_account_check_password($db,$actor,$password);
            if ($action==='accept') {
                $q=$db->prepare('SELECT COUNT(*) FROM owned_servers WHERE owner_id=?');$q->execute([$actor]);
                if ((int)$q->fetchColumn()>=64) throw new InvalidArgumentException('This account already owns 64 servers.');
                $db->prepare('UPDATE owned_servers SET owner_id=?,transfer_to=NULL,transfer_expires=0 WHERE id=?')->execute([$actor,$id]);
                $db->prepare('DELETE FROM owned_server_admins WHERE server_id=? AND account_id IN (?,?)')->execute([$id,$actor,$s['owner_id']]);
                $db->prepare('DELETE FROM owned_server_pairings WHERE server_id=?')->execute([$id]);
            $db->prepare('DELETE FROM owned_server_setups WHERE server_id=?')->execute([$id]);
                ofp_owned_server_record($db,$id,'transfer_accept',$actor,$s['owner_id']);
            } else {
                $db->prepare('UPDATE owned_servers SET transfer_to=NULL,transfer_expires=0 WHERE id=?')->execute([$id]);
                ofp_owned_server_record($db,$id,'transfer_decline',$actor,$s['owner_id']);
            }
        } else throw new InvalidArgumentException('Unknown transfer action.');
        $db->commit();
    } catch (Throwable $e) {$db->rollBack();throw $e;}
}

function ofp_owned_server_restrictions(PDO $db,string $id,string $owner): array {
    $q=$db->prepare('SELECT r.kind,r.expires,r.reason,a.username FROM owned_server_restrictions r JOIN owned_servers s ON s.id=r.server_id JOIN accounts a ON a.id=r.account_id WHERE s.id=? AND s.owner_id=? AND (r.expires=0 OR r.expires>?) ORDER BY r.kind,a.username_key');
    $q->execute([$id,$owner,time()]);return $q->fetchAll(PDO::FETCH_ASSOC);
}

// Owner-only operational data, never included in public listing rows.
function ofp_server_health(string $text): ?array {
    if(strlen($text)>1500)return null;$in=json_decode($text,true);if(!is_array($in)||($in['format']??null)!==1)return null;
    $out=['format'=>1];foreach(['maintenance','matches','match_oldest','match_upload','moderation','moderation_oldest','cloud_contact','database_errors'] as $key){
        $v=$in[$key]??null;if(!is_int($v)||$v<0||$v>99999999999)return null;$out[$key]=$v;
    }
    if($out['maintenance']>1||$out['matches']>129||$out['moderation']>4096||$out['match_upload']>time()+300||$out['cloud_contact']>time()+300)return null;
    return $out;
}
function ofp_server_health_label(array $server): string {
    $health=json_decode($server['health']??'',true);if(!$health)return 'Operational health unavailable; update the server to send it.';
    $last=$health['match_upload']?gmdate('Y-m-d H:i:s',$health['match_upload']).' UTC':'not yet reported this run';
    return ($server['online']?'':'Last reported health · ').($health['maintenance']?'Maintenance · ':'').$health['matches'].' match reports queued (oldest '.$health['match_oldest'].'s) · '.$health['moderation'].' moderation reports queued (oldest '.$health['moderation_oldest'].'s) · Last match upload: '.$last.' · Database errors: '.$health['database_errors'];
}
