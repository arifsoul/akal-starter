#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
GOWA_BIN="${GOWA_BIN:-$ROOT_DIR/bin/gowa}"

echo "Starting Akal-CS WhatsApp Bridge on :8090..."
echo "Pastikan Akal-1B sudah aktif di LLM_CHAT_URL (default: http://127.0.0.1:8085/v1/chat/completions"
echo "atau set LLM_CHAT_URL=http://127.0.0.1:11434/v1/chat/completions jika memakai Ollama)."

python3 "$ROOT_DIR/bridge.py" &
BRIDGE_PID=$!

if [ -x "$GOWA_BIN" ]; then
  mkdir -p "$ROOT_DIR/gowa/storages"
  cd "$ROOT_DIR/gowa"
  "$GOWA_BIN" rest \
    --port=3001 \
    --allow-unauthenticated=true \
    --auto-mark-read=true \
    --webhook="http://127.0.0.1:8090/webhook" \
    --webhook-events="message" \
    --webhook-ignore-jids="@g.us"
else
  echo "[INFO] Binary GOWA belum ditemukan di $GOWA_BIN."
  echo "Unduh release Linux/macOS dari: https://github.com/aldinokemal/go-whatsapp-web-multidevice/releases"
  echo "Bridge tetap berjalan di http://127.0.0.1:8090/webhook. Tekan Ctrl+C untuk berhenti."
  wait "$BRIDGE_PID"
fi
