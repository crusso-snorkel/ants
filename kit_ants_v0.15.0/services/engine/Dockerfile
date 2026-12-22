FROM node:26.14.0-bookworm-slim
WORKDIR /srv
COPY package.json package-lock.json ./
RUN npm ci --omit=dev --ignore-scripts
RUN apt-get update && apt-get install -y --no-install-recommends tini && rm -rf /var/lib/apt/lists/*
COPY engine ./engine
COPY public ./public
COPY server.js health.js ./
COPY tasks ./tasks
USER 65534:65534
CMD ["/usr/bin/tini", "-s", "--", "node", "server.js"]
