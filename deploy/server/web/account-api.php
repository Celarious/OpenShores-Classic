<?php
declare(strict_types=1);

header('Content-Type: application/json; charset=UTF-8');
header('Cache-Control: no-store');

function respondAccountJson(int $status, array $payload): void
{
    http_response_code($status);
    echo json_encode($payload, JSON_UNESCAPED_SLASHES) . "\n";
    exit;
}

if (($_SERVER['REQUEST_METHOD'] ?? '') !== 'POST') {
    header('Allow: POST');
    respondAccountJson(405, [
        'ok' => false,
        'code' => 'method_not_allowed',
        'message' => 'Method not allowed.',
    ]);
}

$contentLength = (int)($_SERVER['CONTENT_LENGTH'] ?? 0);
if ($contentLength > 16384) {
    respondAccountJson(413, [
        'ok' => false,
        'code' => 'payload_too_large',
        'message' => 'Request payload is too large.',
    ]);
}

$path = (string)(parse_url((string)($_SERVER['REQUEST_URI'] ?? ''), PHP_URL_PATH) ?? '');
$path = rtrim($path, '/');

$routes = [
    '/api/account/register' => [
        'binary' => '/opt/openshores/bin/AuAcctNew',
        'fields' => ['acctname', 'password1', 'password2', 'email'],
    ],
    '/api/account/email' => [
        'binary' => '/opt/openshores/bin/AuAcctEmail',
        'fields' => ['acctname', 'password', 'newemail'],
    ],
    '/api/account/password' => [
        'binary' => '/opt/openshores/bin/AuAcctPassword',
        'fields' => ['acctname', 'password', 'newpassword1', 'newpassword2'],
    ],
];

if (!isset($routes[$path])) {
    respondAccountJson(404, [
        'ok' => false,
        'code' => 'not_found',
        'message' => 'Unknown account endpoint.',
    ]);
}

$route = $routes[$path];
$binary = $route['binary'];
if (!is_executable($binary)) {
    error_log('Missing or non-executable account helper: ' . $binary);
    respondAccountJson(503, [
        'ok' => false,
        'code' => 'service_unavailable',
        'message' => 'Account service is temporarily unavailable. Please try again later.',
    ]);
}

$payload = [];
foreach ($route['fields'] as $field) {
    if (isset($_POST[$field]) && is_scalar($_POST[$field])) {
        $payload[$field] = (string)$_POST[$field];
    }
}

$jsonInput = json_encode($payload, JSON_UNESCAPED_SLASHES);
if (!is_string($jsonInput)) {
    respondAccountJson(400, [
        'ok' => false,
        'code' => 'invalid_request',
        'message' => 'Invalid request payload.',
    ]);
}

$descriptors = [
    0 => ['pipe', 'r'],
    1 => ['pipe', 'w'],
    2 => ['pipe', 'w'],
];
$cmd = ['/usr/bin/timeout', '--kill-after=1s', '15s', $binary];
$proc = @proc_open($cmd, $descriptors, $pipes);
if (!is_resource($proc)) {
    error_log('Failed to spawn account helper: ' . $binary);
    respondAccountJson(503, [
        'ok' => false,
        'code' => 'service_unavailable',
        'message' => 'Account service is temporarily unavailable. Please try again later.',
    ]);
}

fwrite($pipes[0], $jsonInput);
fclose($pipes[0]);
$stdout = stream_get_contents($pipes[1]);
$stderr = stream_get_contents($pipes[2]);
fclose($pipes[1]);
fclose($pipes[2]);
$exitCode = proc_close($proc);

if (is_string($stderr) && trim($stderr) !== '') {
    error_log(basename($binary) . ' stderr: ' . trim($stderr));
}

if ($exitCode !== 0 || !is_string($stdout)) {
    error_log(basename($binary) . ' failed with exit code ' . $exitCode);
    respondAccountJson(503, [
        'ok' => false,
        'code' => 'service_unavailable',
        'message' => 'Account service is temporarily unavailable. Please try again later.',
    ]);
}

$decoded = json_decode(trim($stdout), true);
if (!is_array($decoded) || !isset($decoded['ok']) || !is_bool($decoded['ok'])) {
    error_log(basename($binary) . ' returned invalid JSON.');
    respondAccountJson(503, [
        'ok' => false,
        'code' => 'service_unavailable',
        'message' => 'Account service is temporarily unavailable. Please try again later.',
    ]);
}

$httpStatus = 200;
if (isset($decoded['httpStatus']) && is_int($decoded['httpStatus'])
    && $decoded['httpStatus'] >= 200 && $decoded['httpStatus'] <= 599) {
    $httpStatus = $decoded['httpStatus'];
}
unset($decoded['httpStatus']);

respondAccountJson($httpStatus, $decoded);
