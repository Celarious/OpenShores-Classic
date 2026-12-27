<?php
declare(strict_types=1);

require_once __DIR__ . '/news-common.php';

header('Content-Type: text/html; charset=UTF-8');
header('Cache-Control: public, max-age=5');

$requestPath = (string)parse_url((string)($_SERVER['REQUEST_URI'] ?? '/news'), PHP_URL_PATH);
$slug = '';
if (preg_match('#^/news/([^/]+)/?$#', $requestPath, $match) === 1) {
    $slug = rawurldecode($match[1]);
}

$error = null;
$post = null;
$posts = [];

try {
    $db = openshoresNewsDb();
    if ($slug !== '') {
        $post = openshoresNewsFindBySlug($db, $slug);
        if ($post === null) {
            http_response_code(404);
        }
    } else {
        $posts = openshoresNewsList($db, 100);
    }
} catch (Throwable $e) {
    error_log('news: ' . $e->getMessage());
    http_response_code(500);
    $error = 'Unable to load news right now.';
}

$pageTitle = $post !== null
    ? $post['title'] . ' - News - ClassicShores'
    : ($slug !== '' ? 'Post Not Found - News - ClassicShores' : 'News - ClassicShores');

function openshoresNewsRenderBody(string $body): string
{
    $normalized = trim(str_replace(["\r\n", "\r"], "\n", $body));
    if ($normalized === '') {
        return '';
    }
    $paragraphs = preg_split('/\n{2,}/', $normalized);
    if (!is_array($paragraphs)) {
        return '<p>' . nl2br(openshoresNewsEscape($normalized)) . '</p>';
    }
    $html = '';
    foreach ($paragraphs as $paragraph) {
        $paragraph = trim($paragraph);
        if ($paragraph === '') {
            continue;
        }
        $html .= '<p>' . nl2br(openshoresNewsEscape($paragraph)) . "</p>\n";
    }
    return $html;
}
?>
<!doctype html>
<html lang="en">
<head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <link rel="stylesheet" href="/styles.css">
    <link rel="icon" type="image/png" href="/images/favicon.png">
    <title><?= openshoresNewsEscape($pageTitle) ?></title>
</head>
<body>
    <main>
        <div id="outercontainer">
            <h1 class="title">Classic Shores</h1>
            <hr class="title-divider">
            <?php require __DIR__ . '/navbar.php'; ?>
            <?php if ($error !== null): ?>
                <h2 class="news-header">News</h2>
                <p><?= openshoresNewsEscape($error) ?></p>
            <?php elseif ($slug !== '' && $post === null): ?>
                <p><a class="news-back" href="/news">← Back to all news</a></p>
                <article class="news-item news-article">
                    <h2 class="news-title">Post not found</h2>
                    <div class="news-body"><p>The requested news entry could not be found.</p></div>
                </article>
            <?php elseif ($post !== null): ?>
                <p><a class="news-back" href="/news">← Back to all news</a></p>
                <article class="news-item news-article">
                    <h2 class="news-title"><?= openshoresNewsEscape($post['title']) ?></h2>
                    <p class="news-time">Posted at: <time datetime="<?= openshoresNewsEscape($post['created_at']) ?>"><?= openshoresNewsEscape(openshoresNewsFormatDateTime($post['created_at'])) ?></time></p>
                    <?php if ($post['summary'] !== ''): ?>
                        <p class="news-summary"><strong><?= openshoresNewsEscape($post['summary']) ?></strong></p>
                    <?php endif; ?>
                    <div class="news-body"><?= openshoresNewsRenderBody($post['body']) ?></div>
                </article>
            <?php else: ?>
                <h2 class="news-header">News</h2>
                <?php if ($posts === []): ?>
                    <p>No news posts yet</p>
                <?php else: ?>
                    <?php foreach ($posts as $item): ?>
                        <article class="news-item">
                            <h3 class="news-title"><a class="news-link" href="/news/<?= openshoresNewsEscape($item['slug']) ?>"><?= openshoresNewsEscape($item['title']) ?></a></h3>
                            <p class="news-time">Posted at: <time datetime="<?= openshoresNewsEscape($item['created_at']) ?>"><?= openshoresNewsEscape(openshoresNewsFormatDateTime($item['created_at'])) ?></time></p>
                            <?php if ($item['summary'] !== ''): ?>
                                <p class="news-summary"><?= openshoresNewsEscape($item['summary']) ?></p>
                            <?php endif; ?>
                            <p class="news-read-more">
                                <a href="/news/<?= openshoresNewsEscape($item['slug']) ?>">Read more →</a>
                            </p>
                        </article>
                    <?php endforeach; ?>
                <?php endif; ?>
            <?php endif; ?>
        </div>
    </main>
</body>
</html>
