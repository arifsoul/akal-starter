# Akal-MCU — Sample Kode Implementasi IoT & Mikrokontroler (< 1 MB)

Folder ini berisi 3 contoh kode siap pakai untuk menjalankan **Akal-MCU** (AI Bahasa Indonesia 100% offline dalam **Pure ISO C99**, tanpa OS Linux dan tanpa *library* eksternal).

Model resmi & Paper Volume 5 tersedia publik di: **[`huggingface.co/akal-lm/Akal-MCU`](https://huggingface.co/akal-lm/Akal-MCU)**.

## Daftar Sample Implementasi

1. **`wemos_d1_mini_demo/`** — **Wemos D1 Mini (ESP8266EX)** *(Sudah diuji langsung di hardware fisik: 21/21 = 100%, 18,12 ms @ 160 MHz, 0 B memory leak)*
   - Termasuk `akal_mcu_router_q4.h` (`9,32 KB PROGMEM`, `1,33 KB RAM`, 21 intent termasuk `LAMPU_KEDIP`), benchmark otomatis 21 kasus uji, Serial interaktif, dan **WiFi AP Web UI Offline** (`Akal-MCU-Wemos` → `http://192.168.4.1`).
2. **`esp32_relay_demo/`** — **ESP32 / ESP32-S3 / ESP32-C3**
   - Contoh ringkas kontrol LED/Relay GPIO + mode kedip *non-blocking* + deteksi eskalasi ke Tier 2.
3. **`c99_portable_example/`** — **General Non-ESP (STM32, RP2040, nRF52840, Linux, macOS)**
   - `main_router_q4.c`: Contoh minimal (~35 baris) memanggil Tier 1 Router Q4_0 (`9,32 KB`).
   - `main_tinylm_q4.c`: Runtime Tier 2 `Akal-MCU-Tiny-1M Q4_0` (`481,5 KB` Flash, `132 KB` INT8 KV-Cache) untuk parsing perintah natural → JSON IoT.
   - `run_c99_demo.sh`: Skrip 1-perintah untuk *compile* dan menguji Tier 1 & Tier 2 di terminal.

## Uji Cepat di Terminal (Tanpa Hardware MCU Dulu)

```bash
cd mcu/c99_portable_example
bash run_c99_demo.sh
```

Lihat panduan lengkap *flash* Arduino IDE & arsitektur di [`guides/PANDUAN_MCU_IOT.md`](../guides/PANDUAN_MCU_IOT.md).
