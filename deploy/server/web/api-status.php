<?php
declare(strict_types=1);

header('Content-Type: application/json; charset=UTF-8');
header('Cache-Control: no-store');
set_time_limit(10);

$program = '/opt/openshores/bin/AuServerStatus';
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

if (!is_executable($program)) {
    echo json_encode($status, JSON_UNESCAPED_SLASHES) . "\n";
    exit;
}

$descriptors = [
    0 => ['file', '/dev/null', 'r'],
    1 => ['pipe', 'w'],
    2 => ['file', '/dev/null', 'w'],
];

$procs = [];
foreach ($checks as $key => $flag) {
    $cmd = ['/usr/bin/timeout', '--kill-after=1s', '3s', $program, $flag];
    $proc = proc_open($cmd, $descriptors, $pipes);
    if (is_resource($proc)) {
        $procs[$key] = ['proc' => $proc, 'stdout' => $pipes[1]];
    }
}

foreach ($procs as $key => $entry) {
    $output = stream_get_contents($entry['stdout']);
    fclose($entry['stdout']);
    $exitCode = proc_close($entry['proc']);

    if ($exitCode === 0
        && is_string($output)
        && str_contains($output, 'Master Up ')
        && !str_contains($output, 'rgb(255, 0, 0)')
    ) {
        $status[$key] = 'online';
    }
}

echo json_encode($status, JSON_UNESCAPED_SLASHES) . "\n";