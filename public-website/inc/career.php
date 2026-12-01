<?php
// SPDX-License-Identifier: MIT
const OFP_CAREER_FIELDS=['played','won','kills','score','measured','damage','shots','hits','flags','checkpoints','objective_seconds','rescued'];
function ofp_career_add(PDO $db,array $player): void {
    if(!empty($player['bot'])||!empty($player['deleted'])||empty($player['account_id']))return;
    $v=array_fill_keys(OFP_CAREER_FIELDS,0);$v['played']=1;
    foreach(['won','kills','score'] as $k)$v[$k]=(int)($player[$k]??0);
    if(is_array($player['contributions']??null)){$v['measured']=1;foreach(array_slice(OFP_CAREER_FIELDS,5) as $k)$v[$k]=max(0,(int)($player['contributions'][$k]??0));}
    $cols=implode(',',OFP_CAREER_FIELDS);$updates=implode(',',array_map(fn($k)=>"$k=$k+VALUES($k)",OFP_CAREER_FIELDS));
    $db->prepare("INSERT INTO account_career(account_id,$cols) VALUES(".implode(',',array_fill(0,count($v)+1,'?')).") ON DUPLICATE KEY UPDATE $updates")->execute([$player['account_id'],...array_values($v)]);
}
function ofp_career(PDO $db,string $id): array {
    $q=$db->prepare('SELECT '.implode(',',OFP_CAREER_FIELDS).' FROM account_career WHERE account_id=?');$q->execute([$id]);
    return array_map('intval',$q->fetch(PDO::FETCH_ASSOC)?:array_fill_keys(OFP_CAREER_FIELDS,0));
}
function ofp_career_backfill(PDO $db,bool $markSchema=false): void {
    $db->beginTransaction();
    try{
        $db->exec('DELETE FROM account_career');
        $after=0;$account='';
        do{
            $q=$db->prepare('SELECT r.*,m.players FROM account_results r JOIN matches m ON m.id=r.match_id JOIN accounts a ON a.id=r.account_id WHERE r.match_id>? OR (r.match_id=? AND r.account_id>?) ORDER BY r.match_id,r.account_id LIMIT 500');$q->execute([$after,$after,$account]);$rows=$q->fetchAll(PDO::FETCH_ASSOC);
            foreach($rows as $r){
                $p=['account_id'=>$r['account_id'],'won'=>$r['won'],'kills'=>$r['kills'],'score'=>$r['score']];
                foreach(json_decode($r['players'],true)?:[] as $old)if(($old['account_id']??'')===$r['account_id']){$p['contributions']=$old['contributions']??null;break;}
                ofp_career_add($db,$p);$after=(int)$r['match_id'];$account=$r['account_id'];
            }
        }while(count($rows)===500);
        // Persist the one-time migration marker with the backfill so an
        // interrupted deployment never rebuilds career totals after pruning.
        if($markSchema)$db->exec("REPLACE INTO ofp_meta(k,v) VALUES('schema_version','27')");
        $db->commit();
    }catch(Throwable $e){if($db->inTransaction())$db->rollBack();throw $e;}
}
