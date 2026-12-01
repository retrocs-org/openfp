<?php
// SPDX-License-Identifier: MIT
// The admin page: take maps out of the gallery (and back), forget a player. Logged in
// with 'admin_token' from config.inc.php, kept in a session; every change is a POST with
// a per-session check, and too many wrong tries make it wait.
require __DIR__ . '/../inc/site.php';

require_once __DIR__.'/../inc/admin-auth.php';
require_once __DIR__.'/../inc/gallery-index.php';
header('Cache-Control: private, no-store');
$token=(string)(ofp_settings()['site']['admin_token']??'');
session_name('ofp_admin');ini_set('session.use_strict_mode','1');
session_set_cookie_params(['httponly'=>true,'samesite'=>'Strict','path'=>'/admin/','secure'=>ofp_account_https()]);session_start();
$msg='';$admin=ofp_admin_valid($_SESSION,$token,time(),ofp_settings()['admin']??[]);
if($token===''){page_start('Admin','admin');echo '<section class="wrap"><h1>Admin</h1><p>Administration is disabled.</p></section>';page_end();exit;}
if(!ofp_account_https()){http_response_code(426);page_start('Admin','admin');echo '<section class="wrap"><h1>Admin</h1><p>Open administration over HTTPS.</p></section>';page_end();exit;}
if(empty($_SESSION['csrf']))$_SESSION['csrf']=bin2hex(random_bytes(32));
$post=($_SERVER['REQUEST_METHOD']??'GET')==='POST';
if($post&&(!is_string($_POST['csrf']??null)||!hash_equals($_SESSION['csrf'],$_POST['csrf']))){http_response_code(400);exit('Stale form: reload.');}
if($post&&isset($_POST['login'])){
    try{
        if(ofp_admin_login(ofp_db(),$_SESSION,$token,is_string($_POST['token']??null)?$_POST['token']:'',ofp_client_ip(),time())){
            session_regenerate_id(true);$_SESSION['csrf']=bin2hex(random_bytes(32));$admin=true;
        }else{$msg='Incorrect password.';http_response_code(401);}
    }catch(InvalidArgumentException $e){http_response_code(429);$msg=$e->getMessage();}
    catch(Throwable $e){http_response_code(503);$msg='Administration is temporarily unavailable. Try again later.';}
}
if($post&&isset($_POST['logout'])){$_SESSION=[];session_destroy();header('Location: /admin/');exit;}
if($admin&&$post&&isset($_POST['map'])){
    try{ofp_gallery_moderate(ofp_db(),(int)$_POST['map'],!empty($_POST['hide']),($_POST['scope']??'')==='series');$msg='Gallery visibility updated.';}
    catch(InvalidArgumentException $e){$msg=$e->getMessage();}
}
$search=is_string($_GET['q']??null)?substr(trim($_GET['q']),0,80):'';
$page=max(1,min(20001,(int)($_GET['page']??1)));
if ($admin && $post && isset($_POST['forget']) && trim($_POST['forget']) !== '') {   // forget a player
    $nm = ofp_clean((string)$_POST['forget'], 15);
    $sv = preg_match('/^\[?([A-Za-z0-9.\-:]+?)\]?:(\d{1,5})$/', $_POST['server'] ?? '', $mm) ? [$mm[1], (int)$mm[2]] : [null, null];
    $n = ofp_forget($nm, $sv[0], $sv[1]);
    error_log("openfirepower admin: player erasure requested");
    $msg = !empty($n['queued']) ? "Account access removed. Historical anonymization is queued and will resume automatically." : "Player erasure completed.";
}
page_start('Admin', 'admin');
$csrf = h($_SESSION['csrf']);
?>
<section class="wrap">
  <h1>Admin</h1>
  <?php if ($msg): ?><p class="notice"><?= h($msg) ?></p><?php endif; ?>
  <?php if (!$admin): ?>
    <form method="post" class="admin-form">
      <input type="hidden" name="csrf" value="<?= $csrf ?>"><input type="hidden" name="login" value="1">
      <label>Password <input type="password" name="token" autocomplete="current-password" autofocus></label>
      <button class="btn">Log in</button>
    </form>
  <?php else: ?>
    <form method="post" style="float:right"><input type="hidden" name="csrf" value="<?= $csrf ?>"><button class="btn small" name="logout" value="1">Log out</button></form>
    <h2>Forget a player</h2>
    <p class="muted small">Takes them off the leaderboards, turns their name in the match history into "a player"
       and takes it off shared maps. On one server, or (leave it empty) on all. Servers keep their own records:
       ask the server's admin too (<code>ofp_server</code>'s database).</p>
    <form method="post" class="admin-form">
      <input type="hidden" name="csrf" value="<?= $csrf ?>">
      <label>Name <input name="forget" maxlength="15" required></label>
      <label>Server <input name="server" placeholder="host:port (or empty: all)"></label>
      <button class="btn" onclick="return confirm('Forget this player? It can\'t be undone.')">Forget</button>
    </form>
    <h2>The gallery</h2>
    <form method="get" class="admin-form"><label>Search maps and creators <input name="q" maxlength="80" value="<?= h($search) ?>"></label><button class="btn">Search</button></form>
    <?php $maps=site_safe(fn()=>ofp_gallery_admin(ofp_db(),$search,51,($page-1)*50),[]);$more=count($maps)>50;$maps=array_slice($maps,0,50); ?>
    <p>Page <?= $page ?> · Includes hidden maps and all revisions.</p>
    <table class="board"><thead><tr><th>Map / revision</th><th>By</th><th>When</th><th>Visibility</th><th>Moderate</th></tr></thead><tbody>
    <?php foreach($maps as $g): ?>
      <tr><td><?= h($g['name']) ?> #<?= (int)$g['id'] ?><?php if($g['series_id']): ?> · series <?= (int)$g['series_id'] ?> / revision <?= (int)$g['revision'] ?><?php endif; ?></td>
      <td><?= h($g['author']) ?></td><td><?= h(ago((int)$g['uploaded'])) ?></td><td><?= $g['hidden']?'Hidden':'Public' ?></td><td>
      <?php foreach($g['series_id']?['revision','series']:['revision'] as $scope): $hidden=((int)$g['hidden']&($scope==='series'?2:1))!==0; ?>
      <form method="post"><input type="hidden" name="csrf" value="<?= $csrf ?>"><input type="hidden" name="map" value="<?= (int)$g['id'] ?>"><input type="hidden" name="scope" value="<?= $scope ?>"><input type="hidden" name="hide" value="<?= $hidden?0:1 ?>"><button class="btn small"><?= ($hidden?'Restore ':'Hide ').$scope ?></button></form>
      <?php endforeach; ?></td></tr>
    <?php endforeach; ?>
    </tbody></table>
    <nav aria-label="Gallery pages"><?php if($page>1): ?><a href="?<?= h(http_build_query(['q'=>$search,'page'=>$page-1])) ?>">← Previous</a><?php endif; ?> <?php if($more): ?><a href="?<?= h(http_build_query(['q'=>$search,'page'=>$page+1])) ?>">Next →</a><?php endif; ?></nav>
  <?php endif; ?>
</section>
<?php page_end();
