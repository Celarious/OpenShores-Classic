<?php
declare(strict_types=1);

/**
 * Shared single-flight file cache for AuServerStatus-backed PHP status endpoints.
 * Not directly accessible over HTTP.
 */

/**
 * Runs /opt/openshores/bin/AuServerStatus with an allowlisted flag using a
 * stampede-proof file cache so concurrent requests share one backend query.
 *
 * @return array{exitCode: int, output: string}
 */
function openshoresRunStatusCached(string $flag, int $ttlSeconds = 10, int $timeoutSeconds = 12): array
{
    static $allowedFlags = ['-l', '-m', '-g', '-v', '-c', '-p'];
    if (!in_array($flag, $allowedFlags, true)) {
        return ['exitCode' => 1, 'output' => ''];
    }

    $cacheDir = '/tmp/openshores-web-cache';
    if (!is_dir($cacheDir)) {
        @mkdir($cacheDir, 0700, true);
    }

    $safeFlag = ltrim($flag, '-');
    $cachePath = $cacheDir . '/status-' . $safeFlag . '.json';
    $lockPath = $cacheDir . '/status-' . $safeFlag . '.lock';
    $now = time();

    $readFresh = static function (string $path, int $now): ?array {
        $raw = @file_get_contents($path);
        if (!is_string($raw) || $raw === '') {
            return null;
        }
        $decoded = json_decode($raw, true);
        if (!is_array($decoded)
            || !isset($decoded['expiresAt'], $decoded['exitCode'], $decoded['output'])
            || !is_int($decoded['expiresAt']) || !is_int($decoded['exitCode']) || !is_string($decoded['output'])) {
            return null;
        }
        if ($decoded['expiresAt'] <= $now) {
            return null;
        }
        return ['exitCode' => $decoded['exitCode'], 'output' => $decoded['output']];
    };

    $cached = $readFresh($cachePath, $now);
    if ($cached !== null) {
        return $cached;
    }

    $lockFp = @fopen($lockPath, 'c');
    if ($lockFp !== false) {
        flock($lockFp, LOCK_EX);
        $cached = $readFresh($cachePath, time());
        if ($cached !== null) {
            flock($lockFp, LOCK_UN);
            fclose($lockFp);
            return $cached;
        }
    }

    $program = '/opt/openshores/bin/AuServerStatus';
    $lines = [];
    $exitCode = 1;
    if (is_executable($program)) {
        exec('/usr/bin/timeout --kill-after=1s ' . $timeoutSeconds . 's '
            . escapeshellarg($program) . ' ' . escapeshellarg($flag), $lines, $exitCode);
    }
    $output = implode("\n", $lines);

    // Cache successes for the full TTL and failures briefly (3s) to prevent hammering offline backends.
    $effectiveTtl = ($exitCode === 0 && $output !== '') ? $ttlSeconds : min(3, $ttlSeconds);
    $payload = json_encode([
        'expiresAt' => time() + $effectiveTtl,
        'exitCode'  => (int)$exitCode,
        'output'    => $output,
    ], JSON_UNESCAPED_SLASHES);

    if (is_string($payload)) {
        $tmpPath = $cachePath . '.' . getmypid() . '.tmp';
        if (@file_put_contents($tmpPath, $payload, LOCK_EX) !== false) {
            @rename($tmpPath, $cachePath);
        }
    }

    if ($lockFp !== false) {
        flock($lockFp, LOCK_UN);
        fclose($lockFp);
    }

    return ['exitCode' => (int)$exitCode, 'output' => $output];
}
