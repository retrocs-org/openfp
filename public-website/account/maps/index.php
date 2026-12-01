<?php
// SPDX-License-Identifier: MIT
require __DIR__.'/../../inc/site.php';require_once __DIR__.'/../../inc/map-community.php';
header('Cache-Control: private, no-store');header('Referrer-Policy: no-referrer');
$db=ofp_db();$account=ofp_map_browser_account($db);$error='';$series=max(0,(int)($_GET['series']??0));
if(($_SERVER['REQUEST_METHOD']??'GET')==='POST'){
    try{
        if(!$account)throw new InvalidArgumentException('Sign in to publish a map.');
        if(!is_string($_POST['csrf']??null)||!hash_equals($_SESSION['csrf'],$_POST['csrf']))throw new InvalidArgumentException('Reload the page before publishing.');
        $text=is_string($_POST['map']??null)?$_POST['map']:'';
        if(isset($_FILES['file'])&&$_FILES['file']['error']!==UPLOAD_ERR_NO_FILE){
            if($_FILES['file']['error']!==UPLOAD_ERR_OK||$_FILES['file']['size']>200000||!is_uploaded_file($_FILES['file']['tmp_name']))throw new InvalidArgumentException('Choose a .ofpmap file, at most 200 KB.');
            $text=file_get_contents($_FILES['file']['tmp_name']);
        }
        $result=ofp_map_publish($db,$account['id'],$text,(int)($_POST['series']??0),(int)($_POST['expected']??0),is_string($_POST['note']??null)?$_POST['note']:'');
        header('Location: /maps/map/?id='.$result['id'],true,303);exit;
    }catch(InvalidArgumentException $e){http_response_code(400);$error=$e->getMessage();}
    catch(Throwable $e){http_response_code(503);error_log('OpenFP map publication: '.$e->getMessage());$error='Map publication is unavailable. Your file has not been changed.';}
}
$current=null;if($account&&$series){$q=$db->prepare('SELECT s.*,g.name FROM map_series s JOIN gallery g ON g.id=s.latest_id WHERE s.id=? AND s.owner_id=?');$q->execute([$series,$account['id']]);$current=$q->fetch(PDO::FETCH_ASSOC);if(!$current)http_response_code(404);}
page_start('Your maps','maps','Publish and update your OpenFP community maps.');
?>
<section class="wrap prose"><h1>Your maps</h1>
<?php if(!$account): ?><p><a href="/account/">Sign in</a> to publish maps under your verified creator identity.</p>
<?php elseif($series&&!$current): ?><p class="notice">That map is unavailable or belongs to another creator.</p>
<?php else: ?>
<?php if($error): ?><p class="notice" role="alert"><?= h($error) ?></p><?php endif; ?>
<h2><?= $current?'New revision of '.h($current['name']):'Publish a map' ?></h2>
<p>Upload the map you saved in the game editor. Existing revisions remain downloadable. Older editor uploads cannot be claimed by matching their author name.</p>
<form method="post" enctype="multipart/form-data" class="account-form">
<input type="hidden" name="csrf" value="<?= h($_SESSION['csrf']) ?>"><input type="hidden" name="series" value="<?= (int)($current['id']??0) ?>"><input type="hidden" name="expected" value="<?= (int)($current['latest_id']??0) ?>">
<label>Map file <input type="file" name="file" accept=".ofpmap" required></label>
<label>Revision notes <input name="note" maxlength="240"></label><button class="btn" type="submit"><?= $current?'Publish revision':'Publish map' ?></button></form>
<h2>Your published maps</h2><ul>
<?php $q=$db->prepare('SELECT s.id,s.latest_id,g.name FROM map_series s JOIN gallery g ON g.id=s.latest_id WHERE s.owner_id=? ORDER BY s.created DESC');$q->execute([$account['id']]);foreach($q as $map): ?>
<li><a href="/maps/map/?id=<?= (int)$map['latest_id'] ?>"><?= h($map['name']) ?></a> · <a href="?series=<?= (int)$map['id'] ?>">Publish revision</a></li><?php endforeach; ?></ul>
<?php endif; ?></section><?php page_end();
