<?php
// SPDX-License-Identifier: MIT
// Only ingestion/backfill parses map headers. Catalogue requests use indexed rows.
function ofp_gallery_index(PDO $db,int $id): void {
    $q=$db->prepare('SELECT name,author,world,text FROM gallery WHERE id=?');$q->execute([$id]);$m=$q->fetch(PDO::FETCH_ASSOC);
    $db->prepare('DELETE FROM gallery_modes WHERE map_id=?')->execute([$id]);
    $db->prepare('DELETE FROM gallery_meta WHERE map_id=?')->execute([$id]);
    if(!$m)return;
    $d=ofp_map_details((string)($m['text']??''));
    $db->prepare('INSERT INTO gallery_meta(map_id,header_author,description,contact,search_text) VALUES(?,?,?,?,?)')->execute([$id,empty($m['author'])?'':$d['author'],$d['description'],empty($m['author'])?'':$d['contact'],strtolower($m['name'].' '.$m['author'].' '.(empty($m['author'])?'':$d['author']))]);
    $q=$db->prepare('INSERT INTO gallery_modes(map_id,mode) VALUES(?,?)');foreach(ofp_map_modes($d,(string)($m['world']??'classic')) as $mode)$q->execute([$id,$mode]);
}
function ofp_gallery_backfill(PDO $db): void {
    $after=0;
    do{$q=$db->prepare('SELECT id FROM gallery WHERE id>? ORDER BY id LIMIT 100');$q->execute([$after]);$ids=$q->fetchAll(PDO::FETCH_COLUMN);
       foreach($ids as $id){ofp_gallery_index($db,(int)$id);$after=(int)$id;}
    }while(count($ids)===100);
    $db->exec('DELETE FROM gallery_meta WHERE map_id NOT IN (SELECT id FROM gallery)');
    $db->exec('DELETE FROM gallery_modes WHERE map_id NOT IN (SELECT id FROM gallery)');
}
function ofp_gallery_like(string $text): string {return '%'.strtr(strtolower(substr($text,0,80)),['!'=>'!!','%'=>'!%','_'=>'!_']).'%';}
function ofp_gallery_admin(PDO $db,string $search,int $limit,int $skip): array {
    $q=$db->prepare("SELECT g.id,g.name,g.author,g.uploaded,g.hidden,COALESCE(v.series_id,0) AS series_id,COALESCE(v.revision,0) AS revision FROM gallery g LEFT JOIN map_versions v ON v.map_id=g.id JOIN gallery_meta m ON m.map_id=g.id".($search!==''?" WHERE m.search_text LIKE ? ESCAPE '!'":'').' ORDER BY g.uploaded DESC,g.id DESC LIMIT '.max(1,min(51,$limit)).' OFFSET '.max(0,min(1000000,$skip)));
    $q->execute($search!==''?[ofp_gallery_like($search)]:[]);return $q->fetchAll(PDO::FETCH_ASSOC);
}
function ofp_gallery_moderate(PDO $db,int $id,bool $hide,bool $series): void {
    $db->beginTransaction();try{
        $q=$db->prepare('SELECT id FROM map_series WHERE id=(SELECT series_id FROM map_versions WHERE map_id=?) FOR UPDATE');$q->execute([$id]);$sid=$q->fetchColumn();
        if($series){if(!$sid)throw new InvalidArgumentException('This map has no revision series.');
            $db->prepare('UPDATE gallery SET hidden=(hidden & 1) | ? WHERE id IN (SELECT map_id FROM map_versions WHERE series_id=?)')->execute([$hide?2:0,$sid]);
        }else $db->prepare('UPDATE gallery SET hidden=(hidden & 2) | ? WHERE id=?')->execute([$hide?1:0,$id]);
        $db->commit();
    }catch(Throwable $e){if($db->inTransaction())$db->rollBack();throw $e;}
}
