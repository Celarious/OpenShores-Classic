<?php
declare(strict_types=1);

require_once __DIR__ . '/status-common.php';

header('Content-Type: text/html; charset=UTF-8');
set_time_limit(45);

function statusEscape(string $text): string
{
    return htmlspecialchars($text, ENT_QUOTES | ENT_SUBSTITUTE, 'UTF-8');
}

function statusFormatTime(?string $iso): string
{
    if ($iso === null || $iso === '') {
        return '';
    }
    try {
        $dt = new DateTimeImmutable($iso);
        return $dt->format('n/j/Y G:i') . ' UTC';
    } catch (Exception $e) {
        return $iso;
    }
}

function statusErrorText(string $state): string
{
    switch ($state) {
        case 'down':
            return 'Down';
        case 'not_up':
            return 'Not Up';
        case 'confused':
            return 'Confused';
        case 'db_open_failed':
            return 'Database Open Failed';
        case 'sql_driver_failed':
            return 'SQL Driver Failed';
        default:
            return 'Hacked';
    }
}

function statusRenderCount(int $count, string $singular, string $plural, bool $errorWhenZero = true): void
{
    if ($count === 0) {
        $cls = $errorWhenZero ? 'status-line status-line--error' : 'status-line';
        echo '<div class="' . $cls . '">No ' . statusEscape($plural) . '</div>';
    } elseif ($count === 1) {
        echo '<div class="status-line">1 ' . statusEscape($singular) . '</div>';
    } else {
        echo '<div class="status-line">' . $count . ' ' . statusEscape($plural) . '</div>';
    }
}

function renderServerStatus(string $label, string $flag): void
{
    $res = openshoresRunStatusCached($flag, 10, 12);
    $exitCode = $res['exitCode'];
    $data = null;
    if ($exitCode === 0 && $res['output'] !== '') {
        $decoded = json_decode($res['output'], true);
        if (is_array($decoded) && isset($decoded['state']) && is_string($decoded['state'])) {
            $data = $decoded;
        }
    }

    echo '<section class="status-section">';
    echo '<h3 class="status-heading">' . statusEscape($label) . '</h3>';

    if ($data === null) {
        $msg = ($exitCode === 124 || $exitCode === 137)
            ? 'Status request timed out.'
            : 'Status unavailable.';
        echo '<div class="status-line status-line--error">' . statusEscape($msg) . '</div>';
        error_log('AuServerStatus ' . $flag . ' failed with exit code ' . $exitCode);
        echo '</section>';
        return;
    }

    $service = is_string($data['service'] ?? null) ? $data['service'] : '';
    $state = $data['state'];
    $upSince = is_string($data['upSince'] ?? null) ? statusFormatTime($data['upSince']) : '';

    if ($service === 'scene') {
        $managers = (int)($data['managers'] ?? 0);
        $workers = (int)($data['workers'] ?? 0);
        $atomManagers = (int)($data['atomManagers'] ?? 0);
        $players = (int)($data['players'] ?? 0);

        if ($state === 'loading') {
            $estReady = is_string($data['estimatedReady'] ?? null) ? statusFormatTime($data['estimatedReady']) : '';
            echo '<div class="status-line status-line--warn">Master Loading Universe Database</div>';
            if ($upSince !== '') {
                echo '<div class="status-line status-line--warn">Load Started ' . statusEscape($upSince) . '</div>';
            }
            if ($estReady !== '') {
                echo '<div class="status-line status-line--warn">Estimated Ready For Players At ' . statusEscape($estReady) . '</div>';
            }
            if ($managers > 0) {
                statusRenderCount($managers, 'Manager Server', 'Manager Servers', false);
                if ($workers > 0) {
                    statusRenderCount($workers, 'Worker Server', 'Worker Servers', false);
                    if ($atomManagers > 0) {
                        statusRenderCount($atomManagers, 'Atom Manager', 'Atom Managers', false);
                    }
                }
            }
        } elseif ($state === 'up') {
            echo '<div class="status-line status-line--ok">Master Up ' . statusEscape($upSince) . '</div>';
            statusRenderCount($managers, 'Manager Server', 'Manager Servers');
            statusRenderCount($workers, 'Worker Server', 'Worker Servers');
            statusRenderCount($atomManagers, 'Atom Manager', 'Atom Managers');

            if ($players === 0) {
                $playersText = 'No Avatars Online';
            } elseif ($players === 1) {
                $playersText = '1 Avatar Online';
            } else {
                $playersText = $players . ' Avatars Online';
            }
            echo '<div class="status-line"><a class="status-players-link" href="/playerson.php">'
                . statusEscape($playersText) . '</a></div>';
        } else {
            echo '<div class="status-line status-line--error">' . statusEscape(statusErrorText($state)) . '</div>';
        }
    } else {
        $workers = (int)($data['workers'] ?? 0);
        if ($state === 'up') {
            echo '<div class="status-line status-line--ok">Master Up ' . statusEscape($upSince) . '</div>';
            statusRenderCount($workers, 'Worker Server', 'Worker Servers');
        } else {
            echo '<div class="status-line status-line--error">' . statusEscape(statusErrorText($state)) . '</div>';
        }
    }

    echo '</section>';
}

function renderVersion(string $flag): void
{
    $res = openshoresRunStatusCached($flag, 60, 12);
    if ($res['exitCode'] === 0 && $res['output'] !== '') {
        $decoded = json_decode($res['output'], true);
        if (is_array($decoded) && isset($decoded['version']) && is_string($decoded['version'])) {
            echo 'ClassicShores Server Status ' . statusEscape($decoded['version']);
            return;
        }
    }
    echo 'Version info failed to load!';
}

if (($_GET['version'] ?? null) === '1') {
    header('Cache-Control: public, max-age=60');
    renderVersion('-v');
    exit;
}

header('Cache-Control: public, max-age=5');
renderServerStatus('Login Servers', '-l');
echo '<hr class="status-divider">';
renderServerStatus('Mail Servers', '-m');
echo '<hr class="status-divider">';
renderServerStatus('Scene Servers', '-g');
