<?php
// SPDX-License-Identifier: MIT
// Deliberately exceeds PHP's memory limit in stored replay bytes; never uses site config.
$dsn=getenv('OFP_ACCOUNT_TEST_DSN')?:'';
if(!preg_match('/\Amysql:.*dbname=openfp_account_test(?:;|\z)/D',$dsn))exit(77);
$fixture=sys_get_temp_dir().'/ofp-erasure-'.bin2hex(random_bytes(8));mkdir($fixture,0700);mkdir($fixture.'/inc',0700);
$config=['db'=>['dsn'=>$dsn,'user'=>'root','password'=>'','create_tables'=>true],'accounts'=>['require_email_verification'=>false],'ladders'=>[['slug'=>'fixture','teams'=>['Iron Guard'=>['EraseMe']]]]];
file_put_contents($fixture.'/config.inc.php','<?php return '.var_export($config,true).';');
foreach(glob(__DIR__.'/../public-website/inc/*.php') as $file)copy($file,$fixture.'/inc/'.basename($file));
require $fixture.'/inc/accounts.php';require $fixture.'/inc/reset-plan.php';
function ck($condition,$why){if(!$condition)throw new RuntimeException($why);}
try{
 $db=ofp_db();ofp_reset_data($db);$id=ofp_account_register($db,'EraseMe','erase@example.invalid','fixture-password-123');$session=ofp_account_session($db,$id);
 $players=json_encode([['name'=>'EraseMe','account_id'=>$id,'won'=>1,'score'=>30,'kills'=>2]]);
 $head="OFPREPLAY 1\nplayer=0 cls=1 team=0 steer=0 bot=0 name=EraseMe\nticks\n";
 // 80 x 1.6 MB: the request must not fetchAll() these BLOBs, even under 32 MB.
 for($i=0;$i<80;$i++){
   $db->prepare('INSERT INTO matches(host,port,ended,players) VALUES(?,?,?,?)')->execute(['fixture.invalid',29870,time(),$players]);$mid=(int)$db->lastInsertId();
   $db->prepare("INSERT INTO replays(match_id,replay) VALUES(?,CONCAT(?,REPEAT('30 0000\n',200000),'end\n'))")->execute([$mid,$head]);
 }
 ck((int)$db->query('SELECT SUM(OCTET_LENGTH(replay)) FROM replays')->fetchColumn()>100000000,'large fixture');
 ck(!ofp_account_delete($db,$id,'fixture-password-123',1),'deletion checkpoints after one row');
 ck(!ofp_account_from_token($db,$session)&&!ofp_account_login($db,'EraseMe','fixture-password-123'),'credentials revoked before history scan');
 ck(ofp_erasure_status($db,$id)['scanned']===1,'bounded first request');
 try{ofp_account_register($db,'EraseMe','other@example.invalid','fixture-password-123');throw new RuntimeException('name reused before scrub');}catch(InvalidArgumentException $e){}
 // Simulate a deployment interruption. The failing row must not advance its checkpoint.
 $before=ofp_erasure_status($db,$id);$db->exec('RENAME TABLE matches TO matches_interrupted');
 try{ofp_erasure_run($db,1,1,$id);throw new RuntimeException('missing table should fail');}catch(PDOException $e){}
 finally{$db->exec('RENAME TABLE matches_interrupted TO matches');}
 ck(ofp_erasure_status($db,$id)===$before,'checkpoint survives failed transaction');
 $loops=0;while(ofp_erasure_status($db,$id)!==null){ofp_erasure_run($db,3,1,$id);ck(++$loops<100,'resumable progress');}
 ck(!(int)$db->query('SELECT COUNT(*) FROM account_erasures')->fetchColumn(),'private erasure lookup removed after completion');
 $q=$db->query('SELECT LEFT(replay,128),RIGHT(replay,20) FROM replays');while($r=$q->fetch(PDO::FETCH_NUM)){ck(str_contains($r[0],'name=DELETED_PLAYER')&&!str_contains($r[0],'EraseMe'),'all replay identities scrubbed');ck(str_ends_with($r[1],"end\n"),'input tail retained');}
 $p=json_decode($db->query('SELECT players FROM matches LIMIT 1')->fetchColumn(),true)[0];ck($p['name']==='Deleted player'&&$p['won']===1&&$p['kills']===2&&$p['score']===30&&$p['ladder_teams']===['fixture'=>'Iron Guard'],'team results retained');
 ck(memory_get_peak_usage(true)<32*1024*1024,'bounded PHP memory');
 $new=ofp_account_register($db,'EraseMe','other@example.invalid','fixture-password-123');ofp_forget('EraseMe');ck(!ofp_account_login($db,'EraseMe','fixture-password-123'),'admin erasure also revokes access');
 ofp_reset_data($db);ck(!(int)$db->query('SELECT COUNT(*) FROM account_erasures')->fetchColumn(),'full reset clears pending jobs');
 echo 'Account erasure: 128 MB history under 32 MB PHP, bounded rows, failed-transaction resume, revoked credentials, name reservation and anonymous team results passed; peak=',memory_get_peak_usage(true)," bytes\n";
}finally{foreach(glob($fixture.'/inc/*') as $file)unlink($file);rmdir($fixture.'/inc');unlink($fixture.'/config.inc.php');rmdir($fixture);}
