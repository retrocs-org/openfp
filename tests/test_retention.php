<?php
// SPDX-License-Identifier: MIT
$dsn=getenv('OFP_ACCOUNT_TEST_DSN')?:'';if(!preg_match('/\Amysql:.*dbname=openfp_account_test(?:;|\z)/D',$dsn))exit(77);
$dir=sys_get_temp_dir().'/ofp-retention-'.bin2hex(random_bytes(8));mkdir($dir,0700);mkdir($dir.'/inc',0700);
foreach(glob(__DIR__.'/../public-website/inc/*.php') as $file)copy($file,$dir.'/inc/'.basename($file));
file_put_contents($dir.'/config.inc.php','<?php return '.var_export(['db'=>['dsn'=>$dsn,'user'=>getenv('OFP_ACCOUNT_TEST_USER')?:'root','password'=>'','create_tables'=>true],'accounts'=>['require_email_verification'=>false]],true).';');
require $dir.'/inc/accounts.php';require $dir.'/inc/career.php';require $dir.'/inc/reset-plan.php';
function retention_check($ok,$why){if(!$ok)throw new RuntimeException($why);}
try{
 $db=ofp_db();ofp_reset_data($db);$id=ofp_account_register($db,'Career','career@example.invalid','fixture-password-123');
 $m=['host'=>'quiet.invalid','port'=>29870,'server_name'=>'Quiet','seconds'=>60,'mode'=>'versus','world'=>'desert','map'=>'fixture','winner'=>'camp','players'=>[]];
 $player=['account_id'=>$id,'won'=>1,'kills'=>3,'score'=>900,'contributions'=>['damage'=>40,'shots'=>10,'hits'=>2,'rescued'=>4]];
 $save=function(array $m)use($db,$player,$id){$db->beginTransaction();try{$m['players']=[$player];$mid=ofp_store_match($m,null);$db->prepare('INSERT INTO account_results VALUES(?,?,?,?,?)')->execute([$mid,$id,1,3,900]);ofp_career_add($db,$player);$db->commit();return $mid;}catch(Throwable $e){$db->rollBack();throw $e;}};
 $first=$save($m);$busy=$m;$busy['host']='busy.invalid';
 for($i=0;$i<503;$i++)ofp_store_match($busy,null);
 $second=$save($m);
 retention_check((int)$db->query("SELECT COUNT(*) FROM matches WHERE host='quiet.invalid'")->fetchColumn()===2,'quiet server keeps its own matches across other server IDs');
 retention_check((int)$db->query("SELECT COUNT(*) FROM matches WHERE host='busy.invalid'")->fetchColumn()===500,'busy server retains exactly 500 details');
 $before=ofp_career($db,$id);retention_check($before['played']===2&&$before['damage']===80,'career contributions accumulated');
 $db->prepare('UPDATE matches SET ended=? WHERE id=?')->execute([time()-91*86400,$first]);ofp_store_match($busy,null);
 retention_check(!(int)$db->query('SELECT COUNT(*) FROM account_results WHERE match_id='.$first)->fetchColumn(),'expired detail rows removed');retention_check(ofp_career($db,$id)===$before,'career totals survive pruning');
 // Backfill from retained details is atomic and re-runnable, never invented history.
 ofp_career_backfill($db);$backfill=ofp_career($db,$id);retention_check($backfill['played']===1&&$backfill['damage']===40,'backfill retained history');ofp_career_backfill($db);retention_check(ofp_career($db,$id)===$backfill,'backfill idempotent');
 ofp_account_delete($db,$id,'fixture-password-123');retention_check(ofp_career($db,$id)['played']===0,'career identity removed on account deletion');
 ofp_reset_data($db);retention_check(!(int)$db->query('SELECT COUNT(*) FROM account_career')->fetchColumn(),'full reset removes career totals');
 echo "Retention: independent server limits, age cleanup, persistent totals, backfill and deletion/reset passed\n";
}finally{foreach(glob($dir.'/inc/*') as $file)unlink($file);unlink($dir.'/config.inc.php');rmdir($dir.'/inc');rmdir($dir);}
