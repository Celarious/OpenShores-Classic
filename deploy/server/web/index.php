<?php
header('Content-Type: text/html; charset=UTF-8');
header('Cache-Control: no-store');
$maxChatRaw = trim((string)getenv('GALACTIC_CHAT_MAX_MESSAGES'));
$maxChatMessages = ($maxChatRaw !== '' && ctype_digit($maxChatRaw) && (int)$maxChatRaw > 0)
    ? min((int)$maxChatRaw, 500)
    : 30;
?>
<!doctype html>
<html lang="en">
<head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <link rel="stylesheet" href="/styles.css">
    <link rel="icon" type="image/png" href="/images/favicon.png">
    <script src="/server-status.js" defer></script>
    <title>ClassicShores</title>
</head>
<body>
    <main>
        <div id="outercontainer">
            <h1 class="title">Classic Shores</h1>
            <hr class="title-divider">
            <nav class="site-nav">
                <div class="nav-dropdown">
                    <button type="button" class="nav-dropdown-toggle">Account</button>
                    <div class="nav-dropdown-menu">
                        <a href="/register">Register</a>
                        <a href="/reset">Reset password</a>
                        <a href="/emailchange">Change email</a>
                        <a href="/passchange">Change password</a>
                    </div>
                </div>
                <a href="/standings">Empire standings</a>
                <a href="/avatars">Avatars</a>
                <a href="/status">Server status</a>
            </nav>
            <div class="home-panels">
                <div class="home-main">
                <h2>Welcome!</h2>
                <p>Welcome to Classic Shores. This is a community-run server intended to bring back the pre-2016 feel of the game, with many features decompiled out of the 2016 and 2011 Shores of Hazeron game clients. This includes:<br>
                - Single galaxy (Shores of Hazeron)<br>
                - Old designer<br>
                - Old inventory<br>
                - Old cities<br>
                -- With old buildings, default designs included!<br>
                - Old pirates<br>
                - Old manufacturing processes<br>
                - Old sidebar (optional)<br>
                - Optional Savage State start (no asteroid)<br><br>
            
                To play, first <a href="/register">register an account</a>, then download the standard launcher <a href="https://github.com/Norway174/OpenShores-Launcher/releases/latest">here</a> and select OpenShores Classic!<br><br>
            
                This site is a work in progress, any suggestions are welcome!</p>

            </div>
                <aside class="home-sidebar">
                    <div class="sidebar-card">
                        <h2 class="sidebar-card-title">Server status</h2>
                        <div id="status-bar" class="status-box">
                            <div class="status-box-pills">
                                <a class="status-pill" href="/status" data-service="login"><span class="status-dot"></span>Login</a>
                                <a class="status-pill" href="/status" data-service="chat"><span class="status-dot"></span>Mail</a>
                                <a class="status-pill" href="/status" data-service="scene"><span class="status-dot"></span>Scene</a>
                            </div>
                            <div class="status-box-actions">
                                <a id="status-bar-players" class="status-bar-link" href="/playerson.php">Avatars online</a>
                            </div>
                        </div>
                    </div>
                    <div class="sidebar-card">
                        <div class="horizontal-align">
                            <h2 class="sidebar-card-title">Galactic chat</h2>
                            <button type="button" id="refresh-chat" class="refresh-button" title="Refresh galactic chat" disabled>
                                    <img src="/images/refresh.png" alt="" width="24" height="24">
                            </button>
                        </div>
                        <div id="chatdiv" class="live-panel">
                            <div id="chat-content">Loading galactic chat...</div>
                        </div>
                        <div id="chat-message" role="status"></div>
                        <p class="sidebar-card-note">Last <?= $maxChatMessages ?> galactic chat messages.</p>
                        <noscript><p><a href="/galactic.php">View galactic chat</a>.</p></noscript>
                    </div>
                </aside>
            </div>
        </div>
    </main>
</body>
</html>
