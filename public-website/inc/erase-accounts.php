<?php
// SPDX-License-Identifier: MIT
if(PHP_SAPI!=='cli'){http_response_code(404);exit;}
require __DIR__.'/accounts.php';
$opts=getopt('',['limit:','seconds:','status']);$db=ofp_db();
try{
    if(!isset($opts['status']))ofp_erasure_run($db,(int)($opts['limit']??250),(float)($opts['seconds']??2));
    $n=(int)$db->query('SELECT COUNT(*) FROM account_erasures')->fetchColumn();echo json_encode(['pending_jobs'=>$n],JSON_THROW_ON_ERROR),"\n";
}catch(Throwable $e){fwrite(STDERR,"Account anonymization could not complete; its checkpoint is retained.\n");exit(1);}
