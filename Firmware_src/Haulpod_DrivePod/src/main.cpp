/*
 * Node 2: Drive Pod Master (ESP32 #2) + Wi-Fi access point + antarmuka web smartphone
 * Modular Drive Pod for Power-Assisted Trolley
 * Proyek PlatformIO (Arduino framework) -> simpan sebagai src/main.cpp (+ src/web_ui.h)
 *
 * Pinout:
 *   BTS7960 RPWM -> GPIO25      (PWM maju)
 *   BTS7960 LPWM -> GPIO26      (PWM mundur)
 *   BTS7960 R_EN + L_EN -> GPIO27 (dijumper jadi satu; pull-down 10k ke GND)
 *   ACS712 OUT (lewat pembagi 10k/20k) -> GPIO35 (ADC1)
 *   Sensor tegangan 0-25V OUT (S)      -> GPIO34 (ADC1)
 *
 * Yang ditambahkan di versi ini:
 *   - Mode WIFI_AP_STA: access point "HAULPOD" untuk smartphone, ESP-NOW tetap di channel yang sama
 *   - Web server pada task FreeRTOS terpisah (core 0), sehingga loop kontrol motor (core 1)
 *     tidak pernah tertahan oleh klien web yang lambat. Failsafe 300 ms tetap berjalan normal.
 *   - Endpoint: /  (halaman), /api/telemetry (JSON), /api/reset (reset penghitung)
 *   - Estimasi persen baterai, daya (W), peringatan arus tinggi, pencatat puncak arus per run
 *
 * Cara akses: sambungkan smartphone ke Wi-Fi "HAULPOD", buka http://192.168.4.1
 */

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <esp_netif.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "web_ui.h"

// =====================================================================
//  Proteksi baterai: false = nonaktif (uji meja), true = aktif (mode normal)
//  Set true setelah VBAT_CAL dikalibrasi dan baterai sungguhan dipakai.
// =====================================================================
#define ENABLE_BATTERY_PROTECTION false

// ---------- Pin ----------
#define PIN_RPWM     25
#define PIN_LPWM     26
#define PIN_EN       27
#define PIN_I_SENSE  35
#define PIN_V_SENSE  34

// ---------- Wi-Fi access point ----------
const char*    AP_SSID          = "HAULPOD";
const char*    AP_PASS          = "HnMHAULPOD";   // minimal 8 karakter
const uint8_t  AP_MAX_CLIENTS   = 2;

// ---------- Konfigurasi umum ----------
const uint8_t  WIFI_CHANNEL     = 1;      // sama dengan remote (AP dan ESP-NOW memakai channel ini)
const uint8_t  PACKET_MAGIC     = 0xA5;
const uint32_t LINK_TIMEOUT_MS  = 300;    // failsafe

// PWM
const uint32_t PWM_FREQ_HZ      = 20000;
const uint8_t  PWM_BITS         = 10;     // duty 0..1023
const int      MAX_PWM_PERCENT  = 60;     // batas duty untuk pengujian; naikkan bertahap

// Ramp (unit throttle per tick 10 ms; skala penuh = 1000)
const int ACCEL_PER_TICK        = 12;
const int DECEL_PER_TICK        = 30;

// ACS712 20A (100 mV/A), output dibagi 2/3 oleh pembagi tegangan
const float ACS_GAIN_A_PER_V_ADC = 15.0f;

// Sensor tegangan 0-25V (rasio 5:1)
const float VBAT_RATIO          = 5.0f;
const float VBAT_CAL            = 1.00f;

// Proteksi
const float    OC_WARN_A        = 10.0f;  // peringatan di smartphone
const float    OC_SOFT_A        = 12.0f;
const uint32_t OC_SOFT_TIME_MS  = 500;
const float    OC_HARD_A        = 18.0f;
const float    FUSE_RATING_A    = 15.0f;  // dipakai untuk menghitung run yang lolos (tujuan inrush)
const uint32_t FAULT_COOLDOWN_MS = 3000;
const float    VBAT_CUTOFF_V    = 9.0f;
const uint32_t VBAT_LOW_TIME_MS = 2000;

