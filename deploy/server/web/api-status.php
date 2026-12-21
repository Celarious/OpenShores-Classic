<?php
declare(strict_types=1);

require_once __DIR__ . '/status-common.php';

header('Content-Type: application/json; charset=UTF-8');
header('Cache-Control: public, max-age=5');
set_time_limit(15);

$checks = [
    'login' => '-l',
    'scene' => '-g',
    'chat'  => '-m',
];

$status = [
    'login' => 'offline',
    'scene' => 'offline',
    'chat'  => 'offline',
];

foreach ($checks as $key => $flag) {
    $res = openshoresRunStatusCached($flag, 10, 3);
    if ($res['exitCode'] === 0
        && str_contains($res['output'], 'Master Up ')
        && !str_contains($res['output'], 'rgb(255, 0, 0)')
    ) {
        $status[$key] = 'online';
    }
}

echo json_encode($status, JSON_UNESCAPED_SLASHES) . "\n";