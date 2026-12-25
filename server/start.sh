#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
LOCAL_CARDS="${LOCAL_CARD_DIR:-$(cd "$ROOT/.." && pwd)/card/普通卡}"

cd "$ROOT/admin-web"
if [ ! -x "node_modules/.bin/vite" ] || [ ! -d "node_modules/@rollup/rollup-darwin-arm64" ]; then
  npm ci
fi

cd "$ROOT/football-server"
mkdir -p data
go build -o transcoder ./cmd/transcoder
go build -o data-server ./cmd/server

export LISTEN_ADDR="127.0.0.1:12344"
export ADMIN_PASSWORD=""
export DATABASE_URL=""
export GAME_SERVICE_KEY=""
export LOCAL_CARD_DIR="$LOCAL_CARDS"

./transcoder &
TRANSCODER_PID=$!

./data-server &
API_PID=$!

cleanup() {
  kill "$API_PID" "$TRANSCODER_PID" 2>/dev/null || true
  wait "$API_PID" "$TRANSCODER_PID" 2>/dev/null || true
}
trap cleanup EXIT INT TERM

sleep 0.6
if ! kill -0 "$API_PID" 2>/dev/null || ! kill -0 "$TRANSCODER_PID" 2>/dev/null; then
  echo "API or transcoder startup failed. Check port 12344." >&2
  exit 1
fi

echo "YFootball Admin Console"
echo "  UI:     http://127.0.0.1:5173"
echo "  API:    http://127.0.0.1:12344"
echo "  Cards:  $LOCAL_CARD_DIR"
echo "  Admin:  111 / 111"
echo "  Player: 222 / 222"

cd "$ROOT/admin-web"
npm run dev -- --host 127.0.0.1 --strictPort
