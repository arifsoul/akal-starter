# Memory — akal-starter

> Repo publik implementasi ekosistem Model Akal untuk pengguna umum (non-teknis & pemula).

## Tujuan
Menyediakan jalur paling mudah bagi teman-teman dan komunitas umum untuk mencoba menjalankan ekosistem Model Akal (`Akal-1B`, `Akal-Nano-270M`, `Akal-Embed-Indo`, `Akal-Islamic-1B`) secara offline di perangkat masing-masing (Laptop Windows/Mac/Linux maupun HP Android/iPhone).

## Log Keputusan & Catatan Khusus
• 2026-12-22: Memisahkan repo publik `akal-starter` dari repo riset `edge-llm-lab` agar pengguna awam tidak bingung oleh skrip benchmark/training.
• 2026-12-22: Menyediakan 3 jalur utama:
  1. Panduan GUI tanpa terminal (`guides/PANDUAN_HP_ANDROID_IOS.md` via PocketPal AI, `guides/PANDUAN_GUI_LAPTOP.md` via LM Studio & Jan.ai).
  2. Installer 1-baris Ollama (`install.sh` & `install.ps1`) + `ollama/Modelfile.*` dengan template Gemma-3 yang presisi.
  3. Web UI Chat + RAG Dokumen Lokal (`web-rag/app.py`, `web-rag/index.html`) menggunakan `llama-cpp-python` dan `email.parser.BytesParser` (kompatibel Python 3.8–3.14+ tanpa modul `cgi`).
• 2026-12-24: Menambahkan tutorial implementasi RAG (`guides/PANDUAN_IMPLEMENTASI_RAG.md`), skrip CLI RAG praktis (`web-rag/rag_cli.py`), serta skrip 1-perintah `web-rag/run_rag.sh` dan `web-rag/run_rag.ps1`.
• 2026-12-25: Menambahkan paket sample implementasi **Akal-MCU (IoT & Mikrokontroler)** di `mcu/` (`wemos_d1_mini_demo/`, `esp32_relay_demo/`, `c99_portable_example/`) serta panduan `guides/PANDUAN_MCU_IOT.md` dan Cara 4 di `README.md`.

- [2026-12-27] Penambahan modul standar CS WhatsApp (`whatsapp-cs/`: `bridge.py`, `rag_cs.py`, `start.sh`, `knowledge/` PT Nusantara Jaya Mandiri dummy) dan panduan resmi `guides/PANDUAN_CS_WHATSAPP.md` yang mendokumentasikan 3 Standar Wajib CS untuk Model 1B (System Prompt Positif, Ekspansi Sinonim Query CS, dan Post-Processing `_clean_cs_reply`).
