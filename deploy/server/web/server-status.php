<?php
require_once __DIR__ . '/status-common.php';

header('Content-Type: text/html; charset=UTF-8');
set_time_limit(45);

function serverStatus(string $label, string $flag): void
{
    $res = openshoresRunStatusCached($flag, 10, 12);
    $exitCode = $res['exitCode'];
    $output = $res['output'];

    if ($exitCode === 0 && $output !== '') {
        // AuServerStatus produces the HTML fragment, not HTTP headers.
        echo $output;
    } else {
        echo '<b>' . htmlspecialchars($label, ENT_QUOTES, 'UTF-8') . '</b><br>';
        echo ($exitCode === 124 || $exitCode === 137)
            ? 'Status request timed out.'
            : 'Status unavailable.';
        error_log('AuServerStatus ' . $flag . ' failed with exit code ' . $exitCode);
    }
}

function getVersion(string $flag): void
{
    $res = openshoresRunStatusCached($flag, 60, 12);
    if ($res['exitCode'] === 0 && $res['output'] !== '') {
        // AuServerStatus produces the HTML fragment, not HTTP headers.
        echo $res['output'];
    } else {
        echo "Version info failed to load!";
    }
}

if (($_GET['version'] ?? null) === '1') {
    header('Cache-Control: public, max-age=60');
    getVersion('-v');
    exit;
}

header('Cache-Control: public, max-age=5');
?>
<section><?php serverStatus('Login Servers', '-l'); ?></section>
<hr>
<section><?php serverStatus('Mail Servers', '-m'); ?></section>
<hr>
<section><?php serverStatus('Scene Servers', '-g'); ?></section>
