<?php
require_once __DIR__ . '/status-common.php';

header('Content-Type: text/html; charset=UTF-8');
set_time_limit(20);

$res = openshoresRunStatusCached('-p', 10, 12);
$exitCode = $res['exitCode'];
$avatars = null;
if ($exitCode === 0) {
    $decoded = json_decode($res['output']);
    if (is_array($decoded)) {
        $avatars = $decoded;
        foreach ($avatars as $avatar) {
            if (!is_object($avatar)
                || !isset($avatar->name, $avatar->afk)
                || !is_string($avatar->name)
                || !is_bool($avatar->afk)
                || (isset($avatar->id) && !is_string($avatar->id))
                || (isset($avatar->empireId) && !is_int($avatar->empireId))) {
                $avatars = null;
                break;
            }
        }
    }
}
if ($avatars === null) {
    http_response_code(503);
    header('Cache-Control: no-store');
    error_log('Online avatar query failed; AuServerStatus exit code ' . $exitCode);
} else {
    header('Cache-Control: public, max-age=5');
}

function avatarProfileUrl(object $avatar): ?string
{
    if (!isset($avatar->id) || !is_string($avatar->id)) {
        return null;
    }
    if (!preg_match('/^[A-Za-z0-9_-]+$/', $avatar->id)) {
        return null;
    }
    $filename = 'p' . $avatar->id . '.html';
    if (!is_file('/var/lib/openshores/reports/avatars/' . $filename)) {
        return null;
    }
    return '/reports/avatars/' . rawurlencode($filename);
}

function avatarFlagUrl(object $avatar): ?string
{
    if (!isset($avatar->empireId) || !is_int($avatar->empireId) || $avatar->empireId <= 0) {
        return null;
    }
    $filename = $avatar->empireId . '.png';
    if (is_file('/var/lib/openshores/reports/avatars/' . $filename)) {
        return '/reports/avatars/' . $filename;
    }
    if (is_file('/var/lib/openshores/reports/standings/' . $filename)) {
        return '/reports/standings/' . $filename;
    }
    return null;
}

function escapeHtml(string $text): string
{
    return htmlspecialchars($text, ENT_QUOTES | ENT_SUBSTITUTE, 'UTF-8');
}
?>
<!doctype html>
<html lang="en">
<head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <title>Avatars online - ClassicShores</title>
    <link rel="stylesheet" href="/styles.css">
    <link rel="icon" type="image/png" href="/images/favicon.png">
</head>
<body>
    <main>
        <div id="outercontainer">
            <h1 class="title">Classic Shores</h1>
            <hr class="title-divider">
            <?php require __DIR__ . '/navbar.php'; ?>
            <div id="playersdiv" class="players-panel">
                <?php if ($avatars === null): ?>
                    <p class="players-summary">The online list is unavailable. Please try again shortly.</p>
                <?php elseif (count($avatars) === 0): ?>
                    <p class="players-summary">No avatars are currently online.</p>
                <?php else: ?>
                    <p class="players-summary"><?= count($avatars) ?> <?= count($avatars) === 1 ? 'avatar is' : 'avatars are' ?> currently online.</p>
                    <ul class="players-list">
                        <?php foreach ($avatars as $avatar): ?>
                            <?php
                            $profileUrl = avatarProfileUrl($avatar);
                            $flagUrl = avatarFlagUrl($avatar);
                            ?>
                            <li class="players-item">
                                <span class="players-identity">
                                    <?php if ($flagUrl !== null): ?>
                                        <img class="players-flag" src="<?= escapeHtml($flagUrl) ?>" alt="">
                                    <?php else: ?>
                                        <span class="players-flag players-flag--empty" aria-hidden="true"></span>
                                    <?php endif; ?>
                                    <?php if ($profileUrl !== null): ?>
                                        <a class="players-name" href="<?= escapeHtml($profileUrl) ?>"><?= escapeHtml($avatar->name) ?></a>
                                    <?php else: ?>
                                        <span class="players-name"><?= escapeHtml($avatar->name) ?></span>
                                    <?php endif; ?>
                                </span>
                                <?php if ($avatar->afk): ?>
                                    <span class="players-badge players-badge--afk">AFK</span>
                                <?php endif; ?>
                            </li>
                        <?php endforeach; ?>
                    </ul>
                <?php endif; ?>
                <p class="players-hint">Click name to visit avatar page &middot; Refresh to check again</p>
                <p class="players-nav"><a href="/">Home</a> &middot; <a href="/avatars">All avatars</a></p>
            </div>
        </div>
    </main>
</body>
</html>
