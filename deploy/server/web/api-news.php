<?php
declare(strict_types=1);

require_once __DIR__ . '/news-common.php';

header('Content-Type: application/json; charset=UTF-8');
header('Cache-Control: public, max-age=5');

try {
    $db = openshoresNewsDb();
    $posts = openshoresNewsList($db, 100);
} catch (Throwable $e) {
    error_log('api-news: ' . $e->getMessage());
    http_response_code(500);
    echo "[]\n";
    exit;
}

$items = [];
foreach ($posts as $post) {
    $items[] = [
        'title' => $post['title'],
        'date' => openshoresNewsFormatDate($post['created_at']),
        'summary' => $post['summary'],
        'url' => '/news/' . $post['slug'],
    ];
}

echo json_encode($items, JSON_UNESCAPED_SLASHES | JSON_UNESCAPED_UNICODE | JSON_PRETTY_PRINT) . "\n";
