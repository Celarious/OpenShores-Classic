<?php
declare(strict_types=1);

require_once __DIR__ . '/news-common.php';

header('Content-Type: text/html; charset=UTF-8');
header('Cache-Control: no-store');
header('X-Robots-Tag: noindex, nofollow');

const NEWS_ADMIN_COOKIE = 'openshores_news_admin';
const NEWS_ADMIN_TTL = 43200; // 12 hours

$adminPassword = (string)getenv('AU_WEBMASTER_PASSWORD');
if ($adminPassword === '') {
    http_response_code(503);
    echo "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\"><title>News Admin</title></head><body>";
    echo "<h1>News Admin Unavailable</h1><p>AU_WEBMASTER_PASSWORD is not configured.</p></body></html>\n";
    exit;
}

function openshoresNewsAdminKey(string $adminPassword): string
{
    $internal = (string)getenv('AU_INTERNAL_SECRET');
    return hash('sha256', 'openshores-news-admin|' . $adminPassword . '|' . $internal, true);
}

function openshoresNewsAdminIsHttps(): bool
{
    if (!empty($_SERVER['HTTPS']) && strtolower((string)$_SERVER['HTTPS']) !== 'off') {
        return true;
    }
    $proto = strtolower(trim((string)($_SERVER['HTTP_X_FORWARDED_PROTO'] ?? '')));
    return $proto === 'https';
}

function openshoresNewsAdminSetCookie(string $value, int $expires): void
{
    setcookie(NEWS_ADMIN_COOKIE, $value, [
        'expires' => $expires,
        'path' => '/admin',
        'secure' => openshoresNewsAdminIsHttps(),
        'httponly' => true,
        'samesite' => 'Strict',
    ]);
}

function openshoresNewsAdminIssueToken(string $key): string
{
    $nonce = bin2hex(random_bytes(16));
    $exp = time() + NEWS_ADMIN_TTL;
    $payload = $nonce . '.' . $exp;
    $sig = hash_hmac('sha256', $payload, $key);
    return $payload . '.' . $sig;
}

function openshoresNewsAdminVerifyToken(string $token, string $key): bool
{
    $parts = explode('.', $token);
    if (count($parts) !== 3) {
        return false;
    }
    [$nonce, $expStr, $sig] = $parts;
    if (!ctype_xdigit($nonce) || !ctype_digit($expStr) || !ctype_xdigit($sig)) {
        return false;
    }
    if ((int)$expStr < time()) {
        return false;
    }
    $expected = hash_hmac('sha256', $nonce . '.' . $expStr, $key);
    return hash_equals($expected, $sig);
}

function openshoresNewsAdminCsrf(string $token, string $key): string
{
    return hash_hmac('sha256', 'csrf|' . $token, $key);
}

$signingKey = openshoresNewsAdminKey($adminPassword);
$cookieToken = (string)($_COOKIE[NEWS_ADMIN_COOKIE] ?? '');
$isAuthenticated = $cookieToken !== '' && openshoresNewsAdminVerifyToken($cookieToken, $signingKey);

$error = null;
$notice = null;
$draftTitle = '';
$draftSummary = '';
$draftBody = '';

if ($_SERVER['REQUEST_METHOD'] === 'POST') {
    $action = (string)($_POST['action'] ?? '');

    if ($action === 'login') {
        $submitted = (string)($_POST['password'] ?? '');
        if (hash_equals($adminPassword, $submitted)) {
            $newToken = openshoresNewsAdminIssueToken($signingKey);
            openshoresNewsAdminSetCookie($newToken, time() + NEWS_ADMIN_TTL);
            header('Location: /admin', true, 303);
            exit;
        }
        $error = 'Invalid password.';
    } elseif (!$isAuthenticated) {
        http_response_code(403);
        $error = 'Authentication required.';
    } else {
        $submittedCsrf = (string)($_POST['csrf'] ?? '');
        $expectedCsrf = openshoresNewsAdminCsrf($cookieToken, $signingKey);
        if (!hash_equals($expectedCsrf, $submittedCsrf)) {
            http_response_code(400);
            $error = 'Invalid form token. Please try again.';
        } elseif ($action === 'logout') {
            openshoresNewsAdminSetCookie('', time() - 3600);
            header('Location: /admin', true, 303);
            exit;
        } elseif ($action === 'create') {
            $draftTitle = trim((string)($_POST['title'] ?? ''));
            $draftSummary = trim((string)($_POST['summary'] ?? ''));
            $draftBody = trim((string)($_POST['body'] ?? ''));

            if ($draftTitle === '' || $draftBody === '') {
                $error = 'Title and message body are required.';
            } else {
                try {
                    $db = openshoresNewsDb();
                    $created = openshoresNewsCreate($db, $draftTitle, $draftSummary, $draftBody);
                    header('Location: /admin?created=' . rawurlencode($created['slug']), true, 303);
                    exit;
                } catch (Throwable $e) {
                    error_log('admin-news create: ' . $e->getMessage());
                    $error = 'Failed to save news entry.';
                }
            }
        } elseif ($action === 'delete') {
            $idRaw = (string)($_POST['id'] ?? '');
            if (!ctype_digit($idRaw)) {
                $error = 'Invalid post ID.';
            } else {
                try {
                    $db = openshoresNewsDb();
                    openshoresNewsDelete($db, (int)$idRaw);
                    header('Location: /admin?deleted=1', true, 303);
                    exit;
                } catch (Throwable $e) {
                    error_log('admin-news delete: ' . $e->getMessage());
                    $error = 'Failed to delete news entry.';
                }
            }
        }
    }
}

