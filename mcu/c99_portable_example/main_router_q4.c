/*
 * Sample Implementasi Minimal Akal-MCU Tier 1 (Q4_0 Portable ISO C99)
 * Cocok untuk: STM32, RP2040/RP2350, nRF52840, ESP32, ESP8266, Linux/macOS/Windows
 *
 * Compile & Jalankan:
 *   gcc -std=c99 -O3 main_router_q4.c -o main_router_q4 -lm
 *   ./main_router_q4 "bikin lampu led kedip kedip dong"
 */

#include <stdio.h>
#include "../wemos_d1_mini_demo/akal_mcu_router_q4.h"

static void run_sample(const char* cmd) {
    AkalQ4RouteResult res;
    akal_mcu_route_q4(cmd, &res);
    printf("Input  : %s\n", cmd);
    printf("Intent : %s (conf=%.1f%%) | Route=%s\n\n",
           res.intent_name,
           res.confidence * 100.0f,
           res.escalate_tier2 ? "TIER-2 (Akal-MCU-Tiny-1M JSON)" : "TIER-1 (Direct GPIO/Relay)");
}

int main(int argc, char** argv) {
    if (argc > 1) {
        run_sample(argv[1]);
        return 0;
    }

    const char* examples[] = {
        "hidupin lampu halaman depan",
        "bikin lampu led kedip kedip dong",
        "hidupin pompa air kebun",
        "bahaya darurat hentikan semua mesin",
        "nyalakan pompa blok c selama 20 menit",
        "set suhu ac aula ke 23 derajat",
    };
    int n = (int)(sizeof(examples) / sizeof(examples[0]));
    for (int i = 0; i < n; i++) {
        run_sample(examples[i]);
    }
    return 0;
}
