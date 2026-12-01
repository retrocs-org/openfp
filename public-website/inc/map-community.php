<?php
// SPDX-License-Identifier: MIT
require_once __DIR__.'/accounts.php';
class OfpMapConflict extends InvalidArgumentException {}
function ofp_map_tool(string $text,string $action): string {
    $tool=ofp_settings()['site']['ofp_match']??'';
    if(!is_string($tool)||!is_executable($tool)||!function_exists('proc_open'))throw new RuntimeException('Map validation is unavailable. Please try later.');
    $file=tempnam(sys_get_temp_dir(),'ofp-map-');if($file===false)throw new RuntimeException('Cannot validate the map.');
    $process=null;
    try{
        if(file_put_contents($file,$text)!==strlen($text))throw new RuntimeException('Cannot validate the map.');
        $process=proc_open([$tool,$action,$file],[0=>['pipe','r'],1=>['pipe','w'],2=>['pipe','w']],$pipes);
        if(!is_resource($process))throw new RuntimeException('Cannot start map validation.');
        fclose($pipes[0]);stream_set_blocking($pipes[1],false);stream_set_blocking($pipes[2],false);$out='';$err='';$until=microtime(true)+8;
        do{
            $out.=stream_get_contents($pipes[1]);$err.=stream_get_contents($pipes[2]);$status=proc_get_status($process);
            if(strlen($out)+strlen($err)>600000||microtime(true)>$until){proc_terminate($process,9);throw new RuntimeException('Map validation exceeded its limit.');}
            if($status['running'])usleep(1000);
        }while($status['running']);
        $out.=stream_get_contents($pipes[1]);fclose($pipes[1]);fclose($pipes[2]);proc_close($process);$process=null;
        if($status['exitcode']!==0)throw new InvalidArgumentException('The game cannot play this map. Fix its validation errors in the editor.');
        return $out;
    }finally{if(is_resource($process))proc_close($process);unlink($file);}
}
function ofp_map_publish(PDO $db,string $owner,string $text,int $series=0,int $expected=0,string $note=''): array {
    $text=str_replace("\r",'',$text);
    if(strlen($text)>200000||str_contains($text,"\0")||!str_starts_with($text,"OFPMAP 1\n")||!str_contains($text,"\ntiles\n")||substr_count($text,"\n")>2000)throw new InvalidArgumentException('Choose a valid .ofpmap file, at most 200 KB.');
    if(!ofp_account_rate($db,'map-publish:'.$owner,10,86400))throw new InvalidArgumentException('Ten map revisions a day, please.');
    if(trim(ofp_map_tool($text,'check-map'))!=='map ok')throw new RuntimeException('Unexpected validator response.');
    $analysis=json_decode(ofp_map_tool($text,'fairness'),true,512,JSON_THROW_ON_ERROR);
    // Store useful warnings/route metrics, not a second full terrain copy.
    $analysis=array_intersect_key($analysis,array_flip(['width','height','arena','objectives','issues']));
    $db->beginTransaction();
    try{
        $q=$db->prepare('SELECT id,username,email_verified FROM accounts WHERE id=? FOR UPDATE');$q->execute([$owner]);$account=$q->fetch(PDO::FETCH_ASSOC);
        if(!$account||!ofp_account_active($account))throw new InvalidArgumentException('Sign in with an active cloud account.');
        // Verified identity is used for the publication; arbitrary author/contact
        // strings are not copied into the new owned revision.
        $text=preg_replace('/^(author|contact)=[^\n]*\n?/m','',$text);
        $text=preg_replace('/\AOFPMAP 1\n/','OFPMAP 1' . "\nauthor=".$account['username']."\n",$text,1);
        $revision=1;
        if($series){
            $q=$db->prepare('SELECT s.*,g.hidden FROM map_series s JOIN gallery g ON g.id=s.latest_id WHERE s.id=? FOR UPDATE');$q->execute([$series]);$current=$q->fetch(PDO::FETCH_ASSOC);
            if(!$current||$current['hidden']||$current['owner_id']!==$owner)throw new InvalidArgumentException('Only the creator can update this map.');
            if((int)$current['latest_id']!==$expected){
                $q=$db->prepare('SELECT v.revision,g.hash FROM map_versions v JOIN gallery g ON g.id=v.map_id WHERE v.map_id=?');$q->execute([$current['latest_id']]);$latest=$q->fetch(PDO::FETCH_ASSOC);
                if($latest&&hash_equals($latest['hash'],sha1($text))){$db->commit();return ['id'=>(int)$current['latest_id'],'series'=>$series,'revision'=>(int)$latest['revision']];}
                throw new OfpMapConflict('This map changed in another window. Reload before publishing.');
            }
            $q=$db->prepare('SELECT MAX(revision) FROM map_versions WHERE series_id=?');$q->execute([$series]);$revision=(int)$q->fetchColumn()+1;
        }
        $details=ofp_map_details($text);$world=isset(OFP_MAP_WORLDS[$details['biome']])?$details['biome']:'classic';
        $q=$db->prepare('SELECT g.id,v.series_id,v.revision,s.owner_id FROM gallery g LEFT JOIN map_versions v ON v.map_id=g.id LEFT JOIN map_series s ON s.id=v.series_id WHERE g.hash=? AND g.hidden=0');$q->execute([sha1($text)]);
        if($existing=$q->fetch(PDO::FETCH_ASSOC)){
            if($existing['owner_id']===$owner&&(!$series||(int)$existing['series_id']===$series)){$db->commit();return ['id'=>(int)$existing['id'],'series'=>(int)$existing['series_id'],'revision'=>(int)$existing['revision']];}
            throw new InvalidArgumentException('This exact map is already published.');
        }
        $q=$db->prepare('SELECT id FROM gallery WHERE hash=?');$q->execute([sha1($text)]);if($q->fetchColumn())throw new InvalidArgumentException('This exact map is unavailable.');
        $db->prepare('INSERT INTO gallery(name,author,world,time,hash,text,size,uploaded,ip) VALUES(?,?,?,?,?,?,?,?,?)')->execute([$details['name']?:'Untitled',$account['username'],$world,$details['time']?:'day',sha1($text),$text,strlen($text),time(),'']);
        $id=(int)$db->lastInsertId();ofp_gallery_index($db,$id);
        if(!$series){$db->prepare('INSERT INTO map_series(owner_id,latest_id,created) VALUES(?,?,?)')->execute([$owner,$id,time()]);$series=(int)$db->lastInsertId();}
        else $db->prepare('UPDATE map_series SET latest_id=? WHERE id=?')->execute([$id,$series]);
        $db->prepare('INSERT INTO map_versions(map_id,series_id,revision,note,analysis) VALUES(?,?,?,?,?)')->execute([$id,$series,$revision,ofp_clean($note,240),json_encode($analysis)]);
        $db->commit();return ['id'=>$id,'series'=>$series,'revision'=>$revision];
    }catch(Throwable $e){if($db->inTransaction())$db->rollBack();throw $e;}
}
function ofp_map_browser_account(PDO $db): ?array {
    if(!ofp_account_https()||!ofp_account_config()['enabled'])return null;
    session_name('ofp_account');session_set_cookie_params(['secure'=>true,'httponly'=>true,'samesite'=>'Lax','path'=>'/account/']);ini_set('session.use_strict_mode','1');session_start();
    $id=$_SESSION['account']??'';if(!is_string($id))return null;
    $q=$db->prepare('SELECT * FROM accounts WHERE id=?');$q->execute([$id]);$account=$q->fetch(PDO::FETCH_ASSOC);$tracked=ofp_account_from_token($db,$_SESSION['account_token']??'');
    if(!$account||!$tracked||$tracked['id']!==$id||!ofp_account_active($account)||!hash_equals(hash('sha256',$account['password_hash']),$_SESSION['password_version']??''))return null;
    if(empty($_SESSION['csrf']))$_SESSION['csrf']=bin2hex(random_bytes(32));return $account;
}
