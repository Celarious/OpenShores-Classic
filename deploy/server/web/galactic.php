<?php
require_once __DIR__ . '/status-common.php';

header('Content-Type: text/html; charset=UTF-8');
set_time_limit(20);

$res = openshoresRunStatusCached('-c', 10, 12);
$exitCode = $res['exitCode'];
$messages = null;
if ($exitCode === 0) {
    $decoded = json_decode($res['output']);
    if (is_array($decoded)) {
        $messages = $decoded;
        foreach ($messages as $message) {
            if (!is_object($message)
                || !isset($message->posted, $message->galaxy, $message->broadcast, $message->sender, $message->text)
                || !is_string($message->posted) || !is_string($message->galaxy)
                || !is_bool($message->broadcast) || !is_string($message->sender) || !is_string($message->text)) {
                $messages = null;
                break;
            }
        }
    }
}
if ($messages === null) {
    http_response_code(503);
    header('Cache-Control: no-store');
    error_log('Galactic chat query failed; AuServerStatus exit code ' . $exitCode);
} else {
    header('Cache-Control: public, max-age=5');
    usort($messages, static function ($a, $b) {
        return strcmp($a->posted, $b->posted);
    });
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
