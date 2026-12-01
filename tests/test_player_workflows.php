<?php
// SPDX-License-Identifier: MIT
$dsn=getenv('OFP_ACCOUNT_TEST_DSN')?:'';if(!preg_match('/\Amysql:.*dbname=openfp_account_test(?:;|\z)/D',$dsn))exit(77);
$dir=sys_get_temp_dir().'/ofp-workflows-'.bin2hex(random_bytes(8));mkdir($dir,0700);mkdir($dir.'/inc',0700);
file_put_contents($dir.'/config.inc.php','<?php return '.var_export(['db'=>['dsn'=>$dsn,'user'=>'root','password'=>'','create_tables'=>true],'accounts'=>['require_email_verification'=>false]],true).';');
foreach(glob(__DIR__.'/../public-website/inc/*.php') as $f)copy($f,$dir.'/inc/'.basename($f));
require $dir.'/inc/admin-auth.php';require $dir.'/inc/map-library.php';require $dir.'/inc/reset-plan.php';require_once $dir.'/inc/account-export.php';
function ck($v,$m){if(!$v)throw new RuntimeException($m);}
function rejects($f){try{$f();}catch(InvalidArgumentException $e){return;}throw new RuntimeException('Expected rejection');}
try{
$db=ofp_db();ofp_reset_data($db);ck(ofp_schema_version($db)===29,'schema 29');ck(ofp_migrate($db)===[],'migration repeat');
$session=['admin'=>1];ck(!ofp_admin_valid($session,'token',100),'legacy Boolean cannot authenticate');
for($i=0;$i<5;$i++){$session=[];ck(!ofp_admin_login($db,$session,'token','wrong','fixture-ip',100),'wrong token');}
rejects(fn()=>ofp_admin_login($db,$session,'token','token','fixture-ip',100));
$session=[];ck(ofp_admin_login($db,$session,'token','token','other-ip',100),'login');ck(ofp_admin_valid($session,'token',101),'valid session');ck(!ofp_admin_valid($session,'rotated',102),'rotation revokes');
ofp_admin_login($db,$session,'token','token','other-ip',100);ck(!ofp_admin_valid($session,'token',1900),'idle expiry');
ofp_admin_login($db,$session,'token','token','other-ip',100);$session['admin_auth']['seen']=3600;ck(!ofp_admin_valid($session,'token',3700),'absolute expiry');
$a=ofp_account_register($db,'LibraryPilot','library@example.invalid','fixture-password-123');$b=ofp_account_register($db,'OtherPilot','other@example.invalid','fixture-password-123');
$service='https://openfp.retrocs.org/api/';$text="OFPMAP 1\nname=Private unfinished map\nauthor=private identity\ntiles\n....\nend\n";$id=str_repeat('a',32);
$first=ofp_library_save($db,$a,$id,0,$text);ck($first['revision']===1,'first private revision');ck(ofp_library_save($db,$a,$id,0,$text)===$first,'lost reply retry is idempotent');
rejects(fn()=>ofp_library_get($db,$b,$id));rejects(fn()=>ofp_library_save($db,$b,$id,0,$text));rejects(fn()=>ofp_library_delete($db,$b,$id,1));
$second=ofp_library_save($db,$a,$id,1,$text."# changed\n");ck($second['revision']===2,'CAS update');rejects(fn()=>ofp_library_save($db,$a,$id,1,$text));rejects(fn()=>ofp_library_delete($db,$a,$id,1));
rejects(fn()=>ofp_library_save($db,$a,str_repeat('b',32),0,$text.str_repeat('x',200000)));
for($i=1;$i<20;$i++)ofp_library_save($db,$a,str_pad(dechex($i),32,'0',STR_PAD_LEFT),0,$text);rejects(fn()=>ofp_library_save($db,$a,str_repeat('f',32),0,$text));
ck(count(ofp_library_list($db,$a,$service)['drafts'])===20,'quota');ck((int)$db->query('SELECT COUNT(*) FROM gallery')->fetchColumn()===0,'private drafts never enter gallery');
for($i=1;$i<=64;$i++)ofp_library_favorite($db,$a,$service,$i,true);ofp_library_favorite($db,$a,$service,1,true);rejects(fn()=>ofp_library_favorite($db,$a,$service,65,true));ofp_library_favorite($db,$a,$service,1,false);ofp_library_favorite($db,$a,'https://private.invalid/api/',1,true);
ck(count(ofp_library_list($db,$a,$service)['favorites'])===63,'idempotent favorite and service scoping');ck(!ofp_library_list($db,$b,$service)['favorites'],'favorites isolated');rejects(fn()=>ofp_library_favorite($db,$a,'https://user:password@example.invalid/',1,true));
ob_start();ofp_account_export($db,$a,'fixture-password-123');$export=json_decode(ob_get_clean(),true,512,JSON_THROW_ON_ERROR);ck(count($export['private_drafts'])===20&&count($export['map_favorites'])===64,'private library included in export');
// Index >300 rows. Search and pagination must operate before limits and without parsing stored map bodies.
$q=$db->prepare('INSERT INTO gallery(name,author,world,time,hash,text,size,uploaded,ip) VALUES(?,?,?,?,?,?,?,?,?)');$ids=[];
for($i=1;$i<=315;$i++){$t="OFPMAP 1\nname=Map $i\nauthor=Creator\nmode=hardpoint\ntiles\n.\n";$q->execute(["Map $i",'Creator','desert','day',sha1($t),$t,strlen($t),$i,'']);$mid=(int)$db->lastInsertId();ofp_gallery_index($db,$mid);$ids[]=$mid;}
ck(count(ofp_gallery_admin($db,'',51,300))===15,'admin reaches older maps');ck(count(ofp_gallery_admin($db,'Map 1',51,0))>0,'admin search');ck(count(ofp_gallery_admin($db,'%',51,0))===0,'literal search wildcards');
$db->exec("UPDATE gallery SET text='body intentionally unavailable to catalogue'");ck(count(ofp_gallery_maps('desert','hardpoint',300,$db))===300,'catalogue uses materialized metadata');
$db->prepare('INSERT INTO map_series(owner_id,latest_id,created) VALUES(?,?,?)')->execute([$a,$ids[1],time()]);$series=(int)$db->lastInsertId();$q=$db->prepare('INSERT INTO map_versions(map_id,series_id,revision) VALUES(?,?,?)');$q->execute([$ids[0],$series,1]);$q->execute([$ids[1],$series,2]);
ofp_gallery_moderate($db,$ids[0],true,false);ofp_gallery_moderate($db,$ids[1],true,true);ck(!ofp_gallery_maps('','',2,$db,0,'',array_slice($ids,0,2)),'hide whole series');ofp_gallery_moderate($db,$ids[1],false,true);ck(array_column(ofp_gallery_maps('','',2,$db,0,'',array_slice($ids,0,2)),'id')===[$ids[1]],'series restore preserves individually hidden revision');
ofp_account_delete($db,$a,'fixture-password-123');ck((int)$db->query('SELECT COUNT(*) FROM account_map_drafts')->fetchColumn()===0&&(int)$db->query('SELECT COUNT(*) FROM account_map_favorites')->fetchColumn()===0,'deletion erases private library');
ofp_reset_data($db);foreach(['gallery_meta','gallery_modes','account_map_drafts','account_map_favorites'] as $table)ck((int)$db->query("SELECT COUNT(*) FROM $table")->fetchColumn()===0,'full reset clears '.$table);
echo "Player workflows: admin rotation/expiry/persistent limiting, indexed pagination/moderation, private library ownership/CAS/quota/export/deletion passed.\n";
}finally{foreach(glob($dir.'/inc/*') as $f)unlink($f);rmdir($dir.'/inc');unlink($dir.'/config.inc.php');rmdir($dir);}
