<?php
declare(strict_types=1);

header('Content-Type: text/html; charset=UTF-8');

const STANDINGS_JSON_PATH = '/var/lib/openshores/reports/standings/standings.json';

function standingsEscape(string $text): string
{
    return htmlspecialchars($text, ENT_QUOTES | ENT_SUBSTITUTE, 'UTF-8');
}

function standingsFormatTimestamp(string $iso): string
{
    try {
        $dt = new DateTimeImmutable($iso);
        return $dt->setTimezone(new DateTimeZone('UTC'))->format('M j, Y H:i \U\T\C');
    } catch (Throwable $e) {
        return $iso;
    }
}

/**
 * Clamp arbitrary flag dimensions to a square bounding box while preserving aspect ratio.
 *
 * @return array{width: int, height: int}
 */
function standingsClampFlagSize(int $width, int $height, int $maxSize): array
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

function standingsValidFlagFile(?array $flag): ?array
{
    if (!is_array($flag) || !isset($flag['file']) || !is_string($flag['file'])) {
        return null;
    }
    if (!preg_match('/^[A-Za-z0-9._-]+\.png$/', $flag['file'])) {
        return null;
    }
    return [
        'file' => $flag['file'],
        'width' => isset($flag['width']) && is_int($flag['width']) ? $flag['width'] : 0,
        'height' => isset($flag['height']) && is_int($flag['height']) ? $flag['height'] : 0,
    ];
}

function standingsLoadReport(): ?array
{
    if (!is_file(STANDINGS_JSON_PATH)) {
        return null;
    }
    $raw = @file_get_contents(STANDINGS_JSON_PATH);
    if (!is_string($raw) || $raw === '') {
        return null;
    }
    $decoded = json_decode($raw, true);
    if (!is_array($decoded)
        || ($decoded['schemaVersion'] ?? null) !== 1
        || !isset($decoded['generatedAt'], $decoded['summary'], $decoded['totals'], $decoded['standings'])
        || !is_string($decoded['generatedAt'])
        || !is_array($decoded['summary'])
        || !is_array($decoded['totals'])
        || !is_array($decoded['standings'])) {
        return null;
    }
    return $decoded;
}

