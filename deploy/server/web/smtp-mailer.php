<?php
declare(strict_types=1);

/**
 * Minimal dependency-free SMTP client (STARTTLS, SMTPS, or plain local relay)
 * configured via environment variables. Not directly accessible over HTTP.
 */

function openshoresResetMailConfigured(): bool
{
    $host = trim((string)getenv('SMTP_HOST'));
    $devLog = trim((string)getenv('SMTP_DEV_LOG'));
    return $host !== '' || $devLog === '1' || strtolower($devLog) === 'true';
}

function openshoresSmtpSanitizeHeader(string $value): string
{
    return trim(str_replace(["\r", "\n"], '', $value));
}

function openshoresSmtpReadResponse($socket): array
{
    $lines = [];
    $code = 0;
    while (($line = fgets($socket, 2048)) !== false) {
        $lines[] = rtrim($line, "\r\n");
        if (strlen($line) >= 4 && ctype_digit(substr($line, 0, 3))) {
            $code = (int)substr($line, 0, 3);
            if ($line[3] === ' ') {
                break;
            }
        } else {
            break;
        }
    }
    return [$code, implode("\n", $lines)];
}

function openshoresSmtpCommand($socket, string $command, array $expectedCodes): bool
{
    if (fwrite($socket, $command . "\r\n") === false) {
        return false;
    }
    [$code, $response] = openshoresSmtpReadResponse($socket);
    if (!in_array($code, $expectedCodes, true)) {
        error_log('SMTP command failed (' . $code . '): ' . $response);
        return false;
    }
    return true;
}

function openshoresSendMail(string $toEmail, string $subject, string $bodyText): bool
{
    $toEmail = openshoresSmtpSanitizeHeader($toEmail);
    $subject = openshoresSmtpSanitizeHeader($subject);

    $host = trim((string)getenv('SMTP_HOST'));
    $devLog = trim((string)getenv('SMTP_DEV_LOG'));
    if ($host === '') {
        if ($devLog === '1' || strtolower($devLog) === 'true') {
            error_log("[SMTP_DEV_LOG] To: {$toEmail} | Subject: {$subject}\n{$bodyText}");
            return true;
        }
        error_log('SMTP_HOST is not configured; cannot send email.');
        return false;
    }

    $portRaw = trim((string)getenv('SMTP_PORT'));
    $port = ($portRaw !== '' && ctype_digit($portRaw)) ? (int)$portRaw : 587;

    $security = strtolower(trim((string)getenv('SMTP_SECURITY')));
    if ($security === '') {
        if ($port === 465) {
            $security = 'tls';
        } elseif ($port === 587) {
            $security = 'starttls';
        } else {
            $security = 'none';
        }
    }

    $user = (string)getenv('SMTP_USER');
    $pass = (string)getenv('SMTP_PASS');
    $fromEmail = openshoresSmtpSanitizeHeader((string)getenv('SMTP_FROM'));
    if ($fromEmail === '') {
        $fromEmail = $user !== '' ? openshoresSmtpSanitizeHeader($user) : 'noreply@localhost';
    }
    $fromName = openshoresSmtpSanitizeHeader((string)getenv('SMTP_FROM_NAME'));
    if ($fromName === '') {
        $fromName = 'ClassicShores';
    }

    $remote = ($security === 'tls' || $security === 'ssl')
        ? "tls://{$host}:{$port}"
        : "tcp://{$host}:{$port}";

    $context = stream_context_create([
        'ssl' => [
            'verify_peer' => true,
            'verify_peer_name' => true,
            'allow_self_signed' => false,
        ],
    ]);

    $errno = 0;
    $errstr = '';
    $socket = @stream_socket_client($remote, $errno, $errstr, 15, STREAM_CLIENT_CONNECT, $context);
    if ($socket === false) {
        error_log("SMTP connect to {$remote} failed: {$errstr} ({$errno})");
        return false;
    }

    stream_set_timeout($socket, 15);
    $ok = false;
    try {
        [$greetCode, $greetResp] = openshoresSmtpReadResponse($socket);
        if ($greetCode !== 220) {
            error_log('SMTP bad greeting (' . $greetCode . '): ' . $greetResp);
            return false;
        }

        $ehloHost = 'localhost';
        $atPos = strrpos($fromEmail, '@');
        if ($atPos !== false && $atPos + 1 < strlen($fromEmail)) {
            $domain = substr($fromEmail, $atPos + 1);
            if (preg_match('/^[A-Za-z0-9.-]+$/', $domain)) {
                $ehloHost = $domain;
            }
        }

        if (!openshoresSmtpCommand($socket, 'EHLO ' . $ehloHost, [250])) {
            return false;
        }

        if ($security === 'starttls') {
            if (!openshoresSmtpCommand($socket, 'STARTTLS', [220])) {
                return false;
            }
            $cryptoMethod = STREAM_CRYPTO_METHOD_TLSv1_2_CLIENT;
            if (defined('STREAM_CRYPTO_METHOD_TLSv1_3_CLIENT')) {
                $cryptoMethod |= STREAM_CRYPTO_METHOD_TLSv1_3_CLIENT;
            }
            if (!@stream_socket_enable_crypto($socket, true, $cryptoMethod)) {
                error_log('SMTP STARTTLS negotiation failed.');
                return false;
            }
            if (!openshoresSmtpCommand($socket, 'EHLO ' . $ehloHost, [250])) {
                return false;
            }
        }

        if ($user !== '') {
            $authToken = base64_encode("\0" . $user . "\0" . $pass);
            if (!openshoresSmtpCommand($socket, 'AUTH PLAIN ' . $authToken, [235])) {
                // Fallback to AUTH LOGIN for relays that prefer it.
                if (!openshoresSmtpCommand($socket, 'AUTH LOGIN', [334])
                    || !openshoresSmtpCommand($socket, base64_encode($user), [334])
                    || !openshoresSmtpCommand($socket, base64_encode($pass), [235])) {
                    return false;
                }
            }
        }

        if (!openshoresSmtpCommand($socket, 'MAIL FROM:<' . $fromEmail . '>', [250])) {
            return false;
        }
        if (!openshoresSmtpCommand($socket, 'RCPT TO:<' . $toEmail . '>', [250, 251])) {
            return false;
        }
        if (!openshoresSmtpCommand($socket, 'DATA', [354])) {
            return false;
        }

        $msgId = bin2hex(random_bytes(16)) . '@' . $ehloHost;
        $headers = [
            'From: ' . $fromName . ' <' . $fromEmail . '>',
            'To: <' . $toEmail . '>',
            'Subject: ' . $subject,
            'Date: ' . gmdate('D, d M Y H:i:s +0000'),
            'Message-ID: <' . $msgId . '>',
            'MIME-Version: 1.0',
            'Content-Type: text/plain; charset=UTF-8',
            'Content-Transfer-Encoding: 8bit',
        ];

        $normalizedBody = str_replace(["\r\n", "\r"], "\n", $bodyText);
        $lines = explode("\n", $normalizedBody);
        foreach ($lines as &$line) {
            if (isset($line[0]) && $line[0] === '.') {
                $line = '.' . $line;
            }
        }
        unset($line);

        $data = implode("\r\n", $headers) . "\r\n\r\n" . implode("\r\n", $lines) . "\r\n.";
        if (!openshoresSmtpCommand($socket, $data, [250])) {
            return false;
        }

        openshoresSmtpCommand($socket, 'QUIT', [221, 250]);
        $ok = true;
    } finally {
        fclose($socket);
    }

    return $ok;
}
