<?php
// SPDX-License-Identifier: MIT
require_once __DIR__.'/accounts.php';
class OfpLibraryConflict extends InvalidArgumentException {}
function ofp_library_service(string $service): string {
    $u=parse_url($service);
    if(strlen($service)>256||preg_match('/[\x00-\x20\x7f]/',$service)||!$u||!in_array($u['scheme']??'',['http','https'],true)||empty($u['host'])||isset($u['user'])||isset($u['pass'])||isset($u['query'])||isset($u['fragment']))throw new InvalidArgumentException('Choose a valid gallery service URL.');
    return rtrim($service,'/').'/';
}
function ofp_library_list(PDO $db,string $owner,string $service): array {
    $service=ofp_library_service($service);
    $q=$db->prepare('SELECT map_id FROM account_map_favorites WHERE account_id=? AND service=? ORDER BY map_id');$q->execute([$owner,$service]);$favorites=array_map('intval',$q->fetchAll(PDO::FETCH_COLUMN));
    $q=$db->prepare('SELECT id,name,revision,updated,OCTET_LENGTH(text) AS bytes FROM account_map_drafts WHERE account_id=? ORDER BY updated DESC,id LIMIT 20');$q->execute([$owner]);
    return ['favorites'=>$favorites,'drafts'=>$q->fetchAll(PDO::FETCH_ASSOC)];
}
function ofp_library_lock(PDO $db,string $owner): void {
    $q=$db->prepare('SELECT id,email_verified FROM accounts WHERE id=? FOR UPDATE');$q->execute([$owner]);$a=$q->fetch(PDO::FETCH_ASSOC);
    if(!$a||!ofp_account_active($a))throw new InvalidArgumentException('Sign in with an active cloud account.');
}
function ofp_library_favorite(PDO $db,string $owner,string $service,int $map,bool $favorite): void {
    $service=ofp_library_service($service);if($map<1||$map>2147483647)throw new InvalidArgumentException('Invalid map ID.');
    $db->beginTransaction();try{ofp_library_lock($db,$owner);
        $q=$db->prepare('SELECT 1 FROM account_map_favorites WHERE account_id=? AND service=? AND map_id=?');$q->execute([$owner,$service,$map]);$exists=(bool)$q->fetchColumn();
        if(!$favorite)$db->prepare('DELETE FROM account_map_favorites WHERE account_id=? AND service=? AND map_id=?')->execute([$owner,$service,$map]);
        elseif(!$exists){$q=$db->prepare('SELECT COUNT(*) FROM account_map_favorites WHERE account_id=?');$q->execute([$owner]);if((int)$q->fetchColumn()>=64)throw new InvalidArgumentException('Your map library holds 64 favorites. Remove one first.');
            $db->prepare('INSERT INTO account_map_favorites(account_id,service,map_id) VALUES(?,?,?)')->execute([$owner,$service,$map]);}
        $db->commit();
    }catch(Throwable $e){if($db->inTransaction())$db->rollBack();throw $e;}
}
function ofp_library_id(string $id): void {if(!preg_match('/\A[0-9a-f]{32}\z/D',$id))throw new InvalidArgumentException('Invalid private draft ID.');}
function ofp_library_get(PDO $db,string $owner,string $id): array {
    ofp_library_id($id);$q=$db->prepare('SELECT id,name,text,revision,updated FROM account_map_drafts WHERE account_id=? AND id=?');$q->execute([$owner,$id]);$d=$q->fetch(PDO::FETCH_ASSOC);
    if(!$d)throw new InvalidArgumentException('This private draft is unavailable.');return $d;
}
function ofp_library_save(PDO $db,string $owner,string $id,int $expected,string $text): array {
    if($expected<0||$expected>=2147483647)throw new InvalidArgumentException('Invalid private draft revision.');
    ofp_library_id($id);$text=str_replace("\r",'',$text);
    // Backups may be unfinished and fail gameplay validation; never publish them.
    if(strlen($text)>200000||!str_starts_with($text,"OFPMAP 1\n")||!str_contains($text,"\ntiles\n")||str_contains($text,"\0"))throw new InvalidArgumentException('Choose an OFPMAP draft, at most 200 KB.');
    $name=ofp_map_details($text)['name']?:'Untitled draft';$name=ofp_clean($name,64);
    $db->beginTransaction();try{ofp_library_lock($db,$owner);
        $q=$db->prepare('SELECT account_id,text,revision FROM account_map_drafts WHERE id=? FOR UPDATE');$q->execute([$id]);$old=$q->fetch(PDO::FETCH_ASSOC);
        if($old&&$old['account_id']!==$owner)throw new InvalidArgumentException('This private draft is unavailable.');
        // A retry after a lost reply is safe, without creating duplicate backups.
        if($old&&hash_equals(hash('sha256',$old['text']),hash('sha256',$text))){$db->commit();return ['id'=>$id,'revision'=>(int)$old['revision']];}
        if(($old?(int)$old['revision']:0)!==$expected)throw new OfpLibraryConflict('This draft changed on another client. Restore it or save a new backup.');
        $revision=$expected+1;
        if(!$old){$q=$db->prepare('SELECT COUNT(*) FROM account_map_drafts WHERE account_id=?');$q->execute([$owner]);if((int)$q->fetchColumn()>=20)throw new InvalidArgumentException('Your library holds 20 private drafts. Remove one first.');
            $db->prepare('INSERT INTO account_map_drafts(id,account_id,name,text,revision,updated) VALUES(?,?,?,?,?,?)')->execute([$id,$owner,$name,$text,$revision,time()]);
        }else $db->prepare('UPDATE account_map_drafts SET text=?,name=?,revision=?,updated=? WHERE id=? AND account_id=?')->execute([$text,$name,$revision,time(),$id,$owner]);
        $db->commit();return ['id'=>$id,'revision'=>$revision];
    }catch(Throwable $e){if($db->inTransaction())$db->rollBack();throw $e;}
}
function ofp_library_delete(PDO $db,string $owner,string $id,int $expected): void {
    ofp_library_id($id);$db->beginTransaction();try{ofp_library_lock($db,$owner);$old=ofp_library_get($db,$owner,$id);
        if((int)$old['revision']!==$expected)throw new OfpLibraryConflict('This draft changed. Reload before removing it.');
        $db->prepare('DELETE FROM account_map_drafts WHERE account_id=? AND id=?')->execute([$owner,$id]);$db->commit();
    }catch(Throwable $e){if($db->inTransaction())$db->rollBack();throw $e;}
}
// Native clients use bounded key/value responses; draft bodies are fetched separately.
function ofp_library_fields(array $library): array {
    $out=['favorites'=>implode(',',$library['favorites']),'draft_count'=>count($library['drafts'])];
    foreach($library['drafts'] as $i=>$d)foreach(['id','name','revision','updated','bytes'] as $key)$out['draft_'.$i.'_'.$key]=$d[$key];return $out;
}
