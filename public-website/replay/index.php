<?php
// SPDX-License-Identifier: MIT
// Watching a replay in the browser: the game's own core (WebAssembly) plays the match
// again, exactly as it went, and the page draws the whole battlefield from above.
require __DIR__ . '/../inc/site.php';

$ai=is_string($_GET['ai']??null)&&preg_match('/\A[a-zA-Z0-9_-]{1,64}\z/D',$_GET['ai'])?$_GET['ai']:'';
$sample=max(0,min(11,(int)($_GET['sample']??0)));
$id = (int)($_GET['id'] ?? 0);
$daily_id = (int)($_GET['daily'] ?? 0);                  // (a daily challenge's replay)
$live = preg_match('/^[A-Za-z0-9.\-]+:\d{1,5}$/', $_GET['live'] ?? '') ? $_GET['live'] : '';   // (a match that's on)
$m = $id ? site_safe(function () use ($id) {
    $q = ofp_db()->prepare('SELECT id, server_name, map, world, mode, ended, seconds, players FROM matches WHERE id = ? AND has_replay = 1');
    $q->execute([$id]);
    return $q->fetch() ?: null;
}, null) : null;
page_start($m ? 'Replay: ' . ($m['map'] === 'random' ? 'a random battlefield' : $m['map']) : 'Replay', 'matches',
           'Watch an OpenFP match again, in the browser.');
?>
<section class="wrap">
  <h1><?= $m ? h($m['map'] === 'random' ? 'A random battlefield' : $m['map']) : ($daily_id ? 'The daily challenge' : ($live ? 'Live' : 'Watch a replay')) ?></h1>
  <?php if ($m): ?>
    <p class="lead"><?= h($m['server_name']) ?> · <?= h(ago((int)$m['ended'])) ?> · <?= $m['mode'] === 'versus' ? 'Versus' : 'Co-op' ?>
      · <a href="/api/?action=replay&amp;id=<?= (int)$m['id'] ?>">Download the replay</a></p>
  <?php else: ?>
    <p class="lead">Drop an <code>.ofprep</code> file here (the game keeps them under REPLAYS), or pick a match
      from the <a href="/statistics/?view=matches">history</a>.</p>
  <?php endif; ?>
  <div class="viewer" data-ai="<?= h($ai?'/statistics/ai/replay.php?run='.$ai.'&sample='.$sample:'') ?>" data-wasm="<?= h(site_asset('assets/ofp.wasm')) ?>" data-art="<?= h(site_asset('assets/runtime.json')) ?>" data-replay="<?= $m ? (int)$m['id'] : '' ?>" data-daily="<?= $daily_id ?: '' ?>" data-live="<?= h($live) ?>">
    <canvas width="512" height="512" aria-label="The battlefield"></canvas>
    <div class="viewer-side">
      <div class="viewer-controls">
        <button class="btn small" data-play>Play</button>
        <button class="btn small" data-speed>1x</button>
        <button class="btn small" data-zoom>Zoom 1x</button>
        <span class="viewer-time muted small">0:00 / 0:00</span>
      </div>
      <input type="range" min="0" max="1000" value="0" data-seek aria-label="Where in the match">
      <label>Events <select data-events aria-label="Replay events"><option value="">Events appear as the replay plays</option></select></label>
      <button class="btn small" data-cancel-seek>Stop seeking</button>
      <fieldset><legend>Bookmarks on this device</legend><label>Name <input data-mark-name maxlength="48" autocomplete="off"></label><button class="btn small" data-mark-add>Bookmark this moment</button><label>Saved moments <select data-marks><option value="">No bookmarks yet</option></select></label><button class="btn small" data-mark-delete>Remove selected bookmark</button></fieldset>
      <button class="btn small" data-share>Link to this moment</button><input data-share-url readonly hidden aria-label="Replay moment link">
      <table class="board viewer-score"><tbody></tbody></table>
      <p class="muted small viewer-status" role="status" aria-live="polite">Loading…</p>
      <p class="muted small">Click a player to follow their tank (closer); Zoom goes 1x, 2x, 4x. Blue: the camp
        side, red: the fortress side. The dots are soldiers and shots; the diamonds the flags.</p>
    </div>
  </div>
</section>
<script src="<?= h(site_asset('assets/replay.js')) ?>"></script>
<script src="<?= h(site_asset('assets/viewer.js')) ?>"></script>
<?php page_end();
