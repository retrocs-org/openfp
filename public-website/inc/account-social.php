<?php
// SPDX-License-Identifier: MIT
const OFP_CLOUD_FRIENDS_MAX=24;
function ofp_social_pair(string $a,string $b): array {return strcmp($a,$b)<0?[$a,$b]:[$b,$a];}
function ofp_social_friends(PDO $db,string $id): array {
    $q=$db->prepare('SELECT a.id,a.username FROM account_friends f JOIN accounts a ON a.id=CASE WHEN f.lo_id=? THEN f.hi_id ELSE f.lo_id END WHERE (f.lo_id=? OR f.hi_id=?) AND f.accepted=1 ORDER BY a.username_key');
    $q->execute([$id,$id,$id]);return $q->fetchAll(PDO::FETCH_ASSOC);
}
function ofp_social_requests(PDO $db,string $id): array {
    $q=$db->prepare('SELECT a.id,a.username,f.requester FROM account_friends f JOIN accounts a ON a.id=CASE WHEN f.lo_id=? THEN f.hi_id ELSE f.lo_id END WHERE (f.lo_id=? OR f.hi_id=?) AND f.accepted=0 ORDER BY f.created LIMIT 24');
    $q->execute([$id,$id,$id]);return $q->fetchAll(PDO::FETCH_ASSOC);
}
function ofp_social_are_friends(PDO $db,string $a,string $b): bool {
    $q=$db->prepare('SELECT accepted FROM account_friends WHERE lo_id=? AND hi_id=?');$q->execute(ofp_social_pair($a,$b));return (int)$q->fetchColumn()===1;
}
function ofp_social_blocked(PDO $db,string $a,string $b): bool {
    $q=$db->prepare('SELECT 1 FROM account_blocks WHERE (account_id=? AND blocked_id=?) OR (account_id=? AND blocked_id=?)');
    $q->execute([$a,$b,$b,$a]);return (bool)$q->fetchColumn();
}
function ofp_social_blocks(PDO $db,string $id): array {
    $q=$db->prepare('SELECT a.username FROM account_blocks b JOIN accounts a ON a.id=b.blocked_id WHERE b.account_id=? ORDER BY a.username_key LIMIT 32');
    $q->execute([$id]);return array_column($q->fetchAll(PDO::FETCH_ASSOC),'username');
}
function ofp_social_notice(string $action): string {
    return match($action) {'friend_request'=>'Friend request sent.','friend_accept'=>'Friend request accepted.','friend_remove'=>'Friend or request removed.', 'friend_block'=>'Player blocked.','friend_unblock'=>'Player unblocked.','invite'=>'Invitation sent; expires in 15 minutes.','invite_dismiss'=>'Invitation dismissed.',default=>''};
}
function ofp_social_manage(PDO $db,string $actor,string $action,string $target): void {
    if (!in_array($action,['request','accept','remove','block','unblock'],true)) throw new InvalidArgumentException('Unknown friend action.');
    $q=$db->prepare('SELECT id FROM accounts WHERE username_key=?');$q->execute([strtolower(trim($target))]);$other=$q->fetchColumn();
    if (!$other || $other===$actor) throw new InvalidArgumentException('Choose another existing cloud username.');
    [$lo,$hi]=ofp_social_pair($actor,$other);
    $db->beginTransaction();
    try {
        // A consistent lock order also serializes each account's friendship limit.
        $q=$db->prepare('SELECT id,email_verified FROM accounts WHERE id IN (?,?) ORDER BY id'.ofp_owned_server_lock($db));$q->execute([$lo,$hi]);$accounts=$q->fetchAll(PDO::FETCH_ASSOC);
        if (count($accounts)!==2 || !ofp_account_active($accounts[0]) || !ofp_account_active($accounts[1])) throw new InvalidArgumentException('Both cloud accounts must be active.');
        $q=$db->prepare('SELECT * FROM account_friends WHERE lo_id=? AND hi_id=?');$q->execute([$lo,$hi]);$existing=$q->fetch(PDO::FETCH_ASSOC);
        if ($action==='unblock') {
            $db->prepare('DELETE FROM account_blocks WHERE account_id=? AND blocked_id=?')->execute([$actor,$other]);
        } elseif ($action==='block') {
            $q=$db->prepare('SELECT 1 FROM account_blocks WHERE account_id=? AND blocked_id=?');$q->execute([$actor,$other]);
            if (!$q->fetchColumn()) {
                $q=$db->prepare('SELECT COUNT(*) FROM account_blocks WHERE account_id=?');$q->execute([$actor]);
                if ((int)$q->fetchColumn()>=32) throw new InvalidArgumentException('You can block up to 32 cloud accounts.');
                $db->prepare('INSERT INTO account_blocks VALUES(?,?,?)')->execute([$actor,$other,time()]);
            }
            $db->prepare('DELETE FROM account_friends WHERE lo_id=? AND hi_id=?')->execute([$lo,$hi]);
            $db->prepare('DELETE FROM account_invites WHERE (sender_id=? AND recipient_id=?) OR (sender_id=? AND recipient_id=?)')->execute([$lo,$hi,$hi,$lo]);
        } elseif ($action==='remove') {
            $db->prepare('DELETE FROM account_friends WHERE lo_id=? AND hi_id=?')->execute([$lo,$hi]);
            $db->prepare('DELETE FROM account_invites WHERE (sender_id=? AND recipient_id=?) OR (sender_id=? AND recipient_id=?)')->execute([$lo,$hi,$hi,$lo]);
        } elseif (ofp_social_blocked($db,$actor,$other)) {
            throw new InvalidArgumentException('That friend request is unavailable.');
        } elseif ($action==='accept') {
            if (!$existing || $existing['accepted'] || $existing['requester']===$actor) throw new InvalidArgumentException('That incoming friend request is unavailable.');
            foreach ([$lo,$hi] as $id) if (count(ofp_social_friends($db,$id))>=OFP_CLOUD_FRIENDS_MAX) throw new InvalidArgumentException('A cloud account can have up to 24 friends.');
            $db->prepare('UPDATE account_friends SET accepted=1 WHERE lo_id=? AND hi_id=?')->execute([$lo,$hi]);
        } elseif (!$existing) {
            foreach ([$lo,$hi] as $id) {
                if (count(ofp_social_requests($db,$id))>=24) throw new InvalidArgumentException('Too many pending friend requests. Cancel or decline a request first.');
                if (count(ofp_social_friends($db,$id))>=OFP_CLOUD_FRIENDS_MAX) throw new InvalidArgumentException('A cloud account can have up to 24 friends.');
            }
            $db->prepare('INSERT INTO account_friends VALUES(?,?,?,?,?)')->execute([$lo,$hi,$actor,0,time()]);
        } elseif (!$existing['accepted'] && $existing['requester']!==$actor) throw new InvalidArgumentException('Accept the incoming friend request first.');
        $db->commit();
    } catch (Throwable $e) {$db->rollBack();throw $e;}
}
function ofp_social_invite(PDO $db,string $actor,string $username,string $server,string $kind): void {
    if (!in_array($kind,['join','watch'],true)) throw new InvalidArgumentException('Choose join or watch.');
    $db->beginTransaction();
    try {
        $q=$db->prepare('SELECT id,email_verified FROM accounts WHERE username_key=?'.ofp_owned_server_lock($db));$q->execute([strtolower(trim($username))]);$target=$q->fetch(PDO::FETCH_ASSOC);
        if (!$target || !ofp_account_active($target) || (!ofp_social_are_friends($db,$actor,$target['id']) || ofp_social_blocked($db,$actor,$target['id']))) throw new InvalidArgumentException('Invitations are available only between accepted cloud friends.');
        $filter='(s.cloud_server=? OR o.runtime_id=?)';$parameters=[$server,$server];
        if (!preg_match('/\A[a-f0-9]{32}\z/D',$server)) {
            if(!preg_match('/\A([A-Za-z0-9.:-]+):([0-9]{1,5})\z/D',$server,$parts))throw new InvalidArgumentException('Choose an online public server in the browser.');
            $filter='s.host=? AND s.port=?';$parameters=[$parts[1],(int)$parts[2]];
        }
        $q=$db->prepare('SELECT s.cloud_server,s.watching FROM servers s JOIN owned_servers o ON o.id=s.cloud_server WHERE '.$filter.' AND s.hidden=0 AND s.last_seen>=? AND o.token_hash IS NOT NULL');$q->execute([...$parameters,time()-ofp_config()['expire_after']]);$listed=$q->fetch(PDO::FETCH_ASSOC);
        if (!$listed || ($kind==='watch' && $listed['watching']==='off')) throw new InvalidArgumentException('That public server is offline or watching is unavailable.');
        $server=$listed['cloud_server'];
        $db->prepare('DELETE FROM account_invites WHERE expires<=? OR (sender_id=? AND recipient_id=? AND server_id=?)')->execute([time(),$actor,$target['id'],$server]);
        $q=$db->prepare('SELECT COUNT(*) FROM account_invites WHERE recipient_id=?');$q->execute([$target['id']]);
        if ((int)$q->fetchColumn()>=12) throw new InvalidArgumentException('That friend has too many pending invitations.');
        $db->prepare('INSERT INTO account_invites VALUES(?,?,?,?,?,?,?)')->execute([bin2hex(random_bytes(16)),$actor,$target['id'],$server,$kind,time(),time()+900]);
        $db->commit();
    } catch (Throwable $e) {$db->rollBack();throw $e;}
}
function ofp_social_invites(PDO $db,string $account): array {
    $q=$db->prepare('SELECT i.id,i.sender_id,i.server_id,i.kind,i.expires,a.username AS sender,s.host,s.port,s.name,s.password FROM account_invites i JOIN accounts a ON a.id=i.sender_id JOIN owned_servers o ON o.id=i.server_id JOIN servers s ON s.cloud_server=i.server_id WHERE i.recipient_id=? AND i.expires>? AND s.last_seen>=? AND s.hidden=0 AND o.token_hash IS NOT NULL ORDER BY i.created DESC LIMIT 12');
    $q->execute([$account,time(),time()-ofp_config()['expire_after']]);$rows=$q->fetchAll(PDO::FETCH_ASSOC);
    return array_values(array_filter($rows,fn($i)=>ofp_social_are_friends($db,$account,$i['sender_id'])&&!ofp_social_blocked($db,$account,$i['sender_id'])));
}
function ofp_social_dismiss(PDO $db,string $id,string $actor): void {
    $db->prepare('DELETE FROM account_invites WHERE id=? AND recipient_id=?')->execute([$id,$actor]);
}
function ofp_social_friend_fields(PDO $db,string $id): array {
    $friends=ofp_social_friends($db,$id);$out=['friends'=>count($friends)];
    foreach ($friends as $n=>$f) $out['friend'.$n]=$f['username'];return $out;
}
function ofp_social_fields(PDO $db,string $id,bool $extended=false): array {
    $out=ofp_social_friend_fields($db,$id);$requests=ofp_social_requests($db,$id);$out['requests']=count($requests);
    foreach ($requests as $n=>$f) {$out['request'.$n]=$f['username'];$out['incoming'.$n]=(int)($f['requester']!==$id);}
    $invites=ofp_social_invites($db,$id);$out['invites']=count($invites);
    foreach ($invites as $n=>$i) foreach (['id'=>'invite','sender'=>'sender','host'=>'host','port'=>'port','name'=>'server_name','password'=>'password','kind'=>'kind','server_id'=>'server','expires'=>'expires'] as $key=>$field) $out[$field.$n]=$i[$key];
    if ($extended) {$blocked=ofp_social_blocks($db,$id);$out['blocked']=count($blocked);foreach ($blocked as $n=>$name) $out['blocked'.$n]=$name;}
    return $out;
}
