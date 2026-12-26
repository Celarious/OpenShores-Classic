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
    'login'   => 'offline',
    'scene'   => 'offline',
    'chat'    => 'offline',
    'players' => 0,
];

foreach ($checks as $key => $flag) {
    $res = openshoresRunStatusCached($flag, 10, 3);
    if ($res['exitCode'] === 0 && $res['output'] !== '') {
        $decoded = json_decode($res['output'], true);
        if (is_array($decoded)) {
            if (($decoded['online'] ?? false) === true) {
                $status[$key] = 'online';
            }
            if ($key === 'scene' && isset($decoded['players']) && is_int($decoded['players'])) {
                $status['players'] = $decoded['players'];
            }
        }
    }
}

echo json_encode($status, JSON_UNESCAPED_SLASHES) . "\n";
