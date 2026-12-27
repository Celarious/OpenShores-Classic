<?php
declare(strict_types=1);

$maxRaw = trim((string)getenv('GALACTIC_CHAT_MAX_MESSAGES'));
$maxMessages = ($maxRaw !== '' && ctype_digit($maxRaw) && (int)$maxRaw > 0)
    ? min((int)$maxRaw, 500)
    : 30;

$reportsDir = '/var/lib/openshores/reports/chat';
$historyPath = $reportsDir . '/messages.json';

function validChatMessage($item): bool
{
    return is_array($item)
        && isset($item['posted'], $item['galaxy'], $item['broadcast'], $item['sender'], $item['text'])
        && is_string($item['posted'])
        && is_string($item['galaxy'])
        && is_bool($item['broadcast'])
        && is_string($item['sender'])
        && is_string($item['text']);
}

function chatMessageKey(array $m): string
{
    return $m['posted'] . "\0" . $m['galaxy'] . "\0" . ($m['broadcast'] ? '1' : '0')
        . "\0" . $m['sender'] . "\0" . $m['text'];
}

$existing = [];
if (is_file($historyPath)) {
    $raw = @file_get_contents($historyPath);
    if (is_string($raw) && $raw !== '') {
        $decoded = json_decode($raw, true);
        if (is_array($decoded)) {
            foreach ($decoded as $item) {
                if (validChatMessage($item)) {
                    $existing[] = $item;
                }
            }
        }
    }
}

$lines = [];
$exitCode = 1;
exec('/usr/bin/timeout --kill-after=1s 12s /opt/openshores/bin/AuServerStatus -c', $lines, $exitCode);
if ($exitCode !== 0) {
    file_put_contents('php://stderr', "AuServerStatus -c failed with exit code {$exitCode}\n");
    exit(1);
}

$liveDecoded = json_decode(implode("\n", $lines), true);
if (!is_array($liveDecoded)) {
    file_put_contents('php://stderr', "AuServerStatus -c returned invalid JSON\n");
    exit(1);
}

$merged = [];
foreach ($existing as $item) {
    $merged[chatMessageKey($item)] = $item;
}
foreach ($liveDecoded as $item) {
    if (validChatMessage($item)) {
        $merged[chatMessageKey($item)] = $item;
    }
}

$messages = array_values($merged);
usort($messages, static function (array $a, array $b): int {
    return strcmp($a['posted'], $b['posted']);
});
if (count($messages) > $maxMessages) {
    $messages = array_slice($messages, -$maxMessages);
}

$encoded = json_encode($messages, JSON_UNESCAPED_SLASHES | JSON_UNESCAPED_UNICODE);
if (!is_string($encoded)) {
    file_put_contents('php://stderr', "Failed to encode galactic chat JSON\n");
    exit(1);
}

$tmpPath = $historyPath . '.' . getmypid() . '.tmp';
if (@file_put_contents($tmpPath, $encoded . "\n", LOCK_EX) === false) {
    file_put_contents('php://stderr', "Failed to write temporary chat history file\n");
    exit(1);
}
@chmod($tmpPath, 0644);
if (!@rename($tmpPath, $historyPath)) {
    @unlink($tmpPath);
    file_put_contents('php://stderr', "Failed to publish chat history file\n");
    exit(1);
}