// Estimasi persen baterai: kompensasi tegangan jatuh akibat resistansi internal pack.
// Nilai awal perkiraan; ubah setelah membandingkan tegangan diam dan tegangan saat beban.
const float PACK_RESISTANCE_OHM = 0.10f;

// Persen baterai hanya diperbarui saat beban ringan. Di bawah beban, tegangan pack turun
// (sag) sehingga estimasi dari tegangan akan terbaca terlalu rendah, lalu pulih setelah beban dilepas.
const float    SOC_REST_CURRENT_A = 1.0f;   // di atas arus ini dianggap "sedang dibebani"
const uint32_t SOC_REST_SETTLE_MS = 3000;   // tunggu sekian ms setelah beban hilang sebelum memperbarui

// ---------- Format paket (HARUS identik dengan remote) ----------
typedef struct __attribute__((packed)) {
  uint8_t magic;
  uint8_t seq;
  int16_t throttle;
  int16_t steer;
  uint8_t mode;
  uint8_t checksum;
} ControlPacket;

// ---------- Paket telemetri Drive Pod -> Remote (12 byte, 5 Hz) ----------
typedef struct __attribute__((packed)) {
  uint8_t  magic;      // 0x5A
  uint8_t  seq;
  uint16_t vbat_cV;    // 0.01 V
  uint16_t cur_cA;     // 0.01 A (nilai absolut)
  uint8_t  soc;        // 0..100
  uint8_t  fault;      // 0 none, 1 overcurrent, 2 low batt
  uint8_t  alert;      // 0..3
  int16_t  cmd;        // -1000..1000
  uint8_t  checksum;   // XOR byte sebelumnya
} TelemetryPacket;
#define TELEM_MAGIC 0x5A

// ---------- Telemetri (ditulis loop kontrol, dibaca task web) ----------
typedef struct {
  float    vbat, current, power, peakA, lastPeakA;
  int      soc, cmd;
  uint8_t  mode, link, fault, alert;
  uint32_t starts, startsOk, uptimeS, rxGood, rxBad;
} Telemetry;

static portMUX_TYPE telMux = portMUX_INITIALIZER_UNLOCKED;
static Telemetry tel = {};

// ---------- Status bersama (diisi callback ESP-NOW) ----------
static portMUX_TYPE rxMux = portMUX_INITIALIZER_UNLOCKED;
static ControlPacket rxPkt;
static uint32_t lastRxMs = 0;
static bool everReceived = false;
static volatile uint32_t rxGood = 0;
static volatile uint32_t rxBad = 0;
static uint8_t remoteMac[6] = {0};   // dipelajari dari paket kontrol yang valid
static bool remoteMacValid = false;

// ---------- Status kontrol ----------
enum FaultType { FAULT_NONE = 0, FAULT_OVERCURRENT, FAULT_LOW_BATT };
static FaultType fault = FAULT_NONE;
static uint32_t faultMs = 0;

static int cmdCurrent = 0;
static float zeroMv = 1667.0f;
static float currentA = 0.0f;       // arus terfilter
static float currentInstA = 0.0f;   // arus sesaat (tanpa filter EMA) untuk pencatat puncak
static float vbat = 0.0f;

// Pencatat puncak arus per run (dari gerak mulai sampai berhenti)
static volatile bool resetRequested = false;
static bool moving = false;
static uint32_t moveStartMs = 0;
static float peakA = 0.0f;
static float lastPeakA = 0.0f;
static uint32_t startCount = 0;
static uint32_t startsOk = 0;

// ---------- Web server ----------
static WebServer server(80);
static DNSServer dnsServer;   // captive portal: jawab semua nama domain dengan IP access point

// ---------- PWM kompatibel core 2.x dan 3.x ----------
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  static void pwmBegin() {
    ledcAttach(PIN_RPWM, PWM_FREQ_HZ, PWM_BITS);
    ledcAttach(PIN_LPWM, PWM_FREQ_HZ, PWM_BITS);
  }
  static void pwmWriteR(uint32_t d) { ledcWrite(PIN_RPWM, d); }
  static void pwmWriteL(uint32_t d) { ledcWrite(PIN_LPWM, d); }
