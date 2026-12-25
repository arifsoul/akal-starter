#!/usr/bin/env bash
set -euo pipefail

DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$DIR"

echo "=== [1/2] Compile & Uji Tier 1: Akal-MCU-Router Q4_0 (9.32 KB, Pure ISO C99) ==="
gcc -std=c99 -O3 -Wall -Wextra main_router_q4.c -o main_router_q4 -lm
./main_router_q4

echo "=== [2/2] Compile & Uji Tier 2: Akal-MCU-Tiny-1M Q4_0 (481.5 KB + 132 KB INT8 KV-Cache) ==="
MODEL_BIN="akal_mcu_tinylm_q4.bin"
if [ ! -f "$MODEL_BIN" ]; then
  echo "[INFO] Mengunduh model Q4_0 (481.5 KB) dari Hugging Face (akal-lm/Akal-MCU)..."
  curl -fsSL "https://huggingface.co/akal-lm/Akal-MCU/resolve/main/tinylm/akal_mcu_tinylm_q4.bin" -o "$MODEL_BIN"
fi

gcc -std=c99 -O3 -Wall -Wextra main_tinylm_q4.c -o main_tinylm_q4 -lm
./main_tinylm_q4 "$MODEL_BIN" "nyalakan pompa blok c selama 20 menit"
./main_tinylm_q4 "$MODEL_BIN" "set suhu ac aula ke 23 derajat"
./main_tinylm_q4 "$MODEL_BIN" "hidupkan kipas gudang level 3 selama 15 menit"
