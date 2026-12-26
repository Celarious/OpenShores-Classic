'use strict';

(() => {
    function renderResult(container, ok, message, details) {
        container.hidden = false;
        container.className = ok ? 'form-result form-result--success' : 'form-result form-result--error';
        container.textContent = '';

        const msgEl = document.createElement('p');
        msgEl.className = 'form-result-message';
        msgEl.textContent = message;
        container.appendChild(msgEl);

        if (details.length > 0) {
            const list = document.createElement('dl');
            list.className = 'form-result-details';
            for (const [label, value] of details) {
                const dt = document.createElement('dt');
                dt.textContent = label;
                const dd = document.createElement('dd');
                dd.textContent = value;
                list.appendChild(dt);
                list.appendChild(dd);
            }
            container.appendChild(list);
        }
    }

    function setupAccountForm(form) {
        const resultEl = form.parentElement.querySelector('.form-result');
        const submitBtn = form.querySelector('button[type="submit"]');
        if (!resultEl || !submitBtn) {
            return;
        }
        const defaultBtnText = submitBtn.textContent;
        let submitting = false;

        form.addEventListener('submit', async (event) => {
            event.preventDefault();
            if (submitting) {
                return;
            }

            submitting = true;
            submitBtn.disabled = true;
            submitBtn.textContent = 'Submitting...';
            resultEl.hidden = true;

            const params = new URLSearchParams();
            for (const [key, value] of new FormData(form).entries()) {
                params.append(key, String(value));
            }

            try {
                const actionUrl = form.getAttribute('action') || '';
                const response = await fetch(actionUrl, {
                    method: 'POST',
                    headers: {
                        'Content-Type': 'application/x-www-form-urlencoded; charset=UTF-8',
                        'Accept': 'application/json',
                    },
                    body: params.toString(),
                    cache: 'no-store',
                });

                let data = null;
                try {
                    data = await response.json();
                } catch (_) {
                    data = null;
                }

                if (!data || typeof data.ok !== 'boolean' || typeof data.message !== 'string') {
                    renderResult(resultEl, false, 'Unexpected response from server. Please try again.', []);
                    return;
                }

                const details = [];
                if (typeof data.account === 'string' && data.account) {
                    details.push(['Account name', data.account]);
                }
                if (typeof data.email === 'string' && data.email) {
                    details.push(['Email address', data.email]);
                }

                renderResult(resultEl, data.ok, data.message, details);
                if (data.ok) {
                    form.reset();
                }
            } catch (_) {
                renderResult(resultEl, false, 'Request failed. Please check your connection and try again.', []);
            } finally {
                submitting = false;
                submitBtn.disabled = false;
                submitBtn.textContent = defaultBtnText;
            }
        });
    }

    async function setupResetPage() {
        const requestForm = document.getElementById('reset-request-form');
        const confirmForm = document.getElementById('reset-confirm-form');
        if (!requestForm || !confirmForm) {
            return;
        }
        const token = (new URLSearchParams(window.location.search).get('token') || '').trim();
        if (!token) {
            return;
        }

        requestForm.hidden = true;
        confirmForm.hidden = true;
        const resultEl = requestForm.parentElement.querySelector('.form-result');

        try {
            const params = new URLSearchParams();
            params.append('action', 'verify');
            params.append('token', token);
            const actionUrl = confirmForm.getAttribute('action') || '/reset-api.php';
            const response = await fetch(actionUrl, {
                method: 'POST',
                headers: {
                    'Content-Type': 'application/x-www-form-urlencoded; charset=UTF-8',
                    'Accept': 'application/json',
                },
                body: params.toString(),
                cache: 'no-store',
            });
            const data = await response.json();
            if (data && data.ok === true) {
                const tokenInput = confirmForm.querySelector('input[name="token"]');
                if (tokenInput) {
                    tokenInput.value = token;
                }
                confirmForm.hidden = false;
                return;
            }
            if (resultEl) {
                const msg = (data && typeof data.message === 'string')
                    ? data.message
                    : 'This password reset link is invalid or has expired.';
                renderResult(resultEl, false, msg, []);
                const retryP = document.createElement('p');
                retryP.className = 'form-result-retry';
                const retryLink = document.createElement('a');
                retryLink.href = '/reset';
                retryLink.textContent = 'Request a new reset link';
                retryP.appendChild(retryLink);
                resultEl.appendChild(retryP);
            }
        } catch (_) {
            if (resultEl) {
                renderResult(resultEl, false, 'Unable to verify reset link. Please try again.', []);
            }
        }
    }

    setupResetPage();
    document.querySelectorAll('form[data-account-form]').forEach(setupAccountForm);
})();
