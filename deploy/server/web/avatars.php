<?php
declare(strict_types=1);

header('Content-Type: text/html; charset=UTF-8');

const AVATARS_DIR = '/var/lib/openshores/reports/avatars';
const AVATARS_INDEX_PATH = AVATARS_DIR . '/avatars.json';

function avatarsEscape(string $text): string
{
    return htmlspecialchars($text, ENT_QUOTES | ENT_SUBSTITUTE, 'UTF-8');
}

function avatarsFormatTimestamp(string $iso): string
{
    try {
        $dt = new DateTimeImmutable($iso);
        return $dt->setTimezone(new DateTimeZone('UTC'))->format('M j, Y H:i \U\T\C');
    } catch (Throwable $e) {
        return $iso;
    }
}

function avatarsValidImageFile(?string $file): ?string
{
    if (!is_string($file) || !preg_match('/^[A-Za-z0-9._-]+\.png$/', $file)) {
        return null;
    }
    return $file;
}

function avatarsValidFlag(?array $flag): ?array
{
    if (!is_array($flag)) {
        return null;
    }
    $file = avatarsValidImageFile(isset($flag['file']) && is_string($flag['file']) ? $flag['file'] : null);
    if ($file === null) {
        return null;
    }
    return [
        'file' => $file,
        'width' => isset($flag['width']) && is_int($flag['width']) ? $flag['width'] : 0,
        'height' => isset($flag['height']) && is_int($flag['height']) ? $flag['height'] : 0,
    ];
}

/**
 * Clamp arbitrary flag dimensions to a square bounding box while preserving aspect ratio.
 *
 * @return array{width: int, height: int}
 */
function avatarsClampFlagSize(int $width, int $height, int $maxSize): array
{
    if ($width <= 0 || $height <= 0) {
        return ['width' => $maxSize, 'height' => $maxSize];
    }
    if ($height >= $width) {
        $scaledWidth = max(1, intdiv($maxSize * $width, $height));
        return ['width' => $scaledWidth, 'height' => $maxSize];
    }
    $scaledHeight = max(1, intdiv($maxSize * $height, $width));
    return ['width' => $maxSize, 'height' => $scaledHeight];
}

/**
 * Preserve legacy profile flag sizing: double small flags (< 128px on longest side) while keeping aspect ratio.
 *
 * @return array{width: int, height: int}
 */
function avatarsProfileFlagSize(int $width, int $height): array
{
    if ($width <= 0 || $height <= 0) {
        return ['width' => 128, 'height' => 128];
    }
    if ($width > $height) {
        if ($width < 128) {
            return ['width' => $width * 2, 'height' => $height * 2];
        }
        return avatarsClampFlagSize($width, $height, 128);
    }
    if ($height < 128) {
        return ['width' => $width * 2, 'height' => $height * 2];
    }
    return avatarsClampFlagSize($width, $height, 128);
}

function avatarsNormalizeLineage(string $lineage): string
{
    return in_array($lineage, ['highborn', 'demiavatar', 'avatar'], true) ? $lineage : 'avatar';
}

function avatarsLineageLabel(string $lineage): string
{
    if ($lineage === 'highborn') {
        return 'Highborn';
    }
    if ($lineage === 'demiavatar') {
        return 'Demiavatar';
    }
    return 'Avatar';
}

function avatarsLoadJson(string $path): ?array
{
    if (!is_file($path)) {
        return null;
    }
    $raw = @file_get_contents($path);
    if (!is_string($raw) || $raw === '') {
        return null;
    }
    $decoded = json_decode($raw, true);
    if (!is_array($decoded) || ($decoded['schemaVersion'] ?? null) !== 1) {
        return null;
    }
    return $decoded;
}

$requestPath = (string)(parse_url((string)($_SERVER['REQUEST_URI'] ?? '/avatars'), PHP_URL_PATH) ?? '/avatars');
$profileId = null;
if (preg_match('#^/avatars/([A-Za-z0-9_-]+)/?$#', $requestPath, $match) === 1) {
    $profileId = $match[1];
}

$view = 'name';
if ($profileId === null && (string)($_GET['view'] ?? '') === 'empire') {
    $view = 'empire';
}

$mode = $profileId !== null ? 'profile' : 'directory';
$indexData = null;
$profileData = null;
$notFound = false;
$unavailable = false;