#else
  #define CH_R 0
  #define CH_L 1
  static void pwmBegin() {
    ledcSetup(CH_R, PWM_FREQ_HZ, PWM_BITS);
    ledcSetup(CH_L, PWM_FREQ_HZ, PWM_BITS);
    ledcAttachPin(PIN_RPWM, CH_R);
    ledcAttachPin(PIN_LPWM, CH_L);
  }
  static void pwmWriteR(uint32_t d) { ledcWrite(CH_R, d); }
  static void pwmWriteL(uint32_t d) { ledcWrite(CH_L, d); }
#endif

// ---------- Callback ESP-NOW ----------
static uint8_t calcChecksum(const ControlPacket &p) {
  const uint8_t *b = (const uint8_t *)&p;
  uint8_t x = 0;
  for (size_t i = 0; i < sizeof(ControlPacket) - 1; i++) x ^= b[i];
  return x;
}

static void handlePacket(const uint8_t *mac, const uint8_t *data, int len) {
  if (len != (int)sizeof(ControlPacket)) { rxBad++; return; }
  ControlPacket p;
  memcpy(&p, data, sizeof(p));
  if (p.magic != PACKET_MAGIC) { rxBad++; return; }
  if (p.checksum != calcChecksum(p)) { rxBad++; return; }
  p.throttle = constrain(p.throttle, (int16_t)-1000, (int16_t)1000);

  portENTER_CRITICAL(&rxMux);
  rxPkt = p;
  lastRxMs = millis();
  everReceived = true;
  if (mac) { memcpy(remoteMac, mac, 6); remoteMacValid = true; }
  portEXIT_CRITICAL(&rxMux);
  rxGood++;
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onDataRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  handlePacket(info ? info->src_addr : nullptr, data, len);
}
#else
void onDataRecv(const uint8_t *mac, const uint8_t *data, int len) {
  handlePacket(mac, data, len);
}
#endif

// ---------- Sensor ----------
static float readMvAvg(uint8_t pin, int samples = 16) {
  uint32_t sum = 0;
  for (int i = 0; i < samples; i++) sum += analogReadMilliVolts(pin);
  return (float)sum / samples;
}

static int readRawAvg(uint8_t pin, int samples = 16) {
  uint32_t sum = 0;
  for (int i = 0; i < samples; i++) sum += analogRead(pin);
  return (int)(sum / samples);
}

static void calibrateCurrentZero() {
  // Motor diam, EN = LOW
  delay(300);
  zeroMv = readMvAvg(PIN_I_SENSE, 128);
  Serial.printf("Offset ACS712 (di pin ADC): %.1f mV (ideal sekitar 1667 mV)\n", zeroMv);
  if (zeroMv < 1400 || zeroMv > 1900) {
    Serial.println("PERINGATAN: offset di luar kewajaran. Periksa pembagi tegangan dan VCC 5V ACS712.");
  }
}

static void updateSensors() {
  float iMv = readMvAvg(PIN_I_SENSE);
  float iA = fabsf((iMv - zeroMv) / 1000.0f * ACS_GAIN_A_PER_V_ADC);
  currentInstA = iA;
  currentA = 0.7f * currentA + 0.3f * iA;

  float vMv = readMvAvg(PIN_V_SENSE);
  float v = vMv / 1000.0f * VBAT_RATIO * VBAT_CAL;
  vbat = (vbat == 0.0f) ? v : (0.9f * vbat + 0.1f * v);
}

