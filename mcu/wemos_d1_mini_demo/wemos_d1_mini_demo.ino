/*
 * ============================================================================
 *  Akal-MCU Live Demo & Hardware Benchmark — Wemos D1 Mini (ESP8266EX)
 * ============================================================================
 *  Fitur Lengkap dalam 1 Firmware (Zero External Library, 100% Offline):
 *    1. Automated On-Chip Benchmark (21 unseen test cases) — ukur akurasi,
 *       latensi real (us/ms), Free Heap SRAM, & Sketch Size langsung di ESP8266.
 *    2. Interactive Serial Console (115200 baud) — ketik perintah IoT bebas
 *       atau ketik `bench` untuk mengulang benchmark kapan saja.
 *    3. Built-in Offline WiFi Web Demo (AP: "Akal-MCU-Wemos" / pass: "akalmcu123")
 *       Buka http://192.168.4.1 dari HP untuk demo langsung tanpa kabel/internet!
 *
 *  Hardware Target : LOLIN (WEMOS) D1 R2 & mini (ESP8266EX, 4MB Flash, 80KB RAM)
 *  Pengaturan IDE  : Board = LOLIN(WEMOS) D1 R2 & mini | CPU Freq = 160 MHz (disarankan)
 *  Model           : Akal-MCU-Router Q4_0 (9.28 KB PROGMEM | 1.33 KB Static RAM)
 * ============================================================================
 */

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include "akal_mcu_router_q4.h"

/* Konfigurasi Pin Wemos D1 Mini */
#define PIN_LED_ONBOARD LED_BUILTIN /* GPIO2 (D4) — Active-LOW (LOW = NYALA) */
#define PIN_RELAY_POMPA D1          /* GPIO5 */
#define PIN_RELAY_LAMPU D2          /* GPIO4 */

/* Konfigurasi WiFi AP Offline untuk Demo HP */
static const char* AP_SSID = "Akal-MCU-Wemos";
static const char* AP_PASS = "akalmcu123";
ESP8266WebServer server(80);

/* State perangkat untuk ditampilkan di Serial & Web UI */
static bool state_lampu = false;
static bool state_blink = false;
static bool blink_led_on = false;
static unsigned long last_blink_ms = 0;
static bool state_pompa = false;
static bool state_darurat = false;

typedef struct {
  const char* text;
  const char* expected;
} BenchCase;

static const BenchCase BENCH_CASES[21] = {
  {"hidupin pompa air kebun", "POMPA_ON"},
  {"stop aliran pompa irigasi", "POMPA_OFF"},
  {"pantau kondisi kelembapan tanah", "CEK_KELEMBAPAN"},
  {"berapa nilai ph kolam ikan", "CEK_PH_AIR"},
  {"jalankan siram otomatis sekarang", "SIRAM_OTOMATIS"},
  {"bahaya darurat hentikan semua mesin", "EMERGENCY_STOP"},
  {"cek panas temperatur mesin", "CEK_SUHU_MESIN"},
  {"apakah vibrasi motor abnormal", "CEK_GETARAN"},
  {"deteksi gas bocor di ruangan", "CEK_GAS_BOCOR"},
  {"laporan kondisi alat saat ini", "STATUS_SISTEM"},
  {"hidupin lampu halaman depan", "LAMPU_ON"},
  {"padamkan lampu ruang utama", "LAMPU_OFF"},
  {"nyalain pendingin ac masjid", "AC_ON"},
  {"matiin ac ruang kantor", "AC_OFF"},
  {"tolong bukakan pagar utama", "BUKA_GERBANG"},
  {"tutup portal gerbang depan", "TUTUP_GERBANG"},
  {"jam berapa waktu adzan isya", "JADWAL_ADZAN"},
  {"hidupkan pengeras suara toa", "SPEAKER_ON"},
  {"nyalakan pompa blok c selama 20 menit", "ESCALATE_TINYLM"},
  {"set suhu ac aula ke 23 derajat", "ESCALATE_TINYLM"},
  {"selamat malam apa kabar", "UNKNOWN_IGNORE"},
};

