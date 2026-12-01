<?php
// SPDX-License-Identifier: MIT
function ofp_social_render(PDO $db,string $id,string $csrf): void {
?>
<section class="account-panel" aria-labelledby="friends-heading"><h2 id="friends-heading">Cloud friends and invitations</h2>
<p>Friends sync across your clients. Both players must accept the friendship before invitations can be sent. Invitations expire after 15 minutes and never bypass a server password.</p>
<form method="post" class="account-server-add"><input type="hidden" name="csrf" value="<?= h($csrf) ?>"><label>Cloud username <input name="friend_username" minlength="3" maxlength="15" required></label><button class="btn" name="action" value="friend_request">Send friend request</button><button class="btn" name="action" value="friend_block">Block username</button></form>
<?php foreach (ofp_social_requests($db,$id) as $request): ?>
<form method="post" class="account-server-add"><input type="hidden" name="csrf" value="<?= h($csrf) ?>"><input type="hidden" name="friend_username" value="<?= h($request['username']) ?>"><span><?= h($request['username']) ?> · <?= $request['requester']===$id?'Request sent':'Wants to be your friend' ?></span>
<?php if ($request['requester']!==$id): ?><button class="btn" name="action" value="friend_accept">Accept</button><?php endif; ?><button class="btn" name="action" value="friend_remove"><?= $request['requester']===$id?'Cancel':'Decline' ?></button><button class="btn" name="action" value="friend_block">Block</button></form>
<?php endforeach; ?>
<?php $friendServers=ofp_list();foreach (ofp_social_friends($db,$id) as $friend): ?>
<article class="account-owned-server"><h3><?= h($friend['username']) ?></h3><form method="post" class="account-server-add"><input type="hidden" name="csrf" value="<?= h($csrf) ?>"><input type="hidden" name="friend_username" value="<?= h($friend['username']) ?>">
<label>Public server <select name="invite_server" required><option value="">Choose a server</option><?php foreach ($friendServers as $fs) if (!empty($fs['cloud_server'])): ?><option value="<?= h($fs['cloud_server']) ?>"><?= h($fs['name']) ?></option><?php endif; ?></select></label>
<label>Invitation <select name="invite_kind"><option value="join">Join game</option><option value="watch">Watch game</option></select></label><button class="btn" name="action" value="invite">Send invitation</button><button class="btn" name="action" value="friend_remove" formnovalidate>Remove friend</button><button class="btn" name="action" value="friend_block" formnovalidate>Block</button></form></article>
<?php endforeach; ?>
<?php foreach (ofp_social_invites($db,$id) as $invite): ?>
<article class="account-owned-server"><p><strong><?= h($invite['sender']) ?></strong> invites you to <?= $invite['kind']==='watch'?'watch':'join' ?> <strong><?= h($invite['name']) ?></strong> (<?= h($invite['host']) ?>:<?= (int)$invite['port'] ?>)<?= $invite['password']?' · Server password required':'' ?>.</p>
<p>Open Cloud friends in the game to accept this invitation.</p><form method="post"><input type="hidden" name="csrf" value="<?= h($csrf) ?>"><input type="hidden" name="invite_id" value="<?= h($invite['id']) ?>"><button class="btn" name="action" value="invite_dismiss">Dismiss invitation</button><input type="hidden" name="friend_username" value="<?= h($invite['sender']) ?>"><button class="btn" name="action" value="friend_block">Block sender</button></form></article>
<?php endforeach; ?>
<h3>Blocked players</h3><p>Blocking removes your friendship and pending invitations and prevents contact in either direction. Unblocking does not restore the friendship. Up to 32 cloud accounts can be blocked.</p>
<?php foreach(ofp_social_blocks($db,$id) as $blocked): ?>
<form method="post" class="account-server-add"><input type="hidden" name="csrf" value="<?= h($csrf) ?>"><input type="hidden" name="friend_username" value="<?= h($blocked) ?>"><span><?= h($blocked) ?></span><button class="btn" name="action" value="friend_unblock">Unblock</button></form>
<?php endforeach; ?><p data-social-refresh role="status" aria-live="polite">Updates automatically while this page is open.</p></section>
<?php
}