// Persen baterai dari tegangan per sel (kurva umum Li-ion 18650 saat istirahat, perkiraan)
static int socFromCellV(float v) {
  static const float tv[] = {3.30f, 3.50f, 3.60f, 3.70f, 3.75f, 3.80f, 3.85f, 3.90f, 4.00f, 4.10f, 4.20f};
  static const int   ts[] = {0,     5,     10,    20,    30,    40,    55,    65,    80,    92,    100};
  const int n = sizeof(tv) / sizeof(tv[0]);
  if (v <= tv[0]) return 0;
  if (v >= tv[n - 1]) return 100;
  for (int i = 1; i < n; i++) {
    if (v <= tv[i]) {
      float f = (v - tv[i - 1]) / (tv[i] - tv[i - 1]);
      return (int)(ts[i - 1] + f * (ts[i] - ts[i - 1]) + 0.5f);
    }
  }
  return 100;
}

// ---------- Aktuator ----------
static void motorStop(bool disableDriver) {
  pwmWriteR(0);
  pwmWriteL(0);
  digitalWrite(PIN_EN, disableDriver ? LOW : HIGH);
}

static void motorDrive(int cmd) {
  uint32_t maxDuty = (1UL << PWM_BITS) - 1;
  uint32_t duty = (uint32_t)abs(cmd) * maxDuty / 1000UL;
  duty = duty * MAX_PWM_PERCENT / 100UL;

  digitalWrite(PIN_EN, HIGH);
  if (cmd > 0) {
    pwmWriteL(0);
    pwmWriteR(duty);
  } else if (cmd < 0) {
    pwmWriteR(0);
    pwmWriteL(duty);
  } else {
    pwmWriteR(0);
    pwmWriteL(0);
  }
}

static void raiseFault(FaultType f) {
  if (fault != FAULT_NONE) return;
  fault = f;
  faultMs = millis();
  cmdCurrent = 0;
  motorStop(true);
  Serial.printf("FAULT: %s (I=%.1f A, V=%.2f V)\n",
                f == FAULT_OVERCURRENT ? "OVERCURRENT" : "LOW BATTERY",
                currentA, vbat);
}

static void checkProtections(uint32_t now, int targetThrottle) {
  static uint32_t ocStart = 0;

  if (currentA > OC_HARD_A) {
    raiseFault(FAULT_OVERCURRENT);
  } else if (currentA > OC_SOFT_A) {
    if (ocStart == 0) ocStart = now;
    else if (now - ocStart > OC_SOFT_TIME_MS) raiseFault(FAULT_OVERCURRENT);
  } else {
    ocStart = 0;
  }

#if ENABLE_BATTERY_PROTECTION
  static uint32_t lowStart = 0;
  if (vbat > 1.0f && vbat < VBAT_CUTOFF_V) {
    if (lowStart == 0) lowStart = now;
    else if (now - lowStart > VBAT_LOW_TIME_MS) raiseFault(FAULT_LOW_BATT);
  } else {
    lowStart = 0;
  }
#endif

  if (fault == FAULT_OVERCURRENT &&
      (now - faultMs) > FAULT_COOLDOWN_MS &&
      abs(targetThrottle) < 50) {
    fault = FAULT_NONE;
    ocStart = 0;
    Serial.println("Fault arus dihapus, sistem siap lagi");
  }
}

// ---------- Pencatat puncak arus per run ----------
static void trackRuns(uint32_t now) {
  if (resetRequested) {
    resetRequested = false;
    startCount = 0;
    startsOk = 0;
    lastPeakA = 0.0f;
    peakA = 0.0f;
  }
  if (cmdCurrent != 0) {
    if (!moving) {
      moving = true;
      moveStartMs = now;
      peakA = 0.0f;
    }
    if (currentInstA > peakA) peakA = currentInstA;
  } else if (moving) {
    moving = false;
    if (now - moveStartMs > 300) {      // abaikan gerakan sangat singkat (jitter joystick)
      lastPeakA = peakA;
      startCount++;
      if (peakA < FUSE_RATING_A) startsOk++;
    }
  }
}

