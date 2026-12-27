<?php
declare(strict_types=1);

/**
 * Shared SQLite storage and helpers for ClassicShores news endpoints.
 * Not directly accessible over HTTP.
 */

function openshoresNewsDbPath(): string
{
    $configured = trim((string)getenv('OPENSHORES_NEWS_DB'));
    if ($configured !== '') {
        return $configured;
    }
    return '/var/lib/openshores/news/news.sqlite';
}

function openshoresNewsDb(): PDO
{
    static $pdo = null;
    if ($pdo instanceof PDO) {
        return $pdo;
    }

    $path = openshoresNewsDbPath();
    $dir = dirname($path);
    if (!is_dir($dir)) {
        @mkdir($dir, 0750, true);
    }

    $pdo = new PDO('sqlite:' . $path, null, null, [
        PDO::ATTR_ERRMODE => PDO::ERRMODE_EXCEPTION,
        PDO::ATTR_DEFAULT_FETCH_MODE => PDO::FETCH_ASSOC,
        PDO::ATTR_EMULATE_PREPARES => false,
    ]);

    $pdo->exec('PRAGMA journal_mode = WAL');
    $pdo->exec('PRAGMA synchronous = NORMAL');
    $pdo->exec('PRAGMA busy_timeout = 5000');

    $pdo->exec(
        'CREATE TABLE IF NOT EXISTS news_posts (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            slug TEXT NOT NULL UNIQUE,
            title TEXT NOT NULL,
            summary TEXT NOT NULL DEFAULT \'\',
            body TEXT NOT NULL,
            created_at TEXT NOT NULL
        )'
    );
    $pdo->exec(
        'CREATE INDEX IF NOT EXISTS idx_news_posts_created_at
         ON news_posts (created_at DESC, id DESC)'
    );

    return $pdo;
}

function openshoresNewsSlugify(string $title): string
{
    $slug = strtolower(trim($title));
    $slug = (string)preg_replace('/[^a-z0-9]+/', '-', $slug);
    $slug = trim($slug, '-');
    if (strlen($slug) > 80) {
        $slug = rtrim(substr($slug, 0, 80), '-');
    }
    return $slug !== '' ? $slug : 'post';
}

function openshoresNewsUniqueSlug(PDO $db, string $title): string
{
    $base = openshoresNewsSlugify($title);
    $candidate = $base;
    $suffix = 2;

    $stmt = $db->prepare('SELECT 1 FROM news_posts WHERE slug = :slug LIMIT 1');
    while (true) {
        $stmt->execute([':slug' => $candidate]);
        if ($stmt->fetchColumn() === false) {
            return $candidate;
        }
        $candidate = $base . '-' . $suffix;
        $suffix++;
    }
}

/**
 * @return list<array{id: int, slug: string, title: string, summary: string, body: string, created_at: string}>
 */
function openshoresNewsList(PDO $db, int $limit = 100): array
{
    $limit = max(1, min($limit, 500));
    $stmt = $db->prepare(
        'SELECT id, slug, title, summary, body, created_at
         FROM news_posts
         ORDER BY created_at DESC, id DESC
         LIMIT :limit'
    );
    $stmt->bindValue(':limit', $limit, PDO::PARAM_INT);
    $stmt->execute();

    $rows = $stmt->fetchAll();
    $posts = [];
    foreach ($rows as $row) {
        $posts[] = [
            'id' => (int)$row['id'],
            'slug' => (string)$row['slug'],
            'title' => (string)$row['title'],
            'summary' => (string)$row['summary'],
            'body' => (string)$row['body'],
            'created_at' => (string)$row['created_at'],
        ];
    }
    return $posts;
}

/**
 * @return array{id: int, slug: string, title: string, summary: string, body: string, created_at: string}|null
 */
function openshoresNewsFindBySlug(PDO $db, string $slug): ?array
{
    $stmt = $db->prepare(
        'SELECT id, slug, title, summary, body, created_at
         FROM news_posts
         WHERE slug = :slug
         LIMIT 1'
    );
    $stmt->execute([':slug' => $slug]);
    $row = $stmt->fetch();
    if (!is_array($row)) {
        return null;
    }

    return [
        'id' => (int)$row['id'],
        'slug' => (string)$row['slug'],
        'title' => (string)$row['title'],
        'summary' => (string)$row['summary'],
        'body' => (string)$row['body'],
        'created_at' => (string)$row['created_at'],
    ];
}

/**
 * @return array{id: int, slug: string, title: string, summary: string, body: string, created_at: string}
 */
function openshoresNewsCreate(PDO $db, string $title, string $summary, string $body): array
{
    $title = trim($title);
    $summary = trim($summary);
    $body = trim(str_replace(["\r\n", "\r"], "\n", $body));
    $createdAt = gmdate('Y-m-d\TH:i:s\Z');

    $db->beginTransaction();
    try {
        $slug = openshoresNewsUniqueSlug($db, $title);
        $stmt = $db->prepare(
            'INSERT INTO news_posts (slug, title, summary, body, created_at)
             VALUES (:slug, :title, :summary, :body, :created_at)'
        );
        $stmt->execute([
            ':slug' => $slug,
            ':title' => $title,
            ':summary' => $summary,
            ':body' => $body,
            ':created_at' => $createdAt,
        ]);
        $id = (int)$db->lastInsertId();
        $db->commit();
    } catch (Throwable $e) {
        if ($db->inTransaction()) {
            $db->rollBack();
        }
        throw $e;
    }

    return [
        'id' => $id,
        'slug' => $slug,
        'title' => $title,
        'summary' => $summary,
        'body' => $body,
        'created_at' => $createdAt,
    ];
}

function openshoresNewsDelete(PDO $db, int $id): bool
{
    $stmt = $db->prepare('DELETE FROM news_posts WHERE id = :id');
    $stmt->execute([':id' => $id]);
    return $stmt->rowCount() > 0;
}

function openshoresNewsFormatDate(string $createdAt): string
{
    if (preg_match('/^\d{4}-\d{2}-\d{2}/', $createdAt, $match) === 1) {
        return $match[0];
    }
    return gmdate('Y-m-d');
}

function openshoresNewsFormatDateTime(string $createdAt): string
{
    $ts = strtotime($createdAt);
    if ($ts === false) {
        return $createdAt;
    }
    return gmdate('Y-m-d H:i', $ts) . ' UTC';
}

function openshoresNewsEscape(string $value): string
{
    return htmlspecialchars($value, ENT_QUOTES | ENT_SUBSTITUTE, 'UTF-8');
}