function standingsRenderRows(array $nodes, int $depth = 0, ?int $parentEmpireId = null): string
{
    $html = '';
    foreach ($nodes as $node) {
        if (!is_array($node)) {
            continue;
        }
        $empireId = isset($node['empireId']) && is_int($node['empireId']) ? $node['empireId'] : 0;
        $name = isset($node['name']) && is_string($node['name']) ? $node['name'] : '';
        $relation = isset($node['relation']) && is_string($node['relation']) ? $node['relation'] : ($depth === 0 ? 'empire' : 'vassal');
        if (!in_array($relation, ['empire', 'ally', 'vassal'], true)) {
            $relation = $depth === 0 ? 'empire' : 'vassal';
        }
        $rank = isset($node['rank']) && is_int($node['rank']) ? $node['rank'] : null;
        $tribute = isset($node['tribute']) && is_int($node['tribute']) ? $node['tribute'] : 0;
        $scoreSystems = isset($node['scoreSystems']) && is_int($node['scoreSystems']) ? $node['scoreSystems'] : 0;
        $ownSystems = isset($node['ownSystems']) && is_int($node['ownSystems']) ? $node['ownSystems'] : 0;
        $subordinates = isset($node['subordinates']) && is_array($node['subordinates']) ? $node['subordinates'] : [];
        $flag = standingsValidFlagFile(isset($node['flag']) && is_array($node['flag']) ? $node['flag'] : null);
        $emperor = isset($node['emperor']) && is_array($node['emperor']) ? $node['emperor'] : null;
        $heirs = isset($node['heirs']) && is_array($node['heirs']) ? $node['heirs'] : [];

        $isSubordinate = $depth > 0;
        $flagMax = $isSubordinate ? 64 : 96;
        $rowClass = 'standings-row standings-row--' . $relation . ($isSubordinate ? ' standings-row--subordinate' : ' standings-row--top-level');
        $scoreClass = 'standings-cell standings-cell--score standings-score--' . $relation;

        $rowAttrs = ' class="' . $rowClass . '"'
            . ' data-empire-id="' . $empireId . '"'
            . ' data-relation="' . $relation . '"'
            . ' data-depth="' . $depth . '"'
            . ' data-tribute="' . $tribute . '"'
            . ' data-score-systems="' . $scoreSystems . '"'
            . ' data-own-systems="' . $ownSystems . '"';
        if ($rank !== null) {
            $rowAttrs .= ' data-rank="' . $rank . '"';
        }
        if ($parentEmpireId !== null) {
            $rowAttrs .= ' data-parent-empire-id="' . $parentEmpireId . '"';
        }

        $html .= '<tr' . $rowAttrs . ">\n";

        // Rank
        $html .= '<td class="standings-cell standings-cell--rank">';
        if ($rank !== null) {
            $html .= '<span class="standings-rank-number">' . number_format($rank) . '</span>';
        }
        $html .= "</td>\n";

        // Flag
        $html .= '<td class="standings-cell standings-cell--flag">';
        if ($flag !== null) {
            $scaled = standingsClampFlagSize($flag['width'], $flag['height'], $flagMax);
            $flagBoxClass = $isSubordinate ? 'standings-flag-box standings-flag-box--subordinate' : 'standings-flag-box standings-flag-box--empire';
            $html .= '<div class="' . $flagBoxClass . '">'
                . '<img class="standings-flag" src="/reports/standings/' . rawurlencode($flag['file']) . '"'
                . ' width="' . $scaled['width'] . '" height="' . $scaled['height'] . '"'
                . ' alt="' . standingsEscape($name) . ' Flag">'
                . '</div>';
        }
        $html .= "</td>\n";

        // Name
        $html .= '<td class="standings-cell standings-cell--name" style="--standings-depth: ' . $depth . ';">';
        if ($isSubordinate) {
            $marker = $relation === 'ally' ? '+' : '-';
            $markerLabel = $relation === 'ally' ? 'Ally' : 'Vassal';
            $html .= '<span class="standings-relation-marker standings-relation-marker--' . $relation . '" title="' . $markerLabel . '">' . $marker . '</span> ';
        }
        $html .= '<span class="standings-empire-name">' . standingsEscape($name) . '</span>';
        $html .= "</td>\n";

        // Leadership (plain text matching original -standings output; IDs preserved in data attributes)
        $html .= '<td class="standings-cell standings-cell--leadership">';
        if ($emperor !== null && isset($emperor['name']) && is_string($emperor['name']) && $emperor['name'] !== '') {
            $empIdAttr = (isset($emperor['id']) && is_string($emperor['id']))
                ? ' data-avatar-id="' . standingsEscape($emperor['id']) . '"'
                : '';
            $html .= '<div class="standings-emperor"' . $empIdAttr . '>' . standingsEscape($emperor['name']) . '</div>';
        }
        if (count($heirs) > 0) {
            $html .= '<ul class="standings-heirs">';
            foreach ($heirs as $heir) {
                if (!is_array($heir) || !isset($heir['name']) || !is_string($heir['name']) || $heir['name'] === '') {
                    continue;
                }
                $heirIdAttr = (isset($heir['id']) && is_string($heir['id']))
                    ? ' data-avatar-id="' . standingsEscape($heir['id']) . '"'
                    : '';
                $html .= '<li class="standings-heir"' . $heirIdAttr . '>' . standingsEscape($heir['name']) . '</li>';
            }
            $html .= '</ul>';
        }
        $html .= "</td>\n";

        // Score (Solar Systems)
        $html .= '<td class="' . $scoreClass . '">';
        $html .= '<span class="standings-score-total">' . number_format($scoreSystems) . '</span>';
        if (count($subordinates) > 0 && $scoreSystems !== $ownSystems) {
            $html .= '<span class="standings-score-own" title="Own solar systems">' . number_format($ownSystems) . '</span>';
        }
        $html .= "</td>\n";

        $html .= "</tr>\n";

        if (count($subordinates) > 0) {
            $html .= standingsRenderRows($subordinates, $depth + 1, $empireId);
        }
    }
    return $html;
}

$report = standingsLoadReport();
if ($report === null) {
    http_response_code(503);
    header('Cache-Control: no-store');
} else {
    header('Cache-Control: public, max-age=60');
}

$totalLabels = [
    'avatars' => 'Avatars',
    'officers' => 'Officers',
    'crew' => 'Crew',
    'troops' => 'Troops',
    'passengers' => 'Passengers',
    'workers' => 'Workers',
    'indigenous' => 'Indigenous',
    'spacecraft' => 'Spacecraft',
    'vehicles' => 'Vehicles',
    'cities' => 'Cities',
    'buildings' => 'Buildings',
    'asteroids' => 'Asteroids',
    'solarSystems' => 'Solar Systems',
    'sectors' => 'Sectors',
    'galaxies' => 'Galaxies',
    'universe' => 'Universe',
];
?>
<!doctype html>
<html lang="en">
<head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <title>Empire Standings - ClassicShores</title>
    <link rel="stylesheet" href="/styles.css">
    <link rel="icon" type="image/png" href="/images/favicon.png">
</head>
<body id="standings-page" class="standings-page">
    <main>
        <div id="outercontainer">
            <h1 class="title">Classic Shores</h1>
            <hr class="title-divider">
            <?php require __DIR__ . '/navbar.php'; ?>

            <?php if ($report === null): ?>
                <section id="standings-content" class="standings-panel standings-panel--unavailable">
                    <header id="standings-header" class="report-header">
                        <h2 class="report-title">Empire Standings</h2>
                    </header>
                    <p class="report-empty">Empire standings are currently unavailable. Please try again shortly.</p>
                </section>
            <?php else: ?>
                <?php
                $generatedAt = $report['generatedAt'];
                $summary = $report['summary'];
                $totals = $report['totals'];
                $standings = $report['standings'];
                $rankedEmpires = isset($summary['rankedEmpires']) && is_int($summary['rankedEmpires']) ? $summary['rankedEmpires'] : 0;
                $totalEmpires = isset($summary['totalEmpires']) && is_int($summary['totalEmpires']) ? $summary['totalEmpires'] : 0;
                ?>
                <section id="standings-content" class="standings-panel" data-generated-at="<?= standingsEscape($generatedAt) ?>">
                    <div id="standings-layout" class="standings-layout">
                        <div id="standings-main" class="standings-main">
                            <header id="standings-header" class="report-header">
                                <h2 class="report-title">Empire Standings</h2>
                                <p class="report-timestamp">
                                    <time id="standings-generated-at" datetime="<?= standingsEscape($generatedAt) ?>">Generated at: <?= standingsEscape(standingsFormatTimestamp($generatedAt)) ?></time>
                                </p>
                                <div class="standings-header-actions">
                                <button type="button"
                                    id="standings-sidebar-toggle"
                                    class="standings-sidebar-toggle"
                                    aria-controls="standings-sidebar"
                                    aria-expanded="true"
                                    aria-label="Hide summary"
                                    title="Hide summary"></button>
                                </div>
                            </header>

                            <table id="standings-table" class="standings-table">
                                <thead>
                                    <tr class="standings-header-row">
                                        <th scope="col" class="standings-col standings-col--rank"></th>
                                        <th scope="col" class="standings-col standings-col--flag">Flag</th>
                                        <th scope="col" class="standings-col standings-col--name">Name</th>
                                        <th scope="col" class="standings-col standings-col--leadership">Leadership</th>
                                        <th scope="col" class="standings-col standings-col--score">Solar Systems</th>
                                    </tr>
                                </thead>
                                <tbody id="standings-tbody">
                                    <?php if (count($standings) === 0): ?>
                                        <tr class="standings-empty-row">
                                            <td colspan="5" class="standings-empty">No ranked empires yet.</td>
                                        </tr>
                                    <?php else: ?>
                                        <?= standingsRenderRows($standings) ?>
                                    <?php endif; ?>
                                </tbody>
                            </table>
                        </div>

                        <aside id="standings-sidebar" class="standings-sidebar">
                            <section id="standings-summary" class="sidebar-card standings-summary">
                                <h3 class="sidebar-card-title">Rank Summary</h3>
                                <dl class="standings-summary-counts">
                                    <div class="standings-summary-row" data-metric="rankedEmpires">
                                        <dt>Ranked Empires</dt>
                                        <dd><?= number_format($rankedEmpires) ?></dd>
                                    </div>
                                    <div class="standings-summary-row" data-metric="totalEmpires">
                                        <dt>Total Empires</dt>
                                        <dd><?= number_format($totalEmpires) ?></dd>
                                    </div>
                                </dl>
                                <p class="standings-summary-note">
                                    To be ranked, an empire must have an
                                    <a class="standings-wiki-link" href="https://hazeron.com/wiki/index.php/Capital_City">empire capital city</a>.
                                    It must also have cities or bases in at least two solar systems.
                                </p>
                                <p class="standings-summary-note">
                                    Allies (+) and vassals (-) are indented beneath their sworn empire to show their contribution.
                                    The score is not necessarily the sum of the system counts because systems can be shared by more than one empire.
                                </p>
                            </section>

                            <section id="universe-totals" class="sidebar-card universe-totals">
                                <h3 class="sidebar-card-title">Universe Totals</h3>
                                <dl id="universe-totals-list" class="universe-totals-list">
                                    <?php foreach ($totalLabels as $key => $label): ?>
                                        <?php $val = isset($totals[$key]) && is_int($totals[$key]) ? $totals[$key] : 0; ?>
                                        <div class="universe-total-row" data-metric="<?= standingsEscape($key) ?>">
                                            <dt class="universe-total-label"><?= standingsEscape($label) ?></dt>
                                            <dd class="universe-total-value"><?= number_format($val) ?></dd>
                                        </div>
                                    <?php endforeach; ?>
                                </dl>
                            </section>
                        </aside>
                    </div>
                </section>
            <?php endif; ?>
        </div>
    </main>
    <script>
    (function () {
        var layout = document.getElementById('standings-layout');
        var sidebar = document.getElementById('standings-sidebar');
        var button = document.getElementById('standings-sidebar-toggle');
        if (!layout || !sidebar || !button) {
            return;
        }
        button.addEventListener('click', function () {
            var hidden = !layout.classList.contains('standings-layout--sidebar-hidden');
            layout.classList.toggle('standings-layout--sidebar-hidden', hidden);
            sidebar.hidden = hidden;
            button.setAttribute('aria-expanded', hidden ? 'false' : 'true');
            var label = hidden ? 'Show summary' : 'Hide summary';
            button.setAttribute('aria-label', label);
            button.setAttribute('title', label);
        });
    })();
    </script>
</body>
</html>