// ---------- Publikasi telemetri ke task web ----------
static void publishTelemetry(uint32_t now, bool linkOk, uint8_t mode) {
  static float socF = -1.0f;

  static uint32_t lastLoadMs = 0;
  if (currentA > SOC_REST_CURRENT_A || cmdCurrent != 0) lastLoadMs = now;
  bool atRest = (now - lastLoadMs) > SOC_REST_SETTLE_MS;

  float vOcv = vbat + currentA * PACK_RESISTANCE_OHM;
  int socNow = (vbat > 1.0f) ? socFromCellV(vOcv / 3.0f) : 0;
  if (socF < 0.0f) socF = (float)socNow;                          // nilai awal saat boot
  else if (atRest) socF = 0.95f * socF + 0.05f * socNow;          // bergerak hanya saat beban ringan
  int soc = (int)(socF + 0.5f);

  uint8_t alert = 0;                              // 0 normal, 1 arus tinggi, 2 overload, 3 baterai rendah
  if (fault == FAULT_OVERCURRENT) alert = 2;
  else if (fault == FAULT_LOW_BATT) alert = 3;
  else if (currentA > OC_WARN_A) alert = 1;
  else if (vbat > 1.0f && soc <= 15) alert = 3;

  Telemetry t;
  t.vbat = vbat;
  t.current = currentA;
  t.power = vbat * currentA;
  t.peakA = moving ? peakA : 0.0f;
  t.lastPeakA = lastPeakA;
  t.soc = soc;
  t.cmd = cmdCurrent;
  t.mode = mode;
  t.link = linkOk ? 1 : 0;
  t.fault = (uint8_t)fault;
  t.alert = alert;
  t.starts = startCount;
  t.startsOk = startsOk;
  t.uptimeS = now / 1000;
  t.rxGood = rxGood;
  t.rxBad = rxBad;

  portENTER_CRITICAL(&telMux);
  tel = t;
  portEXIT_CRITICAL(&telMux);
}

// ---------- Handler web (dijalankan di webTask, bukan di loop kontrol) ----------
static void handleRoot() {
  server.send_P(200, "text/html", INDEX_HTML);
}

static void handleTelemetry() {
  Telemetry t;
  portENTER_CRITICAL(&telMux);
  t = tel;
  portEXIT_CRITICAL(&telMux);

  char buf[360];
  snprintf(buf, sizeof(buf),
           "{\"v\":%.2f,\"i\":%.2f,\"p\":%.1f,\"soc\":%d,\"peak\":%.2f,\"last\":%.2f,"
           "\"starts\":%lu,\"ok\":%lu,\"cmd\":%d,\"mode\":%u,\"link\":%u,\"fault\":%u,"
           "\"alert\":%u,\"up\":%lu,\"rx\":%lu,\"bad\":%lu}",
           t.vbat, t.current, t.power, t.soc, t.peakA, t.lastPeakA,
           (unsigned long)t.starts, (unsigned long)t.startsOk, t.cmd,
           (unsigned)t.mode, (unsigned)t.link, (unsigned)t.fault,
           (unsigned)t.alert, (unsigned long)t.uptimeS,
           (unsigned long)t.rxGood, (unsigned long)t.rxBad);

  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", buf);
}

static void handleReset() {
  resetRequested = true;
  server.send(200, "text/plain", "ok");
}

static void handleNotFound() {
  // Mengarahkan permintaan lain (mis. pengecekan konektivitas ponsel) ke halaman utama
  // Alamat absolut diperlukan agar deteksi captive portal Android/iOS/Windows membuka halaman ini
  server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
  server.send(302, "text/plain", "");
}

