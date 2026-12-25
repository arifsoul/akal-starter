# Panduan Implementasi Akal-MCU di IoT & Mikrokontroler (< 1 MB)

Panduan praktis ini menunjukkan cara menjalankan **Akal-MCU** (AI Bahasa Indonesia 100% offline tanpa internet dan tanpa cloud) di papan mikrokontroler murah seperti **Wemos D1 Mini (ESP8266)**, **ESP32/ESP32-S3**, **RP2040**, **STM32**, dan **nRF52840**.

---

## 1. Pilih Tier Sesuai Papan Mikrokontroler Anda

| Tier & Model | Ukuran Flash | Kebutuhan SRAM | Fungsi Utama | Papan yang Didukung |
| :--- | ---: | ---: | :--- | :--- |
| **Tier 1: `Akal-MCU-Router Q4_0`** | **9,32 KB** (`PROGMEM`) | **1,33 KB** (zero `malloc`) | Klasifikasi 21 intent IoT & safety gate (`LAMPU_ON`, `LAMPU_KEDIP`, `POMPA_ON`, `EMERGENCY_STOP`, dll.) | **Wemos D1 Mini (ESP8266)**, STM32F1/F4, AVR/Mega, RP2040, nRF52, ESP32 |
| **Tier 2: `Akal-MCU-Tiny-1M Q4_0`** | **481,53 KB** | **132 KB** (INT8 KV-Cache) | Generatif: ubah kalimat natural berparameter → JSON IoT (`{"act":"on","dev":"pompa","loc":"blok_c","dur":20}`) | **RP2040 (264 KB)**, **nRF52840 (256 KB)**, **STM32F4/H7**, **ESP32 / ESP32-S3** |

> **Hasil Uji Real Hardware (Wemos D1 Mini / ESP8266EX @ 160 MHz, 0 FPU):**  
> Akurasi **21/21 (100%)**, latensi rata-rata **`18,12 ms`**, sisa SRAM bebas **`43,9 KB`** (*0 byte memory leak* meski WiFi AP + Web Server aktif!).

---

## 2. Cara Flash di Wemos D1 Mini (Arduino IDE — 5 Menit)

1. **Install Board ESP8266** di Arduino IDE:
   - Buka **File → Preferences**, tambahkan di *Additional Boards Manager URLs*:  
     `http://arduino.esp8266.com/stable/package_esp8266com_index.json`
   - Buka **Tools → Board → Boards Manager**, cari `esp8266` lalu klik **Install**.
2. **Buka Sketch**:
   - Buka `mcu/wemos_d1_mini_demo/wemos_d1_mini_demo.ino` (file `akal_mcu_router_q4.h` sudah tersedia di folder yang sama).
3. **Pilih Pengaturan Board**:
   - **Board**: `LOLIN(WEMOS) D1 R2 & mini`
   - **CPU Frequency**: `160 MHz`
   - **Port**: Pilih port USB Wemos (`COMx` / `/dev/ttyUSB0`)
4. **Klik Upload**, lalu buka **Serial Monitor (115200 baud, Line ending: Newline)**.
5. **Uji Langsung**:
   - Lewat Serial Monitor: ketik `hidupin lampu`, `bikin lampu led kedip kedip dong`, `matikan lampu`, atau `bench`.
   - **Lewat HP (Tanpa Kabel/Internet)**: konek WiFi HP ke **`Akal-MCU-Wemos`** (password: **`akalmcu123`**), lalu buka browser ke **`http://192.168.4.1`**.

---

## 3. Cara Pakai di Proyek C/C++ Anda Sendiri (STM32, RP2040, ESP32, Linux)

Cukup salin 1 file header **`akal_mcu_router_q4.h`** ke proyek Anda—nol dependensi eksternal:

```c
#include <stdio.h>
#include "akal_mcu_router_q4.h"

void proses_perintah(const char* teks) {
    AkalQ4RouteResult res;
    akal_mcu_route_q4(teks, &res);

    printf("Intent=%s (%.1f%%)\n", res.intent_name, res.confidence * 100.0f);
    if (res.escalate_tier2) {
        // Perintah mengandung angka/parameter (misal: "set suhu ac aula ke 23 derajat")
        // Teruskan ke Tier 2 (Akal-MCU-Tiny-1M Q4_0) untuk parsing JSON
    }
}
```

Untuk mencoba langsung Tier 1 & Tier 2 di terminal Linux/macOS:
```bash
cd mcu/c99_portable_example
bash run_c99_demo.sh
```

---

## 4. Rujukan & Paper Riset
- **Model & Firmware Lengkap (Hugging Face)**: [`akal-lm/Akal-MCU`](https://huggingface.co/akal-lm/Akal-MCU)
- **Paper Riset Volume 5 (PDF)**: [`Akal_Vol5_MCU_IoT_Research_Paper.pdf`](https://huggingface.co/akal-lm/Akal-MCU/resolve/main/Akal_Vol5_MCU_IoT_Research_Paper.pdf)
