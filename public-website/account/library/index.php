<?php
// SPDX-License-Identifier: MIT
require __DIR__.'/../../inc/site.php';
require_once __DIR__.'/../../inc/map-community.php';
require_once __DIR__.'/../../inc/map-library.php';
header('Cache-Control: private, no-store');header('Referrer-Policy: no-referrer');
$db=ofp_db();$a=ofp_map_browser_account($db);if(!$a){header('Location: /account/');exit;}
$error='';$message='';$service='https://openfp.retrocs.org/api/';
try{
    if(isset($_GET['download'])){$d=ofp_library_get($db,$a['id'],is_string($_GET['download'])?$_GET['download']:'');header('Content-Type: application/octet-stream');header('Content-Disposition: attachment; filename="private-'.$d['id'].'.ofpmap"');echo $d['text'];exit;}
    if(($_SERVER['REQUEST_METHOD']??'')==='POST'){
        if(!is_string($_POST['csrf']??null)||!hash_equals($_SESSION['csrf'],$_POST['csrf']))throw new InvalidArgumentException('Stale form. Reload this page.');
        if(!ofp_account_rate($db,'library:'.$a['id'],300,600))throw new InvalidArgumentException('Too many requests. Try later.');
        $action=$_POST['action']??'';
        if($action==='backup'){
            $f=$_FILES['map']??[];if(($f['error']??1)!==UPLOAD_ERR_OK||($f['size']??0)>200000)throw new InvalidArgumentException('Choose a .ofpmap file, at most 200 KB.');
            ofp_library_save($db,$a['id'],bin2hex(random_bytes(16)),0,file_get_contents($f['tmp_name']));$message='Private backup saved.';
        }elseif($action==='delete'){ofp_library_delete($db,$a['id'],(string)($_POST['id']??''),(int)($_POST['revision']??0));$message='Private backup removed.';}
        elseif($action==='unfavorite'){ofp_library_favorite($db,$a['id'],(string)($_POST['service']??''),(int)($_POST['map_id']??0),false);$message='Favorite removed.';}
        else throw new InvalidArgumentException('Choose a library action.');
    }
}catch(InvalidArgumentException $e){$error=$e->getMessage();http_response_code(400);}
$library=ofp_library_list($db,$a['id'],$service);
$q=$db->prepare('SELECT service,map_id FROM account_map_favorites WHERE account_id=? ORDER BY service,map_id');$q->execute([$a['id']]);$favorites=$q->fetchAll(PDO::FETCH_ASSOC);
page_start('Private map library','account');$csrf=h($_SESSION['csrf']);
?>
<section class="wrap"><p><a href="/account/">← Your account</a></p><h1>Private map library</h1>
<p>Back up unfinished maps here. Only your signed-in account can read these drafts. Downloading or restoring creates a separate local copy. Publishing is a separate action.</p>
<?php if($error||$message): ?><p class="notice" role="status"><?= h($error?:$message) ?></p><?php endif; ?>
<h2>Private drafts · <?= count($library['drafts']) ?> / 20</h2>
<form method="post" enctype="multipart/form-data" class="admin-form"><input type="hidden" name="csrf" value="<?= $csrf ?>"><input type="hidden" name="action" value="backup"><label>Map file <input type="file" name="map" accept=".ofpmap" required></label><button class="btn">Back up privately</button></form>
<table class="board"><thead><tr><th>Draft</th><th>Updated</th><th>Actions</th></tr></thead><tbody>
<?php foreach($library['drafts'] as $d): ?><tr><td><?= h($d['name']) ?> · revision <?= (int)$d['revision'] ?></td><td><?= h(ago((int)$d['updated'])) ?></td><td><a href="?download=<?= h($d['id']) ?>">Download copy</a><form method="post"><input type="hidden" name="csrf" value="<?= $csrf ?>"><input type="hidden" name="action" value="delete"><input type="hidden" name="id" value="<?= h($d['id']) ?>"><input type="hidden" name="revision" value="<?= (int)$d['revision'] ?>"><button class="btn small" onclick="return confirm('Remove this private backup? Local files stay on your devices.')">Remove backup</button></form></td></tr><?php endforeach; ?>
</tbody></table><h2>Map favorites · <?= count($favorites) ?> / 64</h2>
<p>Favorites sync from the game and keep their gallery service and selected revision.</p>
<?php foreach($favorites as $f): ?><form method="post"><input type="hidden" name="csrf" value="<?= $csrf ?>"><input type="hidden" name="action" value="unfavorite"><input type="hidden" name="service" value="<?= h($f['service']) ?>"><input type="hidden" name="map_id" value="<?= (int)$f['map_id'] ?>"><span><?= h($f['service']) ?> · map <?= (int)$f['map_id'] ?></span> <button class="btn small">Remove favorite</button></form><?php endforeach; ?>
</section><?php page_end();
