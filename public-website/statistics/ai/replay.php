<?php
// SPDX-License-Identifier: MIT
$run=$_GET['run']??'';$sample=$_GET['sample']??'';
if(!is_string($run)||!preg_match('/\A[a-zA-Z0-9_-]{1,64}\z/D',$run)||!is_string($sample)||!preg_match('/\A[0-9]{1,2}\z/D',$sample)){http_response_code(404);exit;}
$path=__DIR__.'/../../data/ai/'.$run.'/sample-'.(int)$sample.'.ofprep';
if(!is_file($path)||filesize($path)>3000000){http_response_code(404);exit;}
header('Content-Type: text/plain; charset=utf-8');header('X-Content-Type-Options: nosniff');readfile($path);
