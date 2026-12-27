<?php
header('Content-Type: text/html; charset=UTF-8');
?>
<!doctype html>
<html lang="en">
<head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <link rel="stylesheet" href="/styles.css">
    <link rel="icon" type="image/png" href="/images/favicon.png">
    <script src="/server-status.js" defer></script>
    <title>Server status - ClassicShores</title>
</head>
<body>
    <main>
        <div id="outercontainer">
            <h1 class="title">Classic Shores</h1>
            <hr class="title-divider">
            <?php require __DIR__ . '/navbar.php'; ?>
            <div class="status-page-panel">
                <div id="statusdiv" class="live-panel" aria-busy="true">
                    <button type="button" id="refresh-status" class="refresh-button" aria-controls="status-content" aria-label="Refresh status" title="Refresh status" disabled>
                        <img src="/images/refresh.png" alt="" width="24" height="24">
                    </button>
                    <div id="status-content" aria-live="polite">Loading server status...</div>
                </div>
                <div id="status-message" role="status"></div>
                <noscript><p>JavaScript is required to refresh status. <a href="/server-status.php">View server status</a>.</p></noscript>
                <p id="server-version"></p>
                <p class="players-nav"><a href="/">Home</a> &middot; <a href="/playerson.php">Avatars online</a></p>
            </div>
        </div>
    </main>
</body>
</html>
