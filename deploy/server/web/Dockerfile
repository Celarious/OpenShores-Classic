FROM ubuntu:22.04

ARG DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        apache2 ca-certificates curl php-fpm php-cli php-sqlite3 libqt5gui5 libqt5network5 \
        libgl1 libglu1-mesa libopenal1 libqt5opengl5 libqt5sql5-psql libsdl2-2.0-0 util-linux \
    && rm -rf /var/lib/apt/lists/* \
    && a2enmod proxy proxy_fcgi cache cache_disk remoteip \
    && a2disconf serve-cgi-bin \
    && a2dissite 000-default \
    && useradd --create-home --uid 1000 --shell /bin/bash openshores \
    && install -d /opt/openshores/www /opt/openshores/bin /opt/openshores/lib \
    && install -d -o www-data -g www-data -m 0750 /var/cache/apache2/mod_cache_disk \
    && install -d -o root -g www-data -m 0755 /run/php \
    && install -d -o 1000 -g 1000 /var/lib/openshores/reports \
    && install -d -o www-data -g www-data -m 0750 /var/lib/openshores/news \
    && ln -s /usr/sbin/php-fpm* /usr/sbin/php-fpm \
    && sed -i 's|^error_log = .*|error_log = /proc/self/fd/2|' /etc/php/*/fpm/php-fpm.conf

COPY openshores.conf /etc/apache2/sites-available/openshores.conf
COPY php-fpm-openshores.conf /tmp/php-fpm-openshores.conf
RUN for d in /etc/php/*/fpm/pool.d; do install -m 0644 /tmp/php-fpm-openshores.conf "$d/zz-openshores.conf"; done \
    && rm -f /tmp/php-fpm-openshores.conf
COPY index.php status-common.php smtp-mailer.php reset-api.php account-api.php server-status.php server-status.js account-form.js playerson.php galactic.php styles.css api-status.php news-common.php api-news.php news.php admin-news.php standings.php avatars.php navbar.php health.php /opt/openshores/www/
COPY images/ /opt/openshores/www/images/
COPY fonts/ /opt/openshores/www/fonts/
COPY register.php reset.php emailchange.php passchange.php status.php /opt/openshores/www/
COPY entrypoint.sh /usr/local/bin/openshores-web
COPY bin/AuServerStatus /opt/openshores/bin/AuServerStatus
COPY bin/AuEmpireReport /opt/openshores/bin/AuEmpireReport
COPY bin/AuAcctNew bin/AuAcctEmail bin/AuAcctPassword bin/AuAcctSendPassword /opt/openshores/bin/
COPY lib/ /opt/openshores/lib/
COPY generate-standings.sh /opt/openshores/bin/generate-standings
COPY generate-avatars.sh /opt/openshores/bin/generate-avatars
COPY generate-chat.sh /opt/openshores/bin/generate-chat
COPY generate-chat.php /opt/openshores/bin/generate-chat.php
COPY report-scheduler.sh /opt/openshores/bin/report-scheduler

RUN chmod 0755 /usr/local/bin/openshores-web /opt/openshores/bin/AuServerStatus \
        /opt/openshores/bin/AuEmpireReport /opt/openshores/bin/AuAcct* \
        /opt/openshores/bin/generate-standings \
        /opt/openshores/bin/generate-avatars \
        /opt/openshores/bin/generate-chat \
        /opt/openshores/bin/report-scheduler \
    && a2ensite openshores \
    && php -l /opt/openshores/www/index.php \
    && php -l /opt/openshores/www/status-common.php \
    && php -l /opt/openshores/www/smtp-mailer.php \
    && php -l /opt/openshores/www/reset-api.php \
    && php -l /opt/openshores/www/account-api.php \
    && php -l /opt/openshores/www/server-status.php \
    && php -l /opt/openshores/www/playerson.php \
    && php -l /opt/openshores/www/galactic.php \
    && php -l /opt/openshores/www/api-status.php \
    && php -l /opt/openshores/www/news-common.php \
    && php -l /opt/openshores/www/api-news.php \
    && php -l /opt/openshores/www/news.php \
    && php -l /opt/openshores/www/admin-news.php \
    && php -l /opt/openshores/www/standings.php \
    && php -l /opt/openshores/www/avatars.php \
    && php -l /opt/openshores/bin/generate-chat.php \
    && php -l /opt/openshores/www/navbar.php \
    && php -l /opt/openshores/www/register.php \
    && php -l /opt/openshores/www/reset.php \
    && php -l /opt/openshores/www/emailchange.php \
    && php -l /opt/openshores/www/passchange.php \
    && php -l /opt/openshores/www/status.php \
    && php -l /opt/openshores/www/health.php \
    && /usr/sbin/php-fpm -t \
    && apache2ctl -t

EXPOSE 80
STOPSIGNAL SIGTERM
ENTRYPOINT ["/usr/local/bin/openshores-web"]
