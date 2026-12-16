ARG SERVER_IMAGE=openshores-server:local-debug
FROM ${SERVER_IMAGE}

ARG GAME_GENERATION=modern
ARG GALAXY_GEN=all
ARG MAIL_REPORTS=false

USER root
RUN install -d -m 0755 /etc/openshores \
    && printf '[Settings]\ngameGeneration=%s\ngalaxyGen=%s\nmailReports=%s\n' \
        "${GAME_GENERATION}" "${GALAXY_GEN}" "${MAIL_REPORTS}" \
        > /etc/openshores/scene-master.ini \
    && chmod 0644 /etc/openshores/scene-master.ini
USER openshores

COPY shutdown.conf /var/lib/openshores/shutdown.conf
