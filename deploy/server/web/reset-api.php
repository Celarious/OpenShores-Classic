<?php
declare(strict_types=1);

require_once __DIR__ . '/smtp-mailer.php';

header('Content-Type: application/json; charset=UTF-8');
header('Cache-Control: no-store');
set_time_limit(30);

const RESET_TOKEN_DIR = '/tmp/openshores-reset-tokens';
const RESET_RATELIMIT_DIR = '/tmp/openshores-reset-ratelimit';
const RESET_TOKEN_TTL = 1800; // 30 minutes
const RESET_IP_WINDOW = 900;  // 15 minutes
const RESET_IP_MAX = 5;
const RESET_ACCOUNT_COOLDOWN = 120; // 2 minutes

function respondJson(int $status, bool $ok, string $code, string $message, array $extra = []): void
{
    http_response_code($status);
    $payload = array_merge($extra, [
        'ok' => $ok,
        'code' => $code,
        'message' => $message,
    ]);
    echo json_encode($payload, JSON_UNESCAPED_SLASHES) . "\n";
    exit;
}

function configuredSiteUrl(): ?string
{
    $siteUrl = trim((string)getenv('SITE_URL'));
    if ($siteUrl === '') {
        return null;
    }
    $parts = parse_url($siteUrl);
    if (!is_array($parts)) {
        return null;
    }
    $scheme = strtolower((string)($parts['scheme'] ?? ''));
    $host = (string)($parts['host'] ?? '');
    if (($scheme !== 'http' && $scheme !== 'https')
        || $host === ''
        || isset($parts['user'])
        || isset($parts['pass'])
        || isset($parts['query'])
        || isset($parts['fragment'])
    ) {
        return null;
    }
    return rtrim($siteUrl, '/');
}

function ensurePrivateDir(string $dir): bool
{
    if (is_dir($dir)) {
        return true;
    }
    return @mkdir($dir, 0700, true);
}

function pruneExpiredTokens(int $now): void
{
    if (!is_dir(RESET_TOKEN_DIR)) {
        return;
    }
    $files = @glob(RESET_TOKEN_DIR . '/*.json');
    if (!is_array($files)) {
        return;
    }
    foreach ($files as $path) {
        $raw = @file_get_contents($path);
        if (!is_string($raw)) {
            continue;
        }
        $data = json_decode($raw, true);
        if (!is_array($data) || !isset($data['expiresAt']) || (int)$data['expiresAt'] <= $now) {
            @unlink($path);
        }
    }
}

function checkRateLimit(string $bucket, int $windowSeconds, int $maxCount): bool
{
    if (!ensurePrivateDir(RESET_RATELIMIT_DIR)) {
        return true;
    }
    $path = RESET_RATELIMIT_DIR . '/' . hash('sha256', $bucket) . '.json';
    $now = time();
    $fp = @fopen($path, 'c+');
    if ($fp === false) {
        return true;
    }
    flock($fp, LOCK_EX);
    $raw = stream_get_contents($fp);
    $timestamps = [];
    if (is_string($raw) && $raw !== '') {
        $decoded = json_decode($raw, true);
        if (is_array($decoded)) {
            foreach ($decoded as $ts) {
                if (is_int($ts) && ($now - $ts) < $windowSeconds) {
                    $timestamps[] = $ts;
                }
            }
        }
    }
    if (count($timestamps) >= $maxCount) {
        flock($fp, LOCK_UN);
        fclose($fp);
        return false;
    }
    $timestamps[] = $now;
    ftruncate($fp, 0);
    rewind($fp);
    fwrite($fp, (string)json_encode($timestamps));
    fflush($fp);
    flock($fp, LOCK_UN);
    fclose($fp);
    return true;
}

