'use strict';

(() => {
    async function fetchHtml(url) {
        const controller = new AbortController();
        const timeout = setTimeout(() => controller.abort(), 45000);
        try {
            const response = await fetch(url, { cache: 'no-store', signal: controller.signal });
            if (!response.ok) {
                throw new Error('Request failed');
            }
            const html = await response.text();
            if (!html.trim()) {
                throw new Error('Response was empty');
            }
            return html;
        } finally {
            clearTimeout(timeout);
        }
    }

    function setupPanel(panelId, contentId, buttonId, messageId, url, label, unavailable) {
        const panel = document.getElementById(panelId);
        const content = document.getElementById(contentId);
        const button = document.getElementById(buttonId);
        const message = document.getElementById(messageId);
        if (!panel || !content || !button || !message) {
            return;
        }
        let refreshing = false;
        let hasContent = false;

        async function refresh() {
            if (refreshing) {
                return;
            }
            refreshing = true;
            button.disabled = true;
            button.setAttribute('aria-label', 'Refreshing...');
            button.title = 'Refreshing...';
            panel.setAttribute('aria-busy', 'true');
            message.textContent = '';
            try {
                content.innerHTML = await fetchHtml(url);
                hasContent = true;
            } catch (error) {
                if (!hasContent) {
                    content.textContent = unavailable;
                }
                message.textContent = hasContent
                    ? 'Refresh failed. Showing the previous result; please try again.'
                    : 'Refresh failed. Please try again.';
            } finally {
                refreshing = false;
                button.disabled = false;
                button.setAttribute('aria-label', label);
                button.title = label;
                panel.setAttribute('aria-busy', 'false');
            }
        }

        button.addEventListener('click', refresh);
        refresh();
    }

    async function setupCompactStatusBar() {
        const bar = document.getElementById('status-bar');
        if (!bar) {
            return;
        }
        const pills = bar.querySelectorAll('.status-pill[data-service]');
        const playersLink = document.getElementById('status-bar-players');
        try {
            const response = await fetch('/api/status', { cache: 'no-store' });
            if (!response.ok) {
                throw new Error('Status request failed');
            }
            const data = await response.json();
            pills.forEach((pill) => {
                const key = pill.getAttribute('data-service');
                const online = data[key] === 'online';
                pill.classList.toggle('status-pill--online', online);
                pill.classList.toggle('status-pill--offline', !online);
                pill.title = online ? 'Online' : 'Offline';
            });
            if (playersLink && typeof data.players === 'number') {
                if (data.players === 0) {
                    playersLink.textContent = 'No avatars online';
                } else if (data.players === 1) {
                    playersLink.textContent = '1 avatar online';
                } else {
                    playersLink.textContent = data.players + ' avatars online';
                }
            }
        } catch (_) {
            pills.forEach((pill) => {
                pill.classList.remove('status-pill--online');
                pill.classList.add('status-pill--offline');
                pill.title = 'Unavailable';
            });
        }
    }

    setupCompactStatusBar();
    setupPanel('statusdiv', 'status-content', 'refresh-status', 'status-message',
        '/server-status.php', 'Refresh status', 'Server status could not be loaded.');
    setupPanel('chatdiv', 'chat-content', 'refresh-chat', 'chat-message',
        '/galactic.php', 'Refresh galactic chat', 'Galactic chat could not be loaded.');

    const version = document.getElementById('server-version');
    if (version) {
        fetchHtml('/server-status.php?version=1').then(html => {
            version.innerHTML = html;
        }).catch(() => {
            version.textContent = 'Version info failed to load!';
        });
    }
})();