static void webTask(void *param) {
  for (;;) {
    dnsServer.processNextRequest();
    server.handleClient();
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}

// ---------- Setup / Loop ----------
void setup() {
  // Pastikan driver nonaktif secepat mungkin
  pinMode(PIN_EN, OUTPUT);
  digitalWrite(PIN_EN, LOW);

  Serial.begin(115200);
  delay(300);
  Serial.println("\n[Drive Pod + Web] boot");

  analogReadResolution(12);
  analogSetPinAttenuation(PIN_I_SENSE, ADC_11db);
  analogSetPinAttenuation(PIN_V_SENSE, ADC_11db);

  pwmBegin();
  pwmWriteR(0);
  pwmWriteL(0);

  calibrateCurrentZero();

  // AP_STA: antarmuka STA dipakai ESP-NOW (RECEIVER_MAC di remote = MAC STA),
  // antarmuka AP dipakai smartphone. Keduanya di channel yang sama.
  WiFi.mode(WIFI_AP_STA);
  bool apOk = WiFi.softAP(AP_SSID, AP_PASS, WIFI_CHANNEL, 0, AP_MAX_CLIENTS);
  Serial.printf("Access point '%s': %s\n", AP_SSID, apOk ? "aktif" : "GAGAL");
  Serial.print("IP smartphone: http://");
  Serial.println(WiFi.softAPIP());

  // Beri tahu klien DHCP agar memakai Drive Pod sebagai server DNS.
  // Tanpa ini ponsel tidak mengirim pengecekan koneksi ke DNS Drive Pod, jadi popup tidak muncul.
  {
    esp_netif_t *apNetif = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
    if (apNetif) {
      esp_netif_dns_info_t dns = {};
      dns.ip.type = ESP_IPADDR_TYPE_V4;
      dns.ip.u_addr.ip4.addr = static_cast<uint32_t>(WiFi.softAPIP());
      esp_netif_dhcps_stop(apNetif);
      esp_netif_set_dns_info(apNetif, ESP_NETIF_DNS_MAIN, &dns);
      uint8_t offerDns = 1;
      esp_netif_dhcps_option(apNetif, ESP_NETIF_OP_SET, ESP_NETIF_DOMAIN_NAME_SERVER, &offerDns, sizeof(offerDns));
      esp_netif_dhcps_start(apNetif);
      Serial.println("DHCP: DNS klien diarahkan ke Drive Pod");
    } else {
      Serial.println("PERINGATAN: netif AP tidak ditemukan, DNS captive portal tidak diatur");
    }
  }

  dnsServer.start(53, "*", WiFi.softAPIP());   // captive portal

  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW gagal init, restart...");
    delay(1000);
    ESP.restart();
  }
  esp_now_register_recv_cb(onDataRecv);

  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/telemetry", HTTP_GET, handleTelemetry);
  server.on("/api/reset", HTTP_GET, handleReset);
  server.onNotFound(handleNotFound);
  server.begin();
  // Web server di core 0 (bersama stack WiFi); loop kontrol motor tetap di core 1
  xTaskCreatePinnedToCore(webTask, "web", 8192, NULL, 1, NULL, 0);

  Serial.print("MAC STA (isi ke RECEIVER_MAC di remote): ");
  Serial.println(WiFi.macAddress());
  Serial.printf("Channel WiFi: %d\n", WIFI_CHANNEL);
  Serial.printf("Batas duty uji: %d%%\n", MAX_PWM_PERCENT);
#if ENABLE_BATTERY_PROTECTION
  Serial.printf("Proteksi baterai: AKTIF (cutoff %.1f V)\n", VBAT_CUTOFF_V);
#else
  Serial.println("PERINGATAN: proteksi baterai NONAKTIF (mode uji meja).");
#endif
  Serial.println("Menunggu paket dari remote...");
}

