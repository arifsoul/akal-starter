/*
 * Sample Implementasi Akal-MCU Tier 1 Q4_0 untuk ESP32 / ESP32-S3 / ESP32-C3
 * Buka langsung di Arduino IDE (pastikan akal_mcu_router_q4.h di folder yang sama).
 *
 * Kebutuhan: 9,32 KB Flash | 1,33 KB SRAM | Zero PSRAM | Zero WiFi | 100% Offline
 */

#include <Arduino.h>
#include "akal_mcu_router_q4.h"

#ifndef LED_BUILTIN
#define LED_BUILTIN 2
#endif

#define PIN_RELAY_POMPA 26
#define PIN_RELAY_LAMPU 27

static bool blink_mode = false;
static bool blink_state = false;
static unsigned long last_blink_ms = 0;

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(PIN_RELAY_POMPA, OUTPUT);
  pinMode(PIN_RELAY_LAMPU, OUTPUT);

  Serial.println("=========================================");
  Serial.println(" Akal-MCU Q4_0 — ESP32 Offline IoT Demo");
  Serial.println(" Ketik perintah IoT Bahasa Indonesia...");
  Serial.println("=========================================");
}

void loop() {
  if (blink_mode && millis() - last_blink_ms >= 250) {
    last_blink_ms = millis();
    blink_state = !blink_state;
    digitalWrite(LED_BUILTIN, blink_state ? HIGH : LOW);
    digitalWrite(PIN_RELAY_LAMPU, blink_state ? HIGH : LOW);
  }

  if (!Serial.available()) return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  if (cmd.length() == 0) return;

  AkalQ4RouteResult res;
  unsigned long t0 = micros();
  akal_mcu_route_q4(cmd.c_str(), &res);
  unsigned long dt = micros() - t0;

  Serial.printf("[AKAL] Intent=%s | Conf=%.1f%% | Time=%lu us\n",
                res.intent_name, res.confidence * 100.0f, dt);

  if (res.escalate_tier2) {
    Serial.println(" -> [TIER-2] Teruskan ke Akal-MCU-Tiny-1M (NL -> JSON).");
    return;
  }

  if (strcmp(res.intent_name, "LAMPU_ON") == 0) {
    blink_mode = false;
    digitalWrite(LED_BUILTIN, HIGH);
    digitalWrite(PIN_RELAY_LAMPU, HIGH);
  } else if (strcmp(res.intent_name, "LAMPU_OFF") == 0) {
    blink_mode = false;
    digitalWrite(LED_BUILTIN, LOW);
    digitalWrite(PIN_RELAY_LAMPU, LOW);
  } else if (strcmp(res.intent_name, "LAMPU_KEDIP") == 0) {
    blink_mode = true;
    last_blink_ms = millis();
  } else if (strcmp(res.intent_name, "POMPA_ON") == 0) {
    digitalWrite(PIN_RELAY_POMPA, HIGH);
  } else if (strcmp(res.intent_name, "POMPA_OFF") == 0 || strcmp(res.intent_name, "EMERGENCY_STOP") == 0) {
    blink_mode = false;
    digitalWrite(LED_BUILTIN, LOW);
    digitalWrite(PIN_RELAY_POMPA, LOW);
    digitalWrite(PIN_RELAY_LAMPU, LOW);
  }
}
