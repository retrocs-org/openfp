<?php
// SPDX-License-Identifier: MIT
// Identity removal is immediate; public-history anonymization checkpoints one row
// per transaction. Only this private queue temporarily retains the lookup fields.
const OFP_ERASURE_PHASES=['matches','replays','daily','daily_queue','gallery','live','servers'];
function ofp_erasure_enqueue(PDO $db,array $a): void {
    if(!$db->inTransaction())throw new LogicException('Erasure initialization requires an account lock.');
    $id=$a['id'];$name=$a['username'];$teams=[];
    foreach(ofp_ladders() as $ladder)foreach($ladder['teams']??[] as $team=>$members)foreach($members as $member)if(!strcasecmp($member,$name))$teams[$ladder['slug']]=$team;
    $db->prepare("INSERT INTO account_erasures(account_id,username_key,payload,phase,cursor_id,cursor_host,cursor_port,scanned,created,updated) VALUES(?,?,?,0,0,'',0,0,?,?)")->execute([$id,strtolower($name),json_encode(['name'=>$name,'email'=>$a['email'],'teams'=>$teams],JSON_THROW_ON_ERROR),time(),time()]);
    $db->prepare('INSERT INTO deleted_accounts(id,ladder_teams) VALUES(?,?)')->execute([$id,json_encode($teams)]);
    $db->prepare("UPDATE map_versions v JOIN map_series s ON s.id=v.series_id SET v.note='' WHERE s.owner_id=?")->execute([$id]);
    $db->prepare('UPDATE map_series SET owner_id=NULL WHERE owner_id=?')->execute([$id]);
    $db->prepare('DELETE FROM leaders WHERE LOWER(name)=?')->execute([strtolower($name)]);
    $db->prepare('DELETE FROM live WHERE EXISTS (SELECT 1 FROM servers s JOIN owned_servers o ON o.id=s.cloud_server WHERE s.host=live.host AND s.port=live.port AND o.owner_id=?)')->execute([$id]);
    $db->prepare('DELETE FROM servers WHERE cloud_server IN (SELECT id FROM owned_servers WHERE owner_id=?)')->execute([$id]);
    foreach(['owned_server_admins','owned_server_events','owned_server_restrictions'] as $table)$db->prepare("DELETE FROM $table WHERE server_id IN (SELECT id FROM owned_servers WHERE owner_id=?)")->execute([$id]);
    foreach(['owned_server_pairings','owned_server_setups','owned_servers'] as $table)$db->prepare("DELETE FROM $table WHERE owner_id=?")->execute([$id]);
    $db->prepare('UPDATE owned_servers SET transfer_to=NULL,transfer_expires=0 WHERE transfer_to=?')->execute([$id]);
    $db->prepare("UPDATE owned_server_events SET reason='' WHERE actor_id=? OR target_id=?")->execute([$id,$id]);
    foreach(['owned_server_admins','owned_server_restrictions'] as $table)$db->prepare("DELETE FROM $table WHERE account_id=?")->execute([$id]);
    $db->prepare("UPDATE owned_server_restrictions SET reason='' WHERE actor_id=?")->execute([$id]);
    foreach(['account_invites'=>['sender_id','recipient_id'],'account_friends'=>['lo_id','hi_id'],'account_blocks'=>['account_id','blocked_id']] as $table=>$fields)$db->prepare("DELETE FROM $table WHERE {$fields[0]}=? OR {$fields[1]}=?")->execute([$id,$id]);
    foreach(['account_map_favorites','account_map_drafts','account_career','account_client_preferences','account_preferences','account_sessions','account_tickets','account_resets','account_devices','account_verifications','account_email_changes'] as $table)$db->prepare("DELETE FROM $table WHERE account_id=?")->execute([$id]);
    $db->prepare('DELETE FROM account_limits WHERE bucket=?')->execute([hash('sha256','username:'.strtolower($name))]);
    $db->prepare('DELETE FROM accounts WHERE id=?')->execute([$id]);
}
function ofp_erasure_status(PDO $db,string $id): ?array {
    $q=$db->prepare('SELECT phase,scanned,updated FROM account_erasures WHERE account_id=?');$q->execute([$id]);$r=$q->fetch(PDO::FETCH_ASSOC);if(!$r)return null;
    return ['phase'=>OFP_ERASURE_PHASES[(int)$r['phase']]??'finishing','scanned'=>(int)$r['scanned'],'updated'=>(int)$r['updated']];
}
function ofp_erasure_row(PDO $db,array $job,string $table): ?array {
    // Names and embedded maps precede the input stream. Fetch a bounded prefix;
    // preserve the remaining BLOB inside MariaDB, without loading it into PHP.
    $columns=in_array($table,['replays','live','daily','daily_queue'],true)?($table==='live'?'host,port':($table==='replays'?'match_id':'id,name')).",LEFT(replay,1100000) AS replay":'*';
    if(in_array($table,['live','servers'],true)){
        $q=$db->prepare("SELECT $columns FROM $table WHERE host>? OR (host=? AND port>?) ORDER BY host,port LIMIT 1 FOR UPDATE");$q->execute([$job['cursor_host'],$job['cursor_host'],$job['cursor_port']]);
    }else{$key=$table==='replays'?'match_id':'id';$q=$db->prepare("SELECT $columns FROM $table WHERE $key>? ORDER BY $key LIMIT 1 FOR UPDATE");$q->execute([$job['cursor_id']]);}
    return $q->fetch(PDO::FETCH_ASSOC)?:null;
}
function ofp_erasure_apply(PDO $db,string $table,array $r,array $job,array $identity): void {
    $name=$identity['name'];$email=$identity['email'];$id=$job['account_id'];
    if($table==='matches'){
        $players=json_decode($r['players']?:'[]',true)?:[];$changed=false;
        foreach($players as &$p)if(($p['account_id']??'')===$id||(!isset($p['account_id'])&&!strcasecmp($p['name']??'',$name))){$p['ladder_teams']=$identity['teams'];$p['name']='Deleted player';$p['deleted']=1;$p['account_id']=$id;$changed=true;}unset($p);
        if($changed)$db->prepare('UPDATE matches SET players=? WHERE id=?')->execute([json_encode($players),$r['id']]);
    }elseif(in_array($table,['replays','live','daily','daily_queue'],true)){
        if(($table==='daily'||$table==='daily_queue')&&!strcasecmp($r['name'],$name)){$db->prepare("DELETE FROM $table WHERE id=?")->execute([$r['id']]);return;}
        $prefix=is_resource($r['replay'])?stream_get_contents($r['replay']):(string)$r['replay'];$text=ofp_replay_map(ofp_replay_forget_name($prefix,$name),fn($map)=>ofp_map_forget_author($map,$name,$email));
        if($text===$prefix)return;
        if($table==='live')$db->prepare('UPDATE live SET replay=CONCAT(?,SUBSTRING(replay,?)) WHERE host=? AND port=?')->execute([$text,strlen($prefix)+1,$r['host'],$r['port']]);
        else{$key=$table==='replays'?'match_id':'id';$db->prepare("UPDATE $table SET replay=CONCAT(?,SUBSTRING(replay,?)) WHERE $key=?")->execute([$text,strlen($prefix)+1,$r[$key]]);}
    }elseif($table==='gallery'){
        $text=ofp_map_forget_author($r['text'],$name,$email);if(strcasecmp($r['author']??'',$name)&&$text===$r['text'])return;
        $text=preg_replace('/^(author|contact)=[^\r\n]*/m','$1=',$text);$hash=sha1($text);
        $q=$db->prepare('SELECT id FROM gallery WHERE hash=? AND id<>?');$q->execute([$hash,$r['id']]);
        if($q->fetchColumn()){
            $q=$db->prepare('SELECT series_id FROM map_versions WHERE map_id=?');$q->execute([$r['id']]);$series=$q->fetchColumn();
            $db->prepare('DELETE FROM map_versions WHERE map_id=?')->execute([$r['id']]);$db->prepare('DELETE FROM gallery WHERE id=?')->execute([$r['id']]);
            if($series){$q=$db->prepare('SELECT v.map_id FROM map_versions v JOIN gallery g ON g.id=v.map_id WHERE v.series_id=? ORDER BY v.revision DESC LIMIT 1');$q->execute([$series]);$latest=$q->fetchColumn();if($latest)$db->prepare('UPDATE map_series SET latest_id=? WHERE id=?')->execute([$latest,$series]);else $db->prepare('DELETE FROM map_series WHERE id=?')->execute([$series]);}
        }else $db->prepare("UPDATE gallery SET author='',text=?,hash=?,size=?,ip='' WHERE id=?")->execute([$text,$hash,strlen($text),$r['id']]);
        ofp_gallery_index($db,(int)$r['id']);
    }elseif($table==='servers'){
        $people=array_filter(explode(',',$r['people']??''),fn($n)=>strcasecmp(trim($n),$name));$db->prepare('UPDATE servers SET people=? WHERE host=? AND port=?')->execute([implode(',',$people),$r['host'],$r['port']]);
    }
}
function ofp_erasure_run(PDO $db,int $limit=48,float $seconds=0.25,string $only=''): int {
    if($db->inTransaction())throw new LogicException('Run erasure work outside another transaction.');
    $processed=0;$until=microtime(true)+max(0.001,min(30,$seconds));$limit=max(1,min(10000,$limit));
    while($processed<$limit&&microtime(true)<$until){
        $db->beginTransaction();try{
            $q=$db->prepare('SELECT * FROM account_erasures'.($only!==''?' WHERE account_id=?':'').' ORDER BY created,account_id LIMIT 1 FOR UPDATE');$q->execute($only!==''?[$only]:[]);$job=$q->fetch(PDO::FETCH_ASSOC);if(!$job){$db->commit();break;}
            $phase=(int)$job['phase'];if(!isset(OFP_ERASURE_PHASES[$phase]))throw new RuntimeException('Invalid anonymization checkpoint.');
            $table=OFP_ERASURE_PHASES[$phase];$r=ofp_erasure_row($db,$job,$table);
            if(!$r){if($phase+1===count(OFP_ERASURE_PHASES))$db->prepare('DELETE FROM account_erasures WHERE account_id=?')->execute([$job['account_id']]);else $db->prepare("UPDATE account_erasures SET phase=phase+1,cursor_id=0,cursor_host='',cursor_port=0,updated=? WHERE account_id=?")->execute([time(),$job['account_id']]);}
            else{
                $identity=json_decode($job['payload'],true,512,JSON_THROW_ON_ERROR);ofp_erasure_apply($db,$table,$r,$job,$identity);
                $key=$table==='replays'?'match_id':'id';$db->prepare('UPDATE account_erasures SET cursor_id=?,cursor_host=?,cursor_port=?,scanned=scanned+1,updated=? WHERE account_id=?')->execute([in_array($table,['live','servers'],true)?0:$r[$key],$r['host']??'',$r['port']??0,time(),$job['account_id']]);$processed++;
            }
            $db->commit();
        }catch(Throwable $e){if($db->inTransaction())$db->rollBack();throw $e;}
    }
    return $processed;
}
