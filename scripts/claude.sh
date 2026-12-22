#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ENV_FILE="$REPO_ROOT/.env"

if [[ ! -f "$ENV_FILE" ]]; then
  echo "Error: $ENV_FILE not found." >&2
  exit 1
fi

set -a
# shellcheck disable=SC1090
source "$ENV_FILE"
set +a

if [[ -z "${ANTHROPIC_API_KEY:-}" ]]; then
  echo "Error: ANTHROPIC_API_KEY is not set in $ENV_FILE." >&2
  exit 1
fi

export CLAUDE_CONFIG_DIR="$HOME/.claude-snorkel-ants"
mkdir -p "$CLAUDE_CONFIG_DIR"

echo "Launching Claude Code with Snorkel ants config ($CLAUDE_CONFIG_DIR)"
if [[ -n "${ANTHROPIC_USER_ID:-}" ]]; then
  echo "ANTHROPIC_USER_ID=$ANTHROPIC_USER_ID"
fi

exec claude "$@"