function runResetHelper(string $flag, array $payload): ?array
{
    $binary = '/opt/openshores/bin/AuAcctSendPassword';
    if (!is_executable($binary)) {
        error_log('Missing or non-executable reset helper: ' . $binary);
        return null;
    }

    $jsonInput = json_encode($payload, JSON_UNESCAPED_SLASHES);
    if (!is_string($jsonInput)) {
        return null;
    }

    $descriptors = [
        0 => ['pipe', 'r'],
        1 => ['pipe', 'w'],
        2 => ['pipe', 'w'],
    ];
    $cmd = ['/usr/bin/timeout', '--kill-after=1s', '12s', $binary, $flag];
    $proc = @proc_open($cmd, $descriptors, $pipes);
    if (!is_resource($proc)) {
        error_log('Failed to spawn AuAcctSendPassword.');
        return null;
    }

    fwrite($pipes[0], $jsonInput);
    fclose($pipes[0]);
    $stdout = stream_get_contents($pipes[1]);
    $stderr = stream_get_contents($pipes[2]);
    fclose($pipes[1]);
    fclose($pipes[2]);
    $exitCode = proc_close($proc);

    if (is_string($stderr) && trim($stderr) !== '') {
        error_log('AuAcctSendPassword stderr: ' . trim($stderr));
    }
    if ($exitCode !== 0 || !is_string($stdout)) {
        return null;
    }
    $decoded = json_decode(trim($stdout), true);
    return is_array($decoded) ? $decoded : null;
}

if (($_SERVER['REQUEST_METHOD'] ?? '') !== 'POST') {
    header('Allow: POST');
    respondJson(405, false, 'method_not_allowed', 'Method not allowed.');
}

$action = trim((string)($_POST['action'] ?? ''));

if ($action === 'request') {
    $acctname = trim((string)($_POST['acctname'] ?? ''));
    if ($acctname === '' || strlen($acctname) > 64) {
        respondJson(400, false, 'invalid_account_name', 'Please enter your account name.');
    }

    if (!openshoresResetMailConfigured()) {
        respondJson(503, false, 'reset_unavailable', 'Password resets are currently unavailable.');
    }

    $clientIp = (string)($_SERVER['REMOTE_ADDR'] ?? 'unknown');
    if (!checkRateLimit('ip:' . $clientIp, RESET_IP_WINDOW, RESET_IP_MAX)) {
        respondJson(429, false, 'rate_limited', 'Too many reset requests. Please try again later.');
    }

    $siteUrl = configuredSiteUrl();
    if ($siteUrl === null) {
        error_log('openshores reset-api: SITE_URL is not configured with a valid http(s) URL');
        respondJson(503, false, 'service_unavailable', 'Password reset is temporarily unavailable. Please try again later.');
    }

    $genericOkMessage = 'If an account with that name has an email address on file, a password reset link has been sent.';
    $lookup = runResetHelper('--lookup', ['account' => $acctname]);
    if ($lookup === null) {
        respondJson(503, false, 'service_unavailable', 'Password reset is temporarily unavailable. Please try again later.');
    }

    if (($lookup['found'] ?? false) === true
        && isset($lookup['account'], $lookup['email'])
        && is_string($lookup['account']) && is_string($lookup['email'])
    ) {
        $canonicalAccount = $lookup['account'];
        $email = $lookup['email'];

        if (checkRateLimit('acct:' . strtolower($canonicalAccount), RESET_ACCOUNT_COOLDOWN, 1)) {
            $now = time();
            pruneExpiredTokens($now);
            if (ensurePrivateDir(RESET_TOKEN_DIR)) {
                $token = bin2hex(random_bytes(32));
                $tokenHash = hash('sha256', $token);
                $tokenPath = RESET_TOKEN_DIR . '/' . $tokenHash . '.json';
                $record = json_encode([
                    'account' => $canonicalAccount,
                    'createdAt' => $now,
                    'expiresAt' => $now + RESET_TOKEN_TTL,
                ], JSON_UNESCAPED_SLASHES);

                if (is_string($record) && @file_put_contents($tokenPath, $record, LOCK_EX) !== false) {
                    @chmod($tokenPath, 0600);
                    $resetUrl = $siteUrl . '/reset?token=' . $token;
                    $body = "Hello {$canonicalAccount},\n\n"
                        . "A password reset was requested for your ClassicShores account.\n"
                        . "Open the link below within 30 minutes to choose a new password:\n\n"
                        . $resetUrl . "\n\n"
                        . "If you did not request this reset, you can safely ignore this email and your password will remain unchanged.\n";

                    if (!openshoresSendMail($email, 'ClassicShores Password Reset', $body)) {
                        @unlink($tokenPath);
                        respondJson(503, false, 'mail_failed', 'Unable to send password reset email right now. Please try again later.');
                    }
                }
            }
        }
    }

    respondJson(200, true, 'reset_requested', $genericOkMessage);
}

if ($action === 'verify') {
    $token = trim((string)($_POST['token'] ?? ''));
    if (!preg_match('/^[0-9a-f]{64}$/', $token)) {
        respondJson(400, false, 'invalid_token', 'This password reset link is invalid or has expired.');
    }

    $tokenPath = RESET_TOKEN_DIR . '/' . hash('sha256', $token) . '.json';
    $raw = @file_get_contents($tokenPath);
    $record = is_string($raw) ? json_decode($raw, true) : null;
    if (!is_array($record) || !isset($record['account'], $record['expiresAt']) || !is_string($record['account'])) {
        respondJson(400, false, 'invalid_token', 'This password reset link is invalid or has expired.');
    }
    if ((int)$record['expiresAt'] <= time()) {
        @unlink($tokenPath);
        respondJson(400, false, 'expired_token', 'This password reset link has expired. Please request a new one.');
    }

    respondJson(200, true, 'token_valid', 'Reset link is valid.');
}

if ($action === 'confirm') {
    $token = trim((string)($_POST['token'] ?? ''));
    $newPassword1 = (string)($_POST['newpassword1'] ?? '');
    $newPassword2 = (string)($_POST['newpassword2'] ?? '');

    if (!preg_match('/^[0-9a-f]{64}$/', $token)) {
        respondJson(400, false, 'invalid_token', 'This password reset link is invalid or has expired.');
    }
    if (strlen($newPassword1) < 6 || strlen($newPassword1) > 128) {
        respondJson(400, false, 'invalid_password', 'New password must be between 6 and 128 characters.');
    }
    if ($newPassword1 !== $newPassword2) {
        respondJson(400, false, 'password_mismatch', 'New passwords do not match.');
    }

    $tokenHash = hash('sha256', $token);
    $tokenPath = RESET_TOKEN_DIR . '/' . $tokenHash . '.json';
    $claimedPath = $tokenPath . '.used';
    if (!@rename($tokenPath, $claimedPath)) {
        respondJson(400, false, 'invalid_token', 'This password reset link is invalid or has expired.');
    }

    $raw = @file_get_contents($claimedPath);
    @unlink($claimedPath);
    $record = is_string($raw) ? json_decode($raw, true) : null;
    $now = time();
    if (!is_array($record)
        || !isset($record['account'], $record['expiresAt'])
        || !is_string($record['account'])
        || (int)$record['expiresAt'] <= $now
    ) {
        respondJson(400, false, 'expired_token', 'This password reset link has expired. Please request a new one.');
    }

    $apply = runResetHelper('--apply', [
        'account' => $record['account'],
        'password' => $newPassword1,
    ]);
    if ($apply === null || ($apply['ok'] ?? false) !== true) {
        respondJson(503, false, 'service_unavailable', 'Could not update your password right now. Please request a new reset link and try again.');
    }

    $resolvedAccount = is_string($apply['account'] ?? null) ? $apply['account'] : $record['account'];
    respondJson(200, true, 'password_reset', 'Your password has been reset. You can now log in with your new password.', [
        'account' => $resolvedAccount,
    ]);
}

respondJson(400, false, 'invalid_action', 'Invalid reset action.');