static String execute_action(const AkalQ4RouteResult& res) {
  if (res.escalate_tier2) {
    return "ESCALATE -> Perintah berparameter, teruskan ke Tier-2 (Tiny-1M / Gateway).";
  }
  if (strcmp(res.intent_name, "LAMPU_ON") == 0) {
    state_lampu = true;
    state_blink = false;
    state_darurat = false;
    digitalWrite(PIN_LED_ONBOARD, LOW);
    digitalWrite(PIN_RELAY_LAMPU, HIGH);
    return "GPIO: LED Onboard & Relay LAMPU (D2) -> ON";
  }
  if (strcmp(res.intent_name, "LAMPU_OFF") == 0) {
    state_lampu = false;
    state_blink = false;
    digitalWrite(PIN_LED_ONBOARD, HIGH);
    digitalWrite(PIN_RELAY_LAMPU, LOW);
    return "GPIO: LED Onboard & Relay LAMPU (D2) -> OFF";
  }
  if (strcmp(res.intent_name, "LAMPU_KEDIP") == 0) {
    state_lampu = true;
    state_blink = true;
    state_darurat = false;
    last_blink_ms = millis();
    return "GPIO: Mode LED KEDIP-KEDIP (250ms) -> AKTIF! (ketik 'matikan lampu' utk berhenti)";
  }
  if (strcmp(res.intent_name, "POMPA_ON") == 0) {
    state_pompa = true;
    state_darurat = false;
    digitalWrite(PIN_RELAY_POMPA, HIGH);
    return "GPIO: Relay POMPA (D1) -> ON";
  }
  if (strcmp(res.intent_name, "POMPA_OFF") == 0) {
    state_pompa = false;
    digitalWrite(PIN_RELAY_POMPA, LOW);
    return "GPIO: Relay POMPA (D1) -> OFF";
  }
  if (strcmp(res.intent_name, "EMERGENCY_STOP") == 0) {
    state_lampu = false;
    state_blink = false;
    state_pompa = false;
    state_darurat = true;
    digitalWrite(PIN_RELAY_POMPA, LOW);
    digitalWrite(PIN_RELAY_LAMPU, LOW);
    for (int i = 0; i < 3; i++) {
      digitalWrite(PIN_LED_ONBOARD, LOW);  delay(80);
      digitalWrite(PIN_LED_ONBOARD, HIGH); delay(80);
    }
    return "SAFETY CUTOFF: Semua relay diputus, alarm darurat aktif!";
  }
  if (strcmp(res.intent_name, "STATUS_SISTEM") == 0) {
    return String("INFO: Heap=") + ESP.getFreeHeap() + " B | CPU=" + ESP.getCpuFreqMHz() +
           " MHz | Lampu=" + (state_lampu ? "ON" : "OFF") + " | Pompa=" + (state_pompa ? "ON" : "OFF");
  }
  if (strcmp(res.intent_name, "UNKNOWN_IGNORE") == 0) {
    return "IGNORE: Bukan perintah perangkat IoT.";
  }
  return String("OK: Intent ") + res.intent_name + " diterima (siap dihubungkan ke sensor/aktuator).";
}

