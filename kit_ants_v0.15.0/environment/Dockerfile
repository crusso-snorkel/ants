# The agent's image: the practice tasks, the ants command and the UI that `ants ui` serves. Nothing
# here decides the game: the engine is a service. ./build.sh adds tasks/train/, and the replay
# player and public scoring formula to ui/public/.
FROM node:26.14.0-bookworm-slim AS ui
WORKDIR /ui
COPY ui/package.json ui/package-lock.json ./
RUN npm ci
COPY ui ./
RUN node build.js

FROM node:26.14.0-bookworm-slim
COPY ants /usr/local/bin/ants
RUN chmod 755 /usr/local/bin/ants
COPY --from=ui /ui/public /usr/local/share/ants/ui
WORKDIR /app
COPY tasks ./tasks