// ---------- Kirim telemetri balik ke remote (unicast) ----------
static void sendTelemetryToRemote(uint32_t now) {
  static uint32_t lastSend = 0;
  static uint8_t seq = 0;
  static uint8_t peerMac[6] = {0};
  static bool peerAdded = false;
  if (now - lastSend < 200) return;
  lastSend = now;

  uint8_t mac[6];
  bool valid;
  portENTER_CRITICAL(&rxMux);
  memcpy(mac, remoteMac, 6);
  valid = remoteMacValid;
  portEXIT_CRITICAL(&rxMux);
  if (!valid) return;

  if (!peerAdded || memcmp(mac, peerMac, 6) != 0) {
    if (peerAdded) esp_now_del_peer(peerMac);
    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, mac, 6);
    peer.channel = 0;                 // ikut channel saat ini
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;
    esp_err_t e = esp_now_add_peer(&peer);
    if (e != ESP_OK && e != ESP_ERR_ESPNOW_EXIST) return;
    memcpy(peerMac, mac, 6);
    peerAdded = true;
  }

  Telemetry t;
  portENTER_CRITICAL(&telMux);
  t = tel;
  portEXIT_CRITICAL(&telMux);

  TelemetryPacket tp;
  tp.magic = TELEM_MAGIC;
  tp.seq = seq++;
  tp.vbat_cV = (uint16_t)constrain((int)(t.vbat * 100.0f + 0.5f), 0, 65535);
  tp.cur_cA = (uint16_t)constrain((int)(fabsf(t.current) * 100.0f + 0.5f), 0, 65535);
  tp.soc = (uint8_t)constrain(t.soc, 0, 100);
  tp.fault = t.fault;
  tp.alert = t.alert;
  tp.cmd = (int16_t)t.cmd;
  uint8_t x = 0;
  const uint8_t *b = (const uint8_t *)&tp;
  for (size_t i = 0; i < sizeof(tp) - 1; i++) x ^= b[i];
  tp.checksum = x;
  esp_now_send(mac, (const uint8_t *)&tp, sizeof(tp));
}

void loop() {
  static uint32_t lastTick = 0;
  static uint32_t lastPrint = 0;
  static uint32_t lastMacPrint = 0;
  static uint32_t lastTel = 0;

  uint32_t now = millis();
  if (now - lastTick < 10) return;   // siklus kontrol 100 Hz
  lastTick = now;

  // Ambil paket terakhir
  ControlPacket p;
  uint32_t rxAt;
  bool got;
  portENTER_CRITICAL(&rxMux);
  p = rxPkt;
  rxAt = lastRxMs;
  got = everReceived;
  portEXIT_CRITICAL(&rxMux);

  bool linkOk = got && ((now - rxAt) < LINK_TIMEOUT_MS);
  int target = linkOk ? (int)p.throttle : 0;

  updateSensors();
  checkProtections(now, target);

  if (fault != FAULT_NONE || !linkOk) {
    // Failsafe: berhenti tanpa menunggu ramp
    cmdCurrent = 0;
    motorStop(true);
  } else {
    bool decelerating = (target == 0) ||
                        ((target > 0) != (cmdCurrent > 0) && cmdCurrent != 0) ||
                        (abs(target) < abs(cmdCurrent));
    int step = decelerating ? DECEL_PER_TICK : ACCEL_PER_TICK;

    if (cmdCurrent < target)      cmdCurrent = min(cmdCurrent + step, target);
    else if (cmdCurrent > target) cmdCurrent = max(cmdCurrent - step, target);

    motorDrive(cmdCurrent);
  }

  trackRuns(now);

  if (now - lastTel >= 100) {
    lastTel = now;
    publishTelemetry(now, linkOk, p.mode);
  }
  sendTelemetryToRemote(now);

  if (now - lastPrint >= 500) {
    lastPrint = now;
    Serial.printf("link=%s target=%5d cmd=%5d | I=%5.2f A | Vbat=%5.2f V | fault=%d | rx ok=%lu bad=%lu\n",
                  linkOk ? "OK " : "LOST", target, cmdCurrent, currentA, vbat, (int)fault,
                  (unsigned long)rxGood, (unsigned long)rxBad);

    int rawV = readRawAvg(PIN_V_SENSE);
    int rawI = readRawAvg(PIN_I_SENSE);
    float mvV = readMvAvg(PIN_V_SENSE);
    float mvI = readMvAvg(PIN_I_SENSE);
    Serial.printf("RAW GPIO34 (V): %4d = %4.0f mV | GPIO35 (I): %4d = %4.0f mV | zero_I=%.0f mV\n",
                  rawV, mvV, rawI, mvI, zeroMv);
  }

  if (!linkOk && (now - lastMacPrint >= 5000)) {
    lastMacPrint = now;
    Serial.print("MAC STA drive pod (isi ke RECEIVER_MAC di remote): ");
    Serial.println(WiFi.macAddress());
  }
}