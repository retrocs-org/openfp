<?php
// SPDX-License-Identifier: MIT
require __DIR__.'/../../inc/site.php';
$id=max(0,(int)($_GET['id']??0));$map=site_safe(function()use($id){$q=ofp_db()->prepare('SELECT g.*,v.series_id,v.revision,v.note,v.analysis,s.owner_id,s.latest_id,a.username AS creator FROM gallery g LEFT JOIN map_versions v ON v.map_id=g.id LEFT JOIN map_series s ON s.id=v.series_id LEFT JOIN accounts a ON a.id=s.owner_id WHERE g.id=? AND g.hidden=0');$q->execute([$id]);return $q->fetch(PDO::FETCH_ASSOC)?:null;},null);
if(!$map)http_response_code(404);page_start($map?$map['name']:'Map unavailable','maps','Map details, supported modes, revisions and playability information.');
?>
<section class="wrap prose"><h1><?= h($map['name']??'Map unavailable') ?></h1>
<?php if(!$map): ?><p class="notice">This map is unavailable.</p><?php else:
$details=ofp_map_details($map['text']);$analysis=json_decode($map['analysis']??'',true)?:[];
$players=preg_match('/^players=([1-8])$/m',$map['text'],$m)?(int)$m[1]:null;
?>
<canvas width="128" height="128" data-map="<?= $id ?>" data-world="<?= h($map['world']) ?>" style="width:min(100%,512px);image-rendering:pixelated" aria-label="Map preview"></canvas>
<p><?= h(OFP_MAP_WORLDS[$map['world']]??$map['world']) ?> · <?= h(implode(' · ',array_map(fn($mode)=>OFP_MAP_MODES[$mode],ofp_map_modes($details,$map['world'])))) ?> · <?= $players?$players.' players':'Player capacity follows game mode' ?></p>
<p>Creator: <?= h($map['series_id']?($map['creator']??'Deleted creator'):($map['author']?:'Unverified legacy upload')) ?><?= $map['revision']?' · Revision '.(int)$map['revision']:'' ?></p>
<?php if($details['description']): ?><p><?= h($details['description']) ?></p><?php endif; ?>
<p><a class="btn" href="/api/?action=map&amp;id=<?= $id ?>&amp;download=1">Download this revision</a> <a href="/account/maps/">Manage your maps</a></p>
<?php if($map['latest_id']&&$id!==(int)$map['latest_id']): ?><p class="notice">This is an older revision. <a href="?id=<?= (int)$map['latest_id'] ?>">View latest revision</a>.</p><?php endif; ?>
<h2>Playability and fairness</h2>
<?php if(!$analysis): ?><p>No stored analysis for this legacy upload.</p><?php else: ?>
<p>Validated by the game before publication. Route measurements are diagnostics; they do not prove that both sides are equally strong.</p>
<ul><?php foreach($analysis['issues']??[] as $issue): ?><li><?= h($issue) ?></li><?php endforeach; ?></ul>
<table><thead><tr><th>Side</th><th>Objective</th><th>Route length (tiles)</th><th>Breach needed</th></tr></thead><tbody>
<?php foreach($analysis['objectives']??[] as $route): ?><tr><td><?= $route['team']?'Fortress':'Camp' ?></td><td><?= h($route['kind']) ?></td><td><?= (int)$route['tiles'] ?></td><td><?= $route['breach']?'Yes':'No' ?></td></tr><?php endforeach; ?></tbody></table>
<?php endif; ?>
<?php if($map['series_id']): ?><h2>Revision history</h2><ul>
<?php $q=ofp_db()->prepare('SELECT v.*,g.uploaded FROM map_versions v JOIN gallery g ON g.id=v.map_id WHERE v.series_id=? AND g.hidden=0 ORDER BY v.revision DESC');$q->execute([$map['series_id']]);foreach($q as $revision): ?>
<li><a href="?id=<?= (int)$revision['map_id'] ?>">Revision <?= (int)$revision['revision'] ?></a> · <?= h(gmdate('Y-m-d',(int)$revision['uploaded'])) ?> · <?= h($revision['note']) ?></li><?php endforeach; ?></ul><?php endif; ?>
<?php endif; ?></section><script src="<?= h(site_asset('assets/maps.js')) ?>" defer></script><?php page_end();
