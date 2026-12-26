<?php
declare(strict_types=1);

require_once __DIR__ . '/status-common.php';

header('Content-Type: text/html; charset=UTF-8');
set_time_limit(20);

$maxRaw = trim((string)getenv('GALACTIC_CHAT_MAX_MESSAGES'));
$maxMessages = ($maxRaw !== '' && ctype_digit($maxRaw) && (int)$maxRaw > 0)
    ? min((int)$maxRaw, 500)
    : 30;

function isValidChatMessage($message): bool
{
    return is_object($message)
        && isset($message->posted, $message->galaxy, $message->broadcast, $message->sender, $message->text)
        && is_string($message->posted)
        && is_string($message->galaxy)
        && is_bool($message->broadcast)
        && is_string($message->sender)
        && is_string($message->text);
}

function chatMessageKey(object $message): string
{
    return $message->posted . "\0" . $message->galaxy . "\0" . ($message->broadcast ? '1' : '0')
        . "\0" . $message->sender . "\0" . $message->text;
}

$merged = [];
$hasSource = false;

$historyPath = '/var/lib/openshores/reports/chat/messages.json';
if (is_file($historyPath)) {
    $raw = @file_get_contents($historyPath);
    if (is_string($raw) && $raw !== '') {
        $decoded = json_decode($raw);
        if (is_array($decoded)) {
            $hasSource = true;
            foreach ($decoded as $message) {
                if (isValidChatMessage($message)) {
                    $merged[chatMessageKey($message)] = $message;
                }
            }
        }
    }
}

$res = openshoresRunStatusCached('-c', 10, 12);
$exitCode = $res['exitCode'];
if ($exitCode === 0 && $res['output'] !== '') {
    $decoded = json_decode($res['output']);
    if (is_array($decoded)) {
        $valid = true;
        foreach ($decoded as $message) {
            if (!isValidChatMessage($message)) {
                $valid = false;
                break;
            }
        }
        if ($valid) {
            $hasSource = true;
            foreach ($decoded as $message) {
                $merged[chatMessageKey($message)] = $message;
            }
        }
    }
}

if (!$hasSource) {
    $messages = null;
    http_response_code(503);
    header('Cache-Control: no-store');
    error_log('Galactic chat query failed; AuServerStatus exit code ' . $exitCode);
} else {
    header('Cache-Control: public, max-age=5');
    $messages = array_values($merged);
    usort($messages, static function (object $a, object $b): int {
        return strcmp($a->posted, $b->posted);
    });
    if (count($messages) > $maxMessages) {
        $messages = array_slice($messages, -$maxMessages);
    }
}

function chatText(string $text): string
{
    return htmlspecialchars($text, ENT_QUOTES | ENT_SUBSTITUTE, 'UTF-8');
}
?>
<?php if ($messages === null): ?>
    <p class="chat-empty">Galactic chat is unavailable. Please try again shortly.</p>
<?php elseif (count($messages) === 0): ?>
    <p class="chat-empty">No recent chatter.</p>
<?php else: ?>
    <ol class="chat-messages">
        <?php foreach ($messages as $message): ?>
            <li class="chat-message<?= $message->broadcast ? ' chat-broadcast' : '' ?>">
                <div class="chat-meta">
                    <time datetime="<?= chatText($message->posted) ?>"><?= chatText(str_replace(['T', 'Z'], [' ', ' UTC'], $message->posted)) ?></time>
                    &middot; <?= chatText($message->galaxy) ?>
                </div>
                <span class="chat-sender"><?= chatText($message->sender) ?></span>
                <p class="chat-text"><?= chatText($message->text) ?></p>
            </li>
        <?php endforeach; ?>
    </ol>
<?php endif; ?>
