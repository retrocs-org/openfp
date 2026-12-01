<?php
// SPDX-License-Identifier: MIT
function ofp_reset_tables(): array {
    return ['account_erasures','account_map_favorites','account_map_drafts','gallery_modes','gallery_meta','account_career','map_versions','map_series','match_receipts','owned_server_setups','account_blocks','account_invites','account_friends','owned_server_restrictions','owned_server_events','owned_server_admins','owned_server_pairings','owned_servers','account_client_preferences','account_preferences','deleted_accounts','account_results','account_tickets','account_sessions','account_resets','account_devices','account_email_changes','account_verifications','account_limits','accounts',
        'replays','live','matches','leaders','daily_queue','daily','gallery','punch','samples','hits','servers'];
}
function ofp_reset_data(PDO $db): void {
    $db->beginTransaction();
    try { foreach (ofp_reset_tables() as $t) $db->exec("DELETE FROM $t"); $db->commit(); }
    catch (Throwable $e) { $db->rollBack(); throw $e; }
}
