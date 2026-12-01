<?php
// SPDX-License-Identifier: MIT
// Explicit SELECT lists are essential: identity keys and credential hashes never
// belong in a data export. Match rows are streamed rather than collected in RAM.
function ofp_account_export(PDO $db,string $id,string $password,bool $download=false): void {
    $mysql=$db->getAttribute(PDO::ATTR_DRIVER_NAME)==='mysql';
    $bufferAttr=$mysql?(defined('Pdo\\Mysql::ATTR_USE_BUFFERED_QUERY')?constant('Pdo\\Mysql::ATTR_USE_BUFFERED_QUERY'):constant('PDO::MYSQL_ATTR_USE_BUFFERED_QUERY')):null;
    $buffered=$mysql?$db->getAttribute($bufferAttr):true;
    $db->beginTransaction();
    try {
        $a=ofp_account_check_password($db,$id,$password);
        $profile=array_intersect_key($a,array_flip(['username','email','created','email_verified']));
        // Per-client preferences contain steering only; keep schema names explicit.
        $q=$db->prepare('SELECT client,steering FROM account_client_preferences WHERE account_id=?');$q->execute([$id]);
        $data=['format'=>'openfp-account-export-v1','generated'=>gmdate('c'),'account'=>$profile,
            'preferences'=>ofp_account_preferences($db,$id),'client_preferences'=>$q->fetchAll(PDO::FETCH_ASSOC),
            'friends'=>array_column(ofp_social_friends($db,$id),'username'),'blocked'=>ofp_social_blocks($db,$id)];
        $maps=$db->prepare('SELECT s.id AS series_id,v.map_id,v.revision,v.note,g.name,g.uploaded FROM map_series s JOIN map_versions v ON v.series_id=s.id JOIN gallery g ON g.id=v.map_id WHERE s.owner_id=? ORDER BY s.id,v.revision');$maps->execute([$id]);$data['maps']=$maps->fetchAll(PDO::FETCH_ASSOC);
        require_once __DIR__.'/map-library.php';
        $q=$db->prepare('SELECT service,map_id FROM account_map_favorites WHERE account_id=?');$q->execute([$id]);$data['map_favorites']=$q->fetchAll(PDO::FETCH_ASSOC);
        $q=$db->prepare('SELECT id,name,text,revision,updated FROM account_map_drafts WHERE account_id=?');$q->execute([$id]);$data['private_drafts']=$q->fetchAll(PDO::FETCH_ASSOC);
        require_once __DIR__.'/career.php';$data['career']=ofp_career($db,$id);
        $data['devices']=array_map(static fn($d)=>array_intersect_key($d,array_flip(['device','created','last_used','expires'])),ofp_account_sessions($db,$id));
        if($download){header('Content-Type: application/json; charset=utf-8');header('Cache-Control: private, no-store');header('Content-Disposition: attachment; filename="openfp-account-'.gmdate('Y-m-d').'.json"');}
        echo substr(json_encode($data,JSON_THROW_ON_ERROR|JSON_UNESCAPED_SLASHES),0,-1),',"matches":[';
        if($mysql)$db->setAttribute($bufferAttr,false);
        $q=$db->prepare('SELECT r.match_id,r.won,r.kills,r.score,m.ended,m.seconds,m.mode,m.world,m.map,m.winner FROM account_results r JOIN matches m ON m.id=r.match_id WHERE r.account_id=? ORDER BY m.ended,m.id');$q->execute([$id]);
        $first=true;while ($row=$q->fetch(PDO::FETCH_ASSOC)) {if (!$first) echo ',';echo json_encode($row,JSON_THROW_ON_ERROR|JSON_UNESCAPED_SLASHES);$first=false;}
        $q->closeCursor();if($mysql)$db->setAttribute($bufferAttr,$buffered);
        echo ']}';$db->commit();
    } catch (Throwable $e) {if($mysql)$db->setAttribute($bufferAttr,$buffered);if ($db->inTransaction()) $db->rollBack();throw $e;}
}
