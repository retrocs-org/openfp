<?php
// SPDX-License-Identifier: MIT
$dsn=getenv('OFP_ACCOUNT_TEST_DSN')?:'';
if(!preg_match('/\Amysql:.*dbname=openfp_account_test(?:;|\z)/D',$dsn))exit(77);
$fixture=sys_get_temp_dir().'/ofp-map-owner-'.bin2hex(random_bytes(8));mkdir($fixture,0700);mkdir($fixture.'/inc',0700);
$config=['db'=>['dsn'=>$dsn,'user'=>getenv('OFP_ACCOUNT_TEST_USER')?:'root','password'=>'','create_tables'=>true],'site'=>['ofp_match'=>getenv('OFP_TEST_MATCH')?:''],'accounts'=>['require_email_verification'=>false]];
file_put_contents($fixture.'/config.inc.php','<?php return '.var_export($config,true).';');
foreach(glob(__DIR__.'/../public-website/inc/*.php') as $file)copy($file,$fixture.'/inc/'.basename($file));
require $fixture.'/inc/map-community.php';require $fixture.'/inc/reset-plan.php';
function verify_map($value,$message){if(!$value)throw new RuntimeException($message);}
function reject_map(callable $action){try{$action();}catch(InvalidArgumentException $e){return;}throw new RuntimeException('Expected map rejection');}
try{
 $db=ofp_db();ofp_reset_data($db);$owner=ofp_account_register($db,'Mapper','mapper@example.invalid','fixture-password-123');$other=ofp_account_register($db,'OtherMapper','othermapper@example.invalid','fixture-password-123');
 $text=file_get_contents(__DIR__.'/../data/maps/ctf-two-dunes.ofpmap');$first=ofp_map_publish($db,$owner,$text,0,0,'Initial note');
 $before=$db->query('SELECT text FROM gallery WHERE id='.(int)$first['id'])->fetchColumn();
 verify_map(ofp_map_publish($db,$owner,$before,$first['series'],$first['id'])===$first,'publishing downloaded canonical bytes is idempotent');
 $second=ofp_map_publish($db,$owner,str_replace('name=Two Dunes','name=Two Dunes revised',$text),$first['series'],$first['id'],'Second note');
 verify_map($first['id']!==$second['id']&&$first['series']===$second['series']&&$second['revision']===2,'immutable version IDs and stable series');
 verify_map($db->query('SELECT text FROM gallery WHERE id='.(int)$first['id'])->fetchColumn()===$before,'old map content is untouched by revision');
 reject_map(fn()=>ofp_map_publish($db,$other,$text,$first['series'],$second['id']));
 reject_map(fn()=>ofp_map_publish($db,$owner,$text,$first['series'],$first['id']));
 reject_map(fn()=>ofp_map_publish($db,$owner,'not a map'));
 $maps=ofp_gallery_maps('','',200,$db);verify_map(count($maps)===1&&$maps[0]['id']==$second['id'],'gallery shows latest revision');
 verify_map(count(ofp_gallery_maps('','',200,$db,0,'',[$first['id']]))===1,'saved old version remains addressable');
 $db->prepare('UPDATE gallery SET hidden=1 WHERE id=?')->execute([$second['id']]);reject_map(fn()=>ofp_map_publish($db,$owner,$text,$first['series'],$second['id']));
 $db->prepare('UPDATE gallery SET hidden=0 WHERE id=?')->execute([$second['id']]);
 $health=['format'=>1,'maintenance'=>1,'matches'=>4,'match_oldest'=>60,'match_upload'=>time(),'moderation'=>2,'moderation_oldest'=>30,'cloud_contact'=>time(),'database_errors'=>0];
 verify_map(ofp_server_health(json_encode($health))['matches']===4,'bounded operational health');verify_map(ofp_server_health(json_encode($health+['secret'=>'do not persist']))===$health,'health strips unrecognised private fields');verify_map(ofp_server_health(json_encode(array_merge($health,['maintenance'=>2])))===null,'bad health rejected');
 ofp_account_delete($db,$owner,'fixture-password-123');verify_map($db->query('SELECT owner_id FROM map_series')->fetchColumn()===null,'creator account detached');
 foreach($db->query('SELECT text FROM gallery') as $row)verify_map(!str_contains($row['text'],'Mapper'),'all revisions anonymized');
 verify_map((int)$db->query("SELECT COUNT(*) FROM map_versions WHERE note<>''")->fetchColumn()===0,'creator revision notes erased');
 ofp_reset_data($db);verify_map((int)$db->query('SELECT COUNT(*) FROM map_versions')->fetchColumn()===0,'reset removes revisions');
 echo "Map community: native validation, immutable revisions, ownership/stale edit/hidden-map checks, latest filtering, health bounds and deletion/reset passed\n";
}finally{foreach(glob($fixture.'/inc/*') as $file)unlink($file);foreach(glob($fixture.'/*') as $file)if(is_file($file))unlink($file);rmdir($fixture.'/inc');rmdir($fixture);}
