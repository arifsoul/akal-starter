#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")"

if [ ! -d ".venv" ]; then
  echo "[1/3] Membuat virtual environment (.venv)..."
  python3 -m venv .venv
fi

# shellcheck disable=SC1091
source .venv/bin/activate

echo "[2/3] Memeriksa & memasang dependensi..."
pip install -q -r requirements.txt

if [ "${1:-}" = "--cli" ]; then
  shift
  echo "[3/3] Menjalankan Akal RAG CLI..."
  exec python3 rag_cli.py "$@"
else
  echo "[3/3] Menjalankan Web UI RAG di http://localhost:8000 ..."
  exec python3 app.py
fi