if ($isAuthenticated) {
    if (isset($_GET['created']) && is_string($_GET['created']) && $_GET['created'] !== '') {
        $notice = 'Published: /news/' . $_GET['created'];
    } elseif (isset($_GET['deleted'])) {
        $notice = 'Post deleted.';
    }
}

$posts = [];
$csrfToken = $isAuthenticated ? openshoresNewsAdminCsrf($cookieToken, $signingKey) : '';
if ($isAuthenticated) {
    try {
        $db = openshoresNewsDb();
        $posts = openshoresNewsList($db, 100);
    } catch (Throwable $e) {
        error_log('admin-news list: ' . $e->getMessage());
        $error = 'Unable to read news database.';
    }
}
?>
<!doctype html>
<html lang="en">
<head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <meta name="robots" content="noindex,nofollow">
    <title>News Admin</title>
</head>
<body>
    <h1>News Admin</h1>

    <?php if ($error !== null): ?>
        <p><strong>Error:</strong> <?= openshoresNewsEscape($error) ?></p>
    <?php endif; ?>

    <?php if ($notice !== null): ?>
        <p><strong><?= openshoresNewsEscape($notice) ?></strong></p>
    <?php endif; ?>

    <?php if (!$isAuthenticated): ?>
        <form method="post" action="/admin">
            <input type="hidden" name="action" value="login">
            <p>
                <label for="password">Webmaster password:</label><br>
                <input type="password" id="password" name="password" required autofocus>
            </p>
            <p><button type="submit">Log in</button></p>
        </form>
    <?php else: ?>
        <p>
            <a href="/api/news">/api/news</a> |
            <a href="/news">/news</a> |
            <a href="/">Home</a>
        </p>

        <form method="post" action="/admin">
            <input type="hidden" name="action" value="logout">
            <input type="hidden" name="csrf" value="<?= openshoresNewsEscape($csrfToken) ?>">
            <button type="submit">Log out</button>
        </form>

        <h2>New Entry</h2>
        <form method="post" action="/admin">
            <input type="hidden" name="action" value="create">
            <input type="hidden" name="csrf" value="<?= openshoresNewsEscape($csrfToken) ?>">
            <p>
                <label for="title">Title:</label><br>
                <input type="text" id="title" name="title" size="60" maxlength="200" required value="<?= openshoresNewsEscape($draftTitle) ?>">
            </p>
            <p>
                <label for="summary">Summary (optional):</label><br>
                <input type="text" id="summary" name="summary" size="60" maxlength="300" value="<?= openshoresNewsEscape($draftSummary) ?>">
            </p>
            <p>
                <label for="body">Message body:</label><br>
                <textarea id="body" name="body" rows="12" cols="72" required><?= openshoresNewsEscape($draftBody) ?></textarea>
            </p>
            <p><button type="submit">Publish</button></p>
        </form>

        <h2>Existing Entries (<?= count($posts) ?>)</h2>
        <?php if ($posts === []): ?>
            <p>No entries yet.</p>
        <?php else: ?>
            <table border="1" cellpadding="6" cellspacing="0">
                <thead>
                    <tr>
                        <th>Date / Time (UTC)</th>
                        <th>Title</th>
                        <th>URL</th>
                        <th>Summary</th>
                        <th>Action</th>
                    </tr>
                </thead>
                <tbody>
                    <?php foreach ($posts as $post): ?>
                        <tr>
                            <td><?= openshoresNewsEscape(openshoresNewsFormatDateTime($post['created_at'])) ?></td>
                            <td><?= openshoresNewsEscape($post['title']) ?></td>
                            <td><a href="/news/<?= openshoresNewsEscape($post['slug']) ?>">/news/<?= openshoresNewsEscape($post['slug']) ?></a></td>
                            <td><?= openshoresNewsEscape($post['summary']) ?></td>
                            <td>
                                <form method="post" action="/admin" onsubmit="return confirm('Delete this entry?');">
                                    <input type="hidden" name="action" value="delete">
                                    <input type="hidden" name="csrf" value="<?= openshoresNewsEscape($csrfToken) ?>">
                                    <input type="hidden" name="id" value="<?= (int)$post['id'] ?>">
                                    <button type="submit">Delete</button>
                                </form>
                            </td>
                        </tr>
                    <?php endforeach; ?>
                </tbody>
            </table>
        <?php endif; ?>
    <?php endif; ?>
</body>
</html>
