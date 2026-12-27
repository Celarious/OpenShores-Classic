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
    <title>Reset password - ClassicShores</title>
</head>
<body>
    <main>
        <div id="outercontainer">
            <h1 class="title">Classic Shores</h1>
            <hr class="title-divider">
            <?php require __DIR__ . '/navbar.php'; ?>
            <div id="formdiv">
                <h2>Reset password</h2>
                <form id="reset-request-form" method="post" action="/reset-api.php" accept-charset="UTF-8" data-account-form>
                    <input type="hidden" name="action" value="request">
                    <p>Enter your account name and we will email a one-time password reset link to the registered email address.</p>
                    <label>Account name <input name="acctname" autocomplete="username" required></label>
                    <button type="submit">Send reset link</button>
                </form>
                <form id="reset-confirm-form" method="post" action="/reset-api.php" accept-charset="UTF-8" data-account-form hidden>
                    <input type="hidden" name="action" value="confirm">
                    <input type="hidden" name="token" value="">
                    <p>Choose a new password for your account.</p>
                    <label>New password <input type="password" name="newpassword1" autocomplete="new-password" minlength="6" maxlength="128" required></label>
                    <label>Confirm new password <input type="password" name="newpassword2" autocomplete="new-password" minlength="6" maxlength="128" required></label>
                    <button type="submit">Reset password</button>
                </form>
                <div class="form-result" role="status" aria-live="polite" hidden></div>
            </div>
        </div>
    </main>
</body>
</html>