if ($mode === 'profile') {
    $profilePath = AVATARS_DIR . '/p' . $profileId . '.json';
    if (!is_file($profilePath)) {
        $notFound = true;
        http_response_code(404);
        header('Cache-Control: public, max-age=15');
    } else {
        $profileData = avatarsLoadJson($profilePath);
        if ($profileData === null
            || !isset($profileData['id'], $profileData['name'], $profileData['nameWithTitle'], $profileData['biology'], $profileData['bounties'])
            || !is_string($profileData['id'])
            || !is_string($profileData['name'])
            || !is_string($profileData['nameWithTitle'])
            || !is_array($profileData['biology'])
            || !is_array($profileData['bounties'])) {
            $profileData = null;
            $unavailable = true;
            http_response_code(503);
            header('Cache-Control: no-store');
        } else {
            header('Cache-Control: public, max-age=60');
        }
    }
} else {
    $indexData = avatarsLoadJson(AVATARS_INDEX_PATH);
    if ($indexData === null
        || !isset($indexData['generatedAt'], $indexData['empires'], $indexData['avatars'])
        || !is_string($indexData['generatedAt'])
        || !is_array($indexData['empires'])
        || !is_array($indexData['avatars'])) {
        $indexData = null;
        $unavailable = true;
        http_response_code(503);
        header('Cache-Control: no-store');
    } else {
        header('Cache-Control: public, max-age=60');
    }
}

if ($mode === 'profile') {
    if ($profileData !== null) {
        $pageTitle = $profileData['name'] . ' - Avatars - ClassicShores';
    } elseif ($notFound) {
        $pageTitle = 'Avatar Not Found - ClassicShores';
    } else {
        $pageTitle = 'Avatar Profile - ClassicShores';
    }
    $bodyId = 'avatar-profile-page';
    $bodyClass = 'avatars-page avatars-page--profile';
} else {
    $pageTitle = ($view === 'empire' ? 'Avatars by Empire' : 'Avatars') . ' - ClassicShores';
    $bodyId = 'avatars-page';
    $bodyClass = 'avatars-page ' . ($view === 'empire' ? 'avatars-page--by-empire' : 'avatars-page--by-name');
}
?>
<!doctype html>
<html lang="en">
<head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <title><?= avatarsEscape($pageTitle) ?></title>
    <link rel="stylesheet" href="/styles.css">
    <link rel="icon" type="image/png" href="/images/favicon.png">