static void run_hardware_benchmark() {
  Serial.println();
  Serial.println(F("============================================================"));
  Serial.println(F(" AKAL-MCU HARDWARE BENCHMARK — WEMOS D1 MINI (ESP8266EX)"));
  Serial.println(F("============================================================"));
  uint32_t heap_before = ESP.getFreeHeap();

  int correct = 0;
  unsigned long sum_us = 0;
  unsigned long min_us = 99999999UL;
  unsigned long max_us = 0;

  for (int i = 0; i < 21; i++) {
    AkalQ4RouteResult res;
    unsigned long t0 = micros();
    akal_mcu_route_q4(BENCH_CASES[i].text, &res);
    unsigned long dt = micros() - t0;

    yield(); /* Beri napas ke watchdog ESP8266 */

    bool ok = (strcmp(res.intent_name, BENCH_CASES[i].expected) == 0);
    if (ok) correct++;
    sum_us += dt;
    if (dt < min_us) min_us = dt;
    if (dt > max_us) max_us = dt;

    Serial.printf("[%02d] %-38s -> %-15s (%5.1f%%) %5lu us [%s]\n",
                  i + 1, BENCH_CASES[i].text, res.intent_name,
                  res.confidence * 100.0f, dt, ok ? "OK" : "FAIL");
  }

  uint32_t heap_after = ESP.getFreeHeap();
  float avg_us = (float)sum_us / 21.0f;

  Serial.println(F("------------------------------------------------------------"));
  Serial.printf("BENCH_SUMMARY_JSON={\"board\":\"Wemos_D1_Mini_ESP8266\",\"cpu_mhz\":%u,"
                "\"flash_real_kb\":%u,\"sketch_kb\":%.1f,\"heap_before_b\":%u,"
                "\"heap_after_b\":%u,\"correct\":%d,\"total\":21,\"acc_pct\":%.2f,"
                "\"lat_avg_us\":%.1f,\"lat_min_us\":%lu,\"lat_max_us\":%lu}\n",
                ESP.getCpuFreqMHz(),
                ESP.getFlashChipRealSize() / 1024,
                ESP.getSketchSize() / 1024.0f,
                heap_before,
                heap_after,
                correct,
                (correct * 100.0f) / 21.0f,
                avg_us,
                min_us,
                max_us);
  Serial.println(F("============================================================"));
  Serial.println(F("Ketik perintah IoT Bahasa Indonesia (atau 'bench' utk ulang):"));
}

/* Halaman Web Demo Offline (tersimpan di PROGMEM agar 0 byte SRAM) */
static const char HTML_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html lang="id"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Akal-MCU Wemos D1 Mini</title>
<style>
body{font-family:system-ui,sans-serif;background:#0f172a;color:#f8fafc;margin:0;padding:18px}
.box{max-width:460px;margin:0 auto;background:#1e293b;padding:18px;border-radius:14px;border:1px solid #334155}
h2{margin:0 0 6px;font-size:1.25rem;color:#38bdf8}
.sub{font-size:.82rem;color:#94a3b8;margin-bottom:14px}
input{width:100%;box-sizing:border-box;padding:11px;border-radius:8px;border:1px solid #475569;background:#0f172a;color:#fff;font-size:1rem}
button{width:100%;margin-top:10px;padding:11px;border:0;border-radius:8px;background:#0284c7;color:#fff;font-weight:700;font-size:1rem;cursor:pointer}
.chips{display:flex;flex-wrap:wrap;gap:6px;margin:12px 0}
.chip{background:#334155;color:#e2e8f0;padding:6px 10px;border-radius:999px;font-size:.78rem;cursor:pointer;border:0}
pre{background:#020617;padding:12px;border-radius:8px;font-size:.82rem;overflow:auto;color:#34d399;white-space:pre-wrap}
</style></head><body><div class="box">
<h2>Akal-MCU &bull; Wemos D1 Mini</h2>
<div class="sub">100% Offline Q4_0 (9,28 KB PROGMEM) di ESP8266EX</div>
<input id="q" placeholder="Ketik perintah, misal: hidupin lampu..." />
<button onclick="send()">Kirim ke Mikrokontroler</button>
<div class="chips">
  <button class="chip" onclick="go('hidupin lampu')">hidupin lampu</button>
  <button class="chip" onclick="go('lampu kedip kedip')">lampu kedip</button>
  <button class="chip" onclick="go('matikan lampu')">matikan lampu</button>
  <button class="chip" onclick="go('hidupin pompa kebun')">hidupin pompa</button>
  <button class="chip" onclick="go('darurat matikan semua')">darurat stop</button>
  <button class="chip" onclick="go('set suhu ac aula ke 23 derajat')">set ac 23&deg;C</button>
  <button class="chip" onclick="go('cek status sistem')">status sistem</button>
</div>
<pre id="out">Siap menerima perintah...</pre>
</div>
<script>
function go(t){document.getElementById('q').value=t;send();}
async function send(){
  const q=document.getElementById('q').value.trim(); if(!q)return;
  const r=await fetch('/api/route?q='+encodeURIComponent(q));
  document.getElementById('out').textContent=await r.text();
}
</script></body></html>
)rawliteral";

static void handle_root() {
  server.send_P(200, "text/html", HTML_PAGE);
}

static void handle_api_route() {
  String q = server.arg("q");
  q.trim();
  if (q.length() == 0) {
    server.send(400, "text/plain", "Parameter q kosong.");
    return;
  }
  AkalQ4RouteResult res;
  unsigned long t0 = micros();
  akal_mcu_route_q4(q.c_str(), &res);
  unsigned long dt = micros() - t0;
  String act = execute_action(res);

  String body = "Input      : " + q + "\n"
              + "Intent     : " + String(res.intent_name) + "\n"
              + "Confidence : " + String(res.confidence * 100.0f, 1) + "%\n"
              + "Latency    : " + String(dt) + " us (" + String(dt / 1000.0f, 2) + " ms)\n"
              + "Tier       : " + String(res.escalate_tier2 ? "TIER-2 (Escalate)" : "TIER-1 (Direct MCU)") + "\n"
              + "Action     : " + act + "\n"
              + "Free SRAM  : " + String(ESP.getFreeHeap()) + " bytes (" + String(ESP.getCpuFreqMHz()) + " MHz)";
  server.send(200, "text/plain", body);
}

void setup() {
  Serial.begin(115200);
  delay(300);

  pinMode(PIN_LED_ONBOARD, OUTPUT);
  pinMode(PIN_RELAY_POMPA, OUTPUT);
  pinMode(PIN_RELAY_LAMPU, OUTPUT);
  digitalWrite(PIN_LED_ONBOARD, HIGH); /* OFF */
  digitalWrite(PIN_RELAY_POMPA, LOW);
  digitalWrite(PIN_RELAY_LAMPU, LOW);

  /* Nyalakan WiFi Access Point Offline untuk demo via browser HP */
  WiFi.persistent(false);
  WiFi.disconnect(true);
  delay(100);
  WiFi.mode(WIFI_AP);
  bool ap_ok = WiFi.softAP(AP_SSID, AP_PASS, 1, false, 4);
  server.on("/", handle_root);
  server.on("/api/route", handle_api_route);
  server.begin();

  /* Kedip LED 2x sebagai tanda fisik WiFi AP sudah aktif */
  for (int i = 0; i < 2; i++) {
    digitalWrite(PIN_LED_ONBOARD, LOW);  delay(120);
    digitalWrite(PIN_LED_ONBOARD, HIGH); delay(120);
  }

  Serial.println();
  Serial.printf("[WIFI AP] Status=%s | SSID=%s | PASS=%s | URL=http://%s\n",
                ap_ok ? "READY" : "FAILED",
                AP_SSID, AP_PASS, WiFi.softAPIP().toString().c_str());

  /* Jalankan benchmark otomatis sekali saat boot */
  run_hardware_benchmark();
}

void loop() {
  server.handleClient();

  /* Non-blocking LED blink (tidak mengganggu WiFi/Serial) */
  if (state_blink && (millis() - last_blink_ms >= 250)) {
    last_blink_ms = millis();
    blink_led_on = !blink_led_on;
    digitalWrite(PIN_LED_ONBOARD, blink_led_on ? LOW : HIGH);
    digitalWrite(PIN_RELAY_LAMPU, blink_led_on ? HIGH : LOW);
  }

  if (!Serial.available()) return;
  String input = Serial.readStringUntil('\n');
  input.trim();
  if (input.length() == 0) return;

  if (input.equalsIgnoreCase("bench")) {
    run_hardware_benchmark();
    return;
  }

  AkalQ4RouteResult res;
  unsigned long t0 = micros();
  akal_mcu_route_q4(input.c_str(), &res);
  unsigned long dt = micros() - t0;
  String act = execute_action(res);

  Serial.printf("\n[INPUT] %s\n", input.c_str());
  Serial.printf("[AKAL ] Intent=%s | Conf=%.1f%% | Time=%lu us (%.2f ms) | Heap=%u B\n",
                res.intent_name, res.confidence * 100.0f, dt, dt / 1000.0f, ESP.getFreeHeap());
  Serial.printf("[ACT  ] %s\n", act.c_str());
}
