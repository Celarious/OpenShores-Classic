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
    <script src="/account-form.js" defer></script>
    <title>Change password - ClassicShores</title>
</head>
<body>
    <main>
        <div id="outercontainer">
            <h1 class="title">Classic Shores</h1>
            <hr class="title-divider">
            <?php require __DIR__ . '/navbar.php'; ?>
            <div id="formdiv">
                <h2>Change password</h2>
                <form method="post" action="/cgi-bin/AuAcctPassword" accept-charset="UTF-8" data-account-form>
                    <label>Account name <input name="acctname" autocomplete="username" required></label>
                    <label>Current password <input type="password" name="password" autocomplete="current-password" required></label>
                    <label>New password <input type="password" name="newpassword1" autocomplete="new-password" required></label>
                    <label>Confirm new password <input type="password" name="newpassword2" autocomplete="new-password" required></label>
                    <button type="submit">Change password</button>
                </form>
                <div class="form-result" role="status" aria-live="polite" hidden></div>
            </div>
        </div>
    </main>
</body>
</html>