</head>
<body id="<?= $bodyId ?>" class="<?= $bodyClass ?>">
    <main>
        <div id="outercontainer">
            <h1 class="title">Classic Shores</h1>
            <hr class="title-divider">
            <?php require __DIR__ . '/navbar.php'; ?>

            <?php if ($mode === 'directory'): ?>
                <?php if ($unavailable || $indexData === null): ?>
                    <section id="avatars-directory" class="avatars-panel avatars-panel--unavailable">
                        <header id="avatars-header" class="report-header">
                            <h2 class="report-title">Avatars</h2>
                        </header>
                        <p class="report-empty">The avatar directory is currently unavailable. Please try again shortly.</p>
                    </section>
                <?php else: ?>
                    <?php
                    $generatedAt = $indexData['generatedAt'];
                    $empiresMap = $indexData['empires'];
                    $avatars = $indexData['avatars'];
                    ?>
                    <section id="avatars-directory"
                             class="avatars-panel"
                             data-view="<?= avatarsEscape($view) ?>"
                             data-generated-at="<?= avatarsEscape($generatedAt) ?>"
                             data-avatar-count="<?= count($avatars) ?>">
                        <header id="avatars-header" class="report-header">
                            <h2 class="report-title">Avatars</h2>
                            <p class="report-timestamp">
                                <time id="avatars-generated-at" datetime="<?= avatarsEscape($generatedAt) ?>">Generated at: <?= avatarsEscape(avatarsFormatTimestamp($generatedAt)) ?></time>
                            </p>
                            <nav id="avatars-view-nav" class="avatars-view-nav" aria-label="Avatar directory view">
                                <a class="avatars-view-link<?= $view === 'name' ? ' avatars-view-link--active' : '' ?>"
                                   href="/avatars"<?= $view === 'name' ? ' aria-current="page"' : '' ?>>By Name</a>
                                <a class="avatars-view-link<?= $view === 'empire' ? ' avatars-view-link--active' : '' ?>"
                                   href="/avatars?view=empire"<?= $view === 'empire' ? ' aria-current="page"' : '' ?>>By Empire</a>
                            </nav>
                            <?php if ($view === 'name' && count($avatars) > 0): ?>
                                <div class="avatars-search-wrap">
                                    <input type="search"
                                           id="avatars-search"
                                           class="avatars-search-input"
                                           placeholder="Search by name or ID..."
                                           aria-label="Search avatars by name or ID"
                                           autocomplete="off">
                                </div>
                            <?php endif; ?>
                        </header>

                        <?php if ($view === 'name'): ?>
                            <?php if (count($avatars) === 0): ?>
                                <p class="report-empty">No avatars found.</p>
                            <?php else: ?>
                                <table id="avatar-list" class="avatar-list avatar-list--by-name">
                                    <thead>
                                        <tr class="avatar-header-row">
                                            <th scope="col" class="avatar-col avatar-col--flag">Flag</th>
                                            <th scope="col" class="avatar-col avatar-col--name">Avatar</th>
                                            <th scope="col" class="avatar-col avatar-col--id">ID</th>
                                        </tr>
                                    </thead>
                                    <tbody id="avatar-list-tbody">
                                        <?php foreach ($avatars as $avatar): ?>
                                            <?php
                                            if (!is_array($avatar) || !isset($avatar['id'], $avatar['name']) || !is_string($avatar['id']) || !is_string($avatar['name'])) {
                                                continue;
                                            }
                                            $avId = $avatar['id'];
                                            $avName = $avatar['name'];
                                            $empireId = isset($avatar['empireId']) && is_int($avatar['empireId']) ? $avatar['empireId'] : null;
                                            $lineage = avatarsNormalizeLineage(isset($avatar['lineage']) && is_string($avatar['lineage']) ? $avatar['lineage'] : 'avatar');
                                            $hasSelfie = !empty($avatar['hasSelfie']);
                                            $empire = ($empireId !== null && isset($empiresMap[(string)$empireId]) && is_array($empiresMap[(string)$empireId]))
                                                ? $empiresMap[(string)$empireId]
                                                : null;
                                            $empireName = ($empire !== null && isset($empire['name']) && is_string($empire['name'])) ? $empire['name'] : '';
                                            $flag = ($empire !== null && isset($empire['flag']) && is_array($empire['flag'])) ? avatarsValidFlag($empire['flag']) : null;
                                            ?>
                                            <tr class="avatar-row avatar-row--<?= $lineage ?>"
                                                data-avatar-id="<?= avatarsEscape($avId) ?>"
                                                data-avatar-name="<?= avatarsEscape($avName) ?>"
                                                data-empire-id="<?= $empireId !== null ? $empireId : '' ?>"
                                                data-lineage="<?= $lineage ?>"
                                                data-has-selfie="<?= $hasSelfie ? '1' : '0' ?>">
                                                <td class="avatar-cell avatar-cell--flag">
                                                    <?php if ($flag !== null): ?>
                                                        <?php $scaled = avatarsClampFlagSize($flag['width'], $flag['height'], 32); ?>
                                                        <div class="avatar-flag-box">
                                                            <img class="avatar-flag"
                                                                 src="/reports/avatars/<?= rawurlencode($flag['file']) ?>"
                                                                 width="<?= $scaled['width'] ?>"
                                                                 height="<?= $scaled['height'] ?>"
                                                                 title="<?= avatarsEscape($empireName) ?>"
                                                                 alt="<?= avatarsEscape($empireName) ?> Flag">
                                                        </div>
                                                    <?php endif; ?>
                                                </td>
                                                <td class="avatar-cell avatar-cell--name">
                                                    <a class="avatar-link" href="/avatars/<?= rawurlencode($avId) ?>"><?= avatarsEscape($avName) ?></a>
                                                </td>
                                                <td class="avatar-cell avatar-cell--id">
                                                    <span class="avatar-id avatar-lineage--<?= $lineage ?>"><?= avatarsEscape($avId) ?></span>
                                                </td>
                                            </tr>
                                        <?php endforeach; ?>
                                        <tr id="avatars-search-empty" class="avatar-empty-row" hidden>
                                            <td colspan="3" class="report-empty">No matching avatars.</td>
                                        </tr>
                                    </tbody>
                                </table>
                            <?php endif; ?>
                        <?php else: ?>
                            <?php
                            // Group affiliated avatars by empire (unaffiliated avatars omitted, matching original By Empire view).
                            $membersByEmpire = [];
                            foreach ($avatars as $avatar) {
                                if (!is_array($avatar) || !isset($avatar['id'], $avatar['name']) || !is_string($avatar['id']) || !is_string($avatar['name'])) {
                                    continue;
                                }
                                $empireId = isset($avatar['empireId']) && is_int($avatar['empireId']) ? $avatar['empireId'] : null;
                                if ($empireId === null) {
                                    continue;
                                }
                                $membersByEmpire[$empireId][] = $avatar;
                            }

                            $sortedEmpires = [];
                            foreach ($empiresMap as $emp) {
                                if (!is_array($emp) || !isset($emp['id'], $emp['name']) || !is_int($emp['id']) || !is_string($emp['name'])) {
                                    continue;
                                }
                                if (empty($membersByEmpire[$emp['id']])) {
                                    continue;
                                }
                                $sortedEmpires[] = $emp;
                            }
                            usort($sortedEmpires, static function (array $a, array $b): int {
                                $cmp = strcmp($a['name'], $b['name']);
                                return $cmp !== 0 ? $cmp : ($a['id'] <=> $b['id']);
                            });
                            ?>
                            <?php if (count($sortedEmpires) === 0): ?>
                                <p class="report-empty">No empire-affiliated avatars found.</p>
                            <?php else: ?>
                                <div id="avatar-empire-groups" class="avatar-empire-groups">
                                    <?php foreach ($sortedEmpires as $emp): ?>
                                        <?php
                                        $empId = $emp['id'];
                                        $empName = $emp['name'];
                                        $flag = isset($emp['flag']) && is_array($emp['flag']) ? avatarsValidFlag($emp['flag']) : null;
                                        $members = $membersByEmpire[$empId];
                                        ?>
                                        <section class="avatar-empire-group"
                                                 data-empire-id="<?= $empId ?>"
                                                 data-empire-name="<?= avatarsEscape($empName) ?>"
                                                 data-member-count="<?= count($members) ?>">
                                            <header class="avatar-empire-header">
                                                <?php if ($flag !== null): ?>
                                                    <?php $scaled = avatarsClampFlagSize($flag['width'], $flag['height'], 128); ?>
                                                    <div class="avatar-empire-flag-box">
                                                        <img class="avatar-empire-flag"
                                                             src="/reports/avatars/<?= rawurlencode($flag['file']) ?>"
                                                             width="<?= $scaled['width'] ?>"
                                                             height="<?= $scaled['height'] ?>"
                                                             title="<?= avatarsEscape($empName) ?>"
                                                             alt="<?= avatarsEscape($empName) ?> Flag">
                                                    </div>
                                                <?php endif; ?>
                                                <h3 class="avatar-empire-name"><?= avatarsEscape($empName) ?></h3>
                                            </header>
                                            <table class="avatar-list avatar-list--empire-members">
                                                <tbody>
                                                    <?php foreach ($members as $avatar): ?>
                                                        <?php
                                                        $avId = $avatar['id'];
                                                        $avName = $avatar['name'];
                                                        $lineage = avatarsNormalizeLineage(isset($avatar['lineage']) && is_string($avatar['lineage']) ? $avatar['lineage'] : 'avatar');
                                                        $hasSelfie = !empty($avatar['hasSelfie']);
                                                        ?>
                                                        <tr class="avatar-row avatar-row--<?= $lineage ?>"
                                                            data-avatar-id="<?= avatarsEscape($avId) ?>"
                                                            data-avatar-name="<?= avatarsEscape($avName) ?>"
                                                            data-empire-id="<?= $empId ?>"
                                                            data-lineage="<?= $lineage ?>"
                                                            data-has-selfie="<?= $hasSelfie ? '1' : '0' ?>">
                                                            <td class="avatar-cell avatar-cell--name">
                                                                <a class="avatar-link" href="/avatars/<?= rawurlencode($avId) ?>"><?= avatarsEscape($avName) ?></a>
                                                            </td>
                                                            <td class="avatar-cell avatar-cell--id">
                                                                <span class="avatar-id avatar-lineage--<?= $lineage ?>"><?= avatarsEscape($avId) ?></span>
                                                            </td>
                                                        </tr>
                                                    <?php endforeach; ?>
                                                </tbody>
                                            </table>
                                        </section>
                                    <?php endforeach; ?>
                                </div>
                            <?php endif; ?>
                        <?php endif; ?>
                    </section>
                <?php endif; ?>
            <?php else: ?>
                <?php if ($notFound): ?>
                    <section id="avatar-profile" class="avatars-panel avatars-panel--not-found">
                        <nav id="avatar-breadcrumb" class="avatar-breadcrumb">
                            <a href="/avatars">&larr; Back to Avatars</a>
                        </nav>
                        <header class="report-header">
                            <h2 class="report-title">Avatar Not Found</h2>
                        </header>
                        <p class="report-empty">No profile was found for avatar ID <code><?= avatarsEscape((string)$profileId) ?></code>.</p>
                    </section>
                <?php elseif ($unavailable || $profileData === null): ?>
                    <section id="avatar-profile" class="avatars-panel avatars-panel--unavailable">
                        <nav id="avatar-breadcrumb" class="avatar-breadcrumb">
                            <a href="/avatars">&larr; Back to Avatars</a>
                        </nav>
                        <header class="report-header">
                            <h2 class="report-title">Avatar Profile Unavailable</h2>
                        </header>
                        <p class="report-empty">This avatar profile is temporarily unavailable. Please try again shortly.</p>
                    </section>
                <?php else: ?>
                    <?php
                    // Render only currently public profile sections; extended fields (home, activity,
                    // skills, vitals, family, economy, stats) remain in the private JSON for now.
                    $avId = $profileData['id'];
                    $avName = $profileData['name'];
                    $nameWithTitle = $profileData['nameWithTitle'];
                    $generatedAt = isset($profileData['generatedAt']) && is_string($profileData['generatedAt']) ? $profileData['generatedAt'] : '';
                    $currencySymbol = isset($profileData['currencySymbol']) && is_string($profileData['currencySymbol']) ? $profileData['currencySymbol'] : '';
                    $selfieFile = avatarsValidImageFile(isset($profileData['selfie']) && is_string($profileData['selfie']) ? $profileData['selfie'] : null);
                    $berthShip = (isset($profileData['berth']['shipName']) && is_string($profileData['berth']['shipName']) && $profileData['berth']['shipName'] !== '')
                        ? $profileData['berth']['shipName']
                        : null;

                    $bio = $profileData['biology'];
                    $lineage = avatarsNormalizeLineage(isset($bio['lineage']) && is_string($bio['lineage']) ? $bio['lineage'] : 'avatar');
                    $dnaDesc = isset($bio['dnaDescription']) && is_string($bio['dnaDescription']) ? $bio['dnaDescription'] : '';
                    $speciesName = (isset($bio['speciesName']) && is_string($bio['speciesName']) && $bio['speciesName'] !== '') ? $bio['speciesName'] : null;
                    $createdAt = isset($bio['createdAt']) && is_string($bio['createdAt']) ? $bio['createdAt'] : '';
                    $gender = isset($bio['gender']) && is_string($bio['gender']) ? $bio['gender'] : '';
                    $handedness = (isset($bio['handedness']) && $bio['handedness'] === 'left') ? 'Left-handed' : 'Right-handed';

                    $bounties = $profileData['bounties'];
                    $activeBounties = isset($bounties['active']) && is_array($bounties['active']) ? $bounties['active'] : [];
                    $totalActiveBounty = isset($bounties['totalActive']) && is_numeric($bounties['totalActive']) ? (float)$bounties['totalActive'] : 0.0;
                    $headsRedeemed = isset($bounties['headsRedeemed']) && is_int($bounties['headsRedeemed']) ? $bounties['headsRedeemed'] : 0;
                    $bountyCollected = isset($bounties['bountyCollected']) && is_numeric($bounties['bountyCollected']) ? (float)$bounties['bountyCollected'] : 0.0;
                    $headsRedeemedByOthers = isset($bounties['headsRedeemedByOthers']) && is_int($bounties['headsRedeemedByOthers']) ? $bounties['headsRedeemedByOthers'] : 0;
                    $bountyGranted = isset($bounties['bountyGranted']) && is_numeric($bounties['bountyGranted']) ? (float)$bounties['bountyGranted'] : 0.0;
                    $showBounties = count($activeBounties) > 0 || $headsRedeemed > 0 || $headsRedeemedByOthers > 0;

                    $empire = isset($profileData['empire']) && is_array($profileData['empire']) ? $profileData['empire'] : null;
                    $empireIdAttr = ($empire !== null && isset($empire['id']) && is_int($empire['id'])) ? (string)$empire['id'] : '';
                    ?>
                    <article id="avatar-profile"
                             class="avatar-profile"
                             data-avatar-id="<?= avatarsEscape($avId) ?>"
                             data-empire-id="<?= avatarsEscape($empireIdAttr) ?>"
                             data-lineage="<?= $lineage ?>"
                             data-generated-at="<?= avatarsEscape($generatedAt) ?>">
                        <nav id="avatar-breadcrumb" class="avatar-breadcrumb">
                            <a href="/avatars">&larr; Back to Avatars</a>
                        </nav>

                        <section id="avatar-section-bio" class="avatar-section avatar-section--bio">
                            <header class="avatar-section-header">
                                <h2 class="avatar-section-title">Avatar</h2>
                            </header>
                            <div class="avatar-bio-layout">
                                <div class="avatar-bio-details">
                                    <h3 id="avatar-name" class="avatar-display-name">
                                        <span class="avatar-title-name"><?= avatarsEscape($nameWithTitle) ?></span>
                                        <span class="avatar-profile-id avatar-lineage--<?= $lineage ?>"><?= avatarsEscape($avId) ?></span>
                                    </h3>
                                    <?php if ($berthShip !== null): ?>
                                        <dl class="avatar-fields">
                                            <div class="avatar-field" data-field="berth">
                                                <dt class="avatar-field-label">Berthed Aboard</dt>
                                                <dd class="avatar-field-value"><?= avatarsEscape($berthShip) ?></dd>
                                            </div>
                                        </dl>
                                    <?php endif; ?>
                                </div>
                                <?php if ($selfieFile !== null): ?>
                                    <figure id="avatar-selfie" class="avatar-selfie-wrap">
                                        <img class="avatar-selfie"
                                             src="/reports/avatars/<?= rawurlencode($selfieFile) ?>"
                                             alt="<?= avatarsEscape($avName) ?> portrait">
                                    </figure>
                                <?php endif; ?>
                            </div>
                        </section>

                        <?php if ($showBounties): ?>
                            <section id="avatar-section-bounties" class="avatar-section avatar-section--bounties">
                                <header class="avatar-section-header">
                                    <h2 class="avatar-section-title">Bounties</h2>
                                </header>
                                <?php if ($headsRedeemed > 0 || $headsRedeemedByOthers > 0): ?>
                                    <dl class="avatar-fields avatar-bounty-summary">
                                        <?php if ($headsRedeemed > 0): ?>
                                            <div class="avatar-field" data-field="headsRedeemed">
                                                <dt class="avatar-field-label">Heads Redeemed</dt>
                                                <dd class="avatar-field-value"><?= number_format($headsRedeemed) ?></dd>
                                            </div>
                                            <div class="avatar-field" data-field="bountyCollected">
                                                <dt class="avatar-field-label">Bounty Collected</dt>
                                                <dd class="avatar-field-value"><?= number_format($bountyCollected, 0) . avatarsEscape($currencySymbol) ?></dd>
                                            </div>
                                        <?php endif; ?>
                                        <?php if ($headsRedeemedByOthers > 0): ?>
                                            <div class="avatar-field" data-field="headsRedeemedByOthers">
                                                <dt class="avatar-field-label"><?= avatarsEscape($avName) ?> Heads Redeemed by Others</dt>
                                                <dd class="avatar-field-value"><?= number_format($headsRedeemedByOthers) ?></dd>
                                            </div>
                                            <div class="avatar-field" data-field="bountyGranted">
                                                <dt class="avatar-field-label">Bounty Collected from <?= avatarsEscape($avName) ?> <?= $headsRedeemedByOthers === 1 ? 'Head' : 'Heads' ?></dt>
                                                <dd class="avatar-field-value"><?= number_format($bountyGranted, 0) . avatarsEscape($currencySymbol) ?></dd>
                                            </div>
                                        <?php endif; ?>
                                    </dl>
                                <?php endif; ?>

                                <?php if (count($activeBounties) > 0): ?>
                                    <table id="avatar-bounties-table" class="avatar-bounties-table">
                                        <thead>
                                            <tr>
                                                <th scope="col" class="avatar-bounty-col avatar-bounty-col--amount">Amount</th>
                                                <th scope="col" class="avatar-bounty-col avatar-bounty-col--reason">Reason</th>
                                                <th scope="col" class="avatar-bounty-col avatar-bounty-col--poster">By Who</th>
                                                <th scope="col" class="avatar-bounty-col avatar-bounty-col--when">When</th>
                                            </tr>
                                        </thead>
                                        <tbody>
                                            <?php foreach ($activeBounties as $bounty): ?>
                                                <?php
                                                if (!is_array($bounty)) {
                                                    continue;
                                                }
                                                $amount = isset($bounty['amount']) && is_numeric($bounty['amount']) ? (float)$bounty['amount'] : 0.0;
                                                $reason = isset($bounty['reason']) && is_string($bounty['reason']) ? $bounty['reason'] : '';
                                                $posterId = isset($bounty['posterId']) && is_string($bounty['posterId']) ? $bounty['posterId'] : '';
                                                $posterName = isset($bounty['posterName']) && is_string($bounty['posterName']) ? $bounty['posterName'] : '';
                                                $posterHasProfile = !empty($bounty['posterHasProfile']) && preg_match('/^[A-Za-z0-9_-]+$/', $posterId) === 1;
                                                $postedAt = isset($bounty['postedAt']) && is_string($bounty['postedAt']) ? $bounty['postedAt'] : '';
                                                ?>
                                                <tr class="avatar-bounty-row" data-poster-id="<?= avatarsEscape($posterId) ?>">
                                                    <td class="avatar-bounty-cell avatar-bounty-cell--amount"><?= number_format($amount, 0) . avatarsEscape($currencySymbol) ?></td>
                                                    <td class="avatar-bounty-cell avatar-bounty-cell--reason"><?= avatarsEscape($reason) ?></td>
                                                    <td class="avatar-bounty-cell avatar-bounty-cell--poster">
                                                        <?php if ($posterHasProfile): ?>
                                                            <a class="avatar-link" href="/avatars/<?= rawurlencode($posterId) ?>">
                                                                <?= avatarsEscape($posterName) ?> <span class="avatar-bounty-poster-id"><?= avatarsEscape($posterId) ?></span>
                                                            </a>
                                                        <?php else: ?>
                                                            <?= avatarsEscape($posterName) ?> <span class="avatar-bounty-poster-id"><?= avatarsEscape($posterId) ?></span>
                                                        <?php endif; ?>
                                                    </td>
                                                    <td class="avatar-bounty-cell avatar-bounty-cell--when">
                                                        <time datetime="<?= avatarsEscape($postedAt) ?>">Generated at: <?= avatarsEscape(avatarsFormatTimestamp($postedAt)) ?></time>
                                                    </td>
                                                </tr>
                                            <?php endforeach; ?>
                                        </tbody>
                                        <?php if (count($activeBounties) > 1): ?>
                                            <tfoot>
                                                <tr class="avatar-bounty-total-row">
                                                    <td class="avatar-bounty-cell avatar-bounty-cell--amount"><?= number_format($totalActiveBounty, 0) . avatarsEscape($currencySymbol) ?></td>
                                                    <td class="avatar-bounty-cell avatar-bounty-cell--total-label" colspan="3">Total Active Bounty</td>
                                                </tr>
                                            </tfoot>
                                        <?php endif; ?>
                                    </table>
                                <?php endif; ?>
                            </section>
                        <?php endif; ?>

                        <section id="avatar-section-biology" class="avatar-section avatar-section--biology">
                            <header class="avatar-section-header">
                                <h2 class="avatar-section-title">Biology</h2>
                            </header>
                            <?php if ($dnaDesc !== ''): ?>
                                <h3 class="avatar-subsection-title" data-field="dnaDescription"><?= avatarsEscape($dnaDesc) ?></h3>
                            <?php endif; ?>
                            <dl class="avatar-fields">
                                <?php if ($speciesName !== null): ?>
                                    <div class="avatar-field" data-field="speciesName">
                                        <dt class="avatar-field-label">Species</dt>
                                        <dd class="avatar-field-value"><?= avatarsEscape($speciesName) ?></dd>
                                    </div>
                                <?php endif; ?>
                                <div class="avatar-field" data-field="lineage">
                                    <dt class="avatar-field-label">Lineage</dt>
                                    <dd class="avatar-field-value"><span class="avatar-lineage--<?= $lineage ?>"><?= avatarsEscape(avatarsLineageLabel($lineage)) ?></span></dd>
                                </div>
                                <?php if ($createdAt !== ''): ?>
                                    <div class="avatar-field" data-field="createdAt">
                                        <dt class="avatar-field-label"><?= $lineage === 'avatar' ? 'Decanted' : 'Born' ?></dt>
                                        <dd class="avatar-field-value">
                                            <time datetime="<?= avatarsEscape($createdAt) ?>"><?= avatarsEscape(avatarsFormatTimestamp($createdAt)) ?></time>
                                        </dd>
                                    </div>
                                <?php endif; ?>
                                <?php if ($gender !== ''): ?>
                                    <div class="avatar-field" data-field="gender">
                                        <dt class="avatar-field-label">Gender</dt>
                                        <dd class="avatar-field-value"><?= avatarsEscape($gender) ?></dd>
                                    </div>
                                <?php endif; ?>
                                <div class="avatar-field" data-field="handedness">
                                    <dt class="avatar-field-label">Handedness</dt>
                                    <dd class="avatar-field-value"><?= avatarsEscape($handedness) ?></dd>
                                </div>
                            </dl>
                        </section>

                        <?php if ($empire !== null): ?>
                            <?php
                            $empName = isset($empire['name']) && is_string($empire['name']) ? $empire['name'] : '';
                            $empFlag = isset($empire['flag']) && is_array($empire['flag']) ? avatarsValidFlag($empire['flag']) : null;
                            $empLeader = isset($empire['leader']) && is_array($empire['leader']) ? $empire['leader'] : null;
                            $reputation = isset($empire['reputation']) && is_int($empire['reputation']) ? $empire['reputation'] : 0;
                            ?>
                            <section id="avatar-section-empire" class="avatar-section avatar-section--empire" data-empire-id="<?= avatarsEscape($empireIdAttr) ?>">
                                <header class="avatar-section-header">
                                    <h2 class="avatar-section-title">Empire</h2>
                                </header>
                                <div class="avatar-empire-layout">
                                    <div class="avatar-empire-details">
                                        <h3 class="avatar-subsection-title" data-field="empireName"><?= avatarsEscape($empName) ?></h3>
                                        <dl class="avatar-fields">
                                            <div class="avatar-field" data-field="leader">
                                                <dt class="avatar-field-label">Leader</dt>
                                                <dd class="avatar-field-value">
                                                    <?php if ($empLeader !== null && isset($empLeader['nameWithTitle']) && is_string($empLeader['nameWithTitle'])): ?>
                                                        <?php
                                                        $leaderId = isset($empLeader['id']) && is_string($empLeader['id']) ? $empLeader['id'] : '';
                                                        $leaderHasProfile = !empty($empLeader['hasProfile']) && preg_match('/^[A-Za-z0-9_-]+$/', $leaderId) === 1;
                                                        ?>
                                                        <?php if ($leaderHasProfile): ?>
                                                            <a class="avatar-link" href="/avatars/<?= rawurlencode($leaderId) ?>"><?= avatarsEscape($empLeader['nameWithTitle']) ?></a>
                                                        <?php else: ?>
                                                            <?= avatarsEscape($empLeader['nameWithTitle']) ?>
                                                        <?php endif; ?>
                                                    <?php else: ?>
                                                        -
                                                    <?php endif; ?>
                                                </dd>
                                            </div>
                                            <div class="avatar-field" data-field="reputation">
                                                <dt class="avatar-field-label">Reputation</dt>
                                                <dd class="avatar-field-value"><?= number_format($reputation) ?></dd>
                                            </div>
                                        </dl>
                                    </div>
                                    <?php if ($empFlag !== null): ?>
                                        <?php $scaled = avatarsProfileFlagSize($empFlag['width'], $empFlag['height']); ?>
                                        <figure class="avatar-empire-flag-wrap">
                                            <img class="avatar-empire-flag"
                                                 src="/reports/avatars/<?= rawurlencode($empFlag['file']) ?>"
                                                 width="<?= $scaled['width'] ?>"
                                                 height="<?= $scaled['height'] ?>"
                                                 alt="<?= avatarsEscape($empName) ?> Flag">
                                        </figure>
                                    <?php endif; ?>
                                </div>
                            </section>
                        <?php endif; ?>
                    </article>
                <?php endif; ?>
            <?php endif; ?>
        </div>
    </main>
    <?php if ($mode === 'directory' && $view === 'name'): ?>
    <script>
    (() => {
        const input = document.getElementById('avatars-search');
        const tbody = document.getElementById('avatar-list-tbody');
        const emptyRow = document.getElementById('avatars-search-empty');
        if (!input || !tbody) return;

        const rows = tbody.querySelectorAll('.avatar-row');
        input.addEventListener('input', () => {
            const q = input.value.trim().toLowerCase();
            let visible = 0;
            for (const row of rows) {
                const name = (row.dataset.avatarName || '').toLowerCase();
                const id = (row.dataset.avatarId || '').toLowerCase();
                const match = !q || name.includes(q) || id.includes(q);
                row.hidden = !match;
                if (match) visible++;
            }
            if (emptyRow) emptyRow.hidden = visible > 0;
        });
    })();
    </script>
    <?php endif; ?>
</body>
</html>
