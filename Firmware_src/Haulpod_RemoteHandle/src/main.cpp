/*
 * Remote Handle - Modular Drive Pod (ESP32 #1)
 * ESP32 DevKit V1 + joystick analog + OLED SSD1306 128x64 (I2C)
 *
 * Wiring:
 *   OLED  SDA -> GPIO21, SCL -> GPIO22, VCC 3.3V, GND
 *   Joystick VRX -> GPIO34 (ADC1), VRY -> GPIO35 (tidak dipakai), SW -> GPIO32 (INPUT_PULLUP), VCC 3.3V
 *
 * Kontrol (joystick diputar 90 derajat di casing, sumbu horizontal VRX = arah utama):
 *   Dorong KIRI  = MAJU
 *   Dorong KANAN = MUNDUR
 *   Jika di perangkat nyata arahnya terbalik, ubah X_LOW_IS_LEFT (true <-> false).
 *
 * Tombol SW:
 *   Klik pendek  : ganti mode SLOW <-> NORMAL (hanya saat joystick netral; juga membangunkan layar)
 *   Tahan 1 dtk  : layar utama <-> telemetri detail
 *
 * Keamanan:
 *   - Interlock netral: perintah baru dikirim setelah joystick di netral >= ARM_NEUTRAL_MS
 *     (saat boot dan setiap kali link pulih)
 *   - Link putus (tidak ada ACK > LINK_TIMEOUT_MS): throttle 0, layar LINK PUTUS, harus netral lagi
 *   - Layar detail kembali ke utama otomatis setelah DETAIL_AUTORETURN_MS
 *   - Layar mati setelah DISPLAY_SLEEP_MS tanpa aktivitas (paket tetap dikirim)
 */
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_idf_version.h>
#include "remote_ui.h"

// ===================== KONFIGURASI =====================
// MAC STA Drive Pod (lihat log boot Drive Pod)
static const uint8_t RECEIVER_MAC[6] = {0x4C, 0xC3, 0x82, 0xEC, 0xDD, 0xC0};

#define ESPNOW_CHANNEL   1

#define PIN_JOY_X        34
#define PIN_JOY_Y        35
#define PIN_JOY_SW       32
#define PIN_OLED_SDA     21
#define PIN_OLED_SCL     22

// true  : nilai ADC RENDAH = joystick di KIRI (=MAJU)
// false : nilai ADC TINGGI = joystick di KIRI (=MAJU)
#define X_LOW_IS_LEFT    true

const int      DEADZONE            = 150;    // satuan ADC (0..4095)
const int      SLOW_LIMIT          = 500;    // mode SLOW: skala 50% (bukan dipotong)
const uint32_t SEND_INTERVAL_MS    = 40;
const uint32_t DRAW_INTERVAL_MS    = 100;
const uint32_t DEBOUNCE_MS         = 30;
const uint32_t LONG_PRESS_MS       = 1000;
const uint32_t LINK_TIMEOUT_MS     = 500;    // tanpa ACK selama ini: throttle dikirim 0 sementara
const uint32_t LINK_DEAD_MS        = 1500;   // tanpa ACK selama ini: link dianggap putus, interlock dilepas
const uint32_t TELEM_TIMEOUT_MS    = 1500;
const uint32_t ARM_NEUTRAL_MS      = 400;
const uint32_t DETAIL_AUTORETURN_MS = 15000;
const uint32_t DISPLAY_SLEEP_MS    = 60000;
const uint32_t TOAST_MS            = 1200;

// ===================== FORMAT PAKET =====================
#define PACKET_MAGIC 0xA5
typedef struct __attribute__((packed)) {
  uint8_t magic;
  uint8_t seq;
  int16_t throttle;
  int16_t steer;
  uint8_t mode;       // 0 = SLOW, 1 = NORMAL
  uint8_t checksum;
} ControlPacket;

#define TELEM_MAGIC 0x5A
typedef struct __attribute__((packed)) {
  uint8_t  magic;
  uint8_t  seq;
  uint16_t vbat_cV;
  uint16_t cur_cA;
  uint8_t  soc;
  uint8_t  fault;
  uint8_t  alert;
  int16_t  cmd;
  uint8_t  checksum;
} TelemetryPacket;

// ===================== STATE =====================
static RemoteUi ui;

static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static volatile uint32_t lastAckMs = 0;       // terakhir kirim sukses (ACK)
static volatile bool     everAcked = false;
static TelemetryPacket   telem;
static volatile uint32_t lastTelemMs = 0;
static volatile bool     telemEver = false;

static int      joyCenter = 2048;
static int      rawMinSide = 2048;   // jarak maksimum efektif ke sisi rendah
static int      rawMaxSide = 2047;   // jarak maksimum efektif ke sisi tinggi

static bool     slowMode = true;     // default aman
static bool     armed = false;
static uint32_t neutralSince = 0;

static UiScreen screen = SCR_MAIN;
static uint32_t detailSince = 0;
static uint32_t lastActivityMs = 0;
static bool     displayOn = true;

static const char *toastText = nullptr;
static uint32_t    toastUntil = 0;

// ===================== UTIL =====================
static uint8_t xorSum(const uint8_t *b, size_t n) {
  uint8_t x = 0;
  for (size_t i = 0; i < n; i++) x ^= b[i];
  return x;
}

// Umur sebuah timestamp. Callback ESP-NOW berjalan di task lain dan bisa menulis timestamp
// SESUDAH 'now' diambil di awal loop; selisih unsigned biasa akan underflow (~4294967295).
static uint32_t ageSince(uint32_t now, uint32_t t) {
  int32_t d = (int32_t)(now - t);
  return d < 0 ? 0 : (uint32_t)d;
}

static int readAdcAvg(uint8_t pin, int n = 8) {
  uint32_t s = 0;
  for (int i = 0; i < n; i++) s += analogRead(pin);
  return (int)(s / n);
}

// Hasil: -1000..1000, POSITIF = MAJU (joystick ke kiri)
static int axisToThrottle(int raw) {
  int d = raw - joyCenter;                      // + = nilai ADC lebih tinggi dari tengah
  int mag = abs(d);
  if (mag <= DEADZONE) return 0;
  int span = (d > 0 ? rawMaxSide : rawMinSide) - DEADZONE;
  if (span < 100) span = 100;
  int v = (int)(((long)(mag - DEADZONE) * 1000L) / span);
  v = constrain(v, 0, 1000);
  if (d < 0) v = -v;                            // v < 0 : sisi ADC rendah
#if X_LOW_IS_LEFT
  return -v;                                    // ADC rendah = kiri = maju (positif)
#else
  return v;
#endif
}

static void showToast(const char *t) {
  toastText = t;
  toastUntil = millis() + TOAST_MS;
}

// ===================== ESP-NOW CALLBACK =====================
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 5, 0)
static void onSent(const wifi_tx_info_t *info, esp_now_send_status_t status) {
#else
static void onSent(const uint8_t *mac, esp_now_send_status_t status) {
#endif
  if (status == ESP_NOW_SEND_SUCCESS) {
    portENTER_CRITICAL(&mux);
    lastAckMs = millis();
    everAcked = true;
    portEXIT_CRITICAL(&mux);
  }
}

static void handleTelem(const uint8_t *data, int len) {
  if (len != (int)sizeof(TelemetryPacket)) return;
  TelemetryPacket t;
  memcpy(&t, data, sizeof(t));
  if (t.magic != TELEM_MAGIC) return;
  if (t.checksum != xorSum((const uint8_t *)&t, sizeof(t) - 1)) return;
  portENTER_CRITICAL(&mux);
  telem = t;
  lastTelemMs = millis();
  telemEver = true;
  portEXIT_CRITICAL(&mux);
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
static void onRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  handleTelem(data, len);
}
#else
static void onRecv(const uint8_t *mac, const uint8_t *data, int len) {
  handleTelem(data, len);
}
#endif

static bool initEspNow() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);

  if (esp_now_init() != ESP_OK) return false;
  esp_now_register_send_cb(onSent);
  esp_now_register_recv_cb(onRecv);

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, RECEIVER_MAC, 6);
  peer.channel = ESPNOW_CHANNEL;
  peer.ifidx = WIFI_IF_STA;
  peer.encrypt = false;
  esp_err_t e = esp_now_add_peer(&peer);
  return (e == ESP_OK || e == ESP_ERR_ESPNOW_EXIST);
}

// ===================== TOMBOL SW =====================
enum BtnEvent { BTN_NONE, BTN_SHORT, BTN_LONG };

static BtnEvent pollButton(uint32_t now) {
  static bool stable = false;          // true = ditekan
  static bool lastRead = false;
  static uint32_t changedAt = 0;
  static uint32_t pressedAt = 0;
  static bool longFired = false;

  bool r = (digitalRead(PIN_JOY_SW) == LOW);
  if (r != lastRead) { lastRead = r; changedAt = now; }
  if ((now - changedAt) >= DEBOUNCE_MS && r != stable) {
    stable = r;
    if (stable) {
      pressedAt = now;
      longFired = false;
    } else if (!longFired) {
      return BTN_SHORT;                // dilepas sebelum batas tahan
    }
  }
  if (stable && !longFired && (now - pressedAt) >= LONG_PRESS_MS) {
    longFired = true;
    return BTN_LONG;
  }
  return BTN_NONE;
}

// ===================== SETUP =====================
void setup() {
  Serial.begin(115200);
  delay(100);

  pinMode(PIN_JOY_SW, INPUT_PULLUP);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_JOY_X, ADC_11db);
  analogSetPinAttenuation(PIN_JOY_Y, ADC_11db);

  ui.begin(PIN_OLED_SDA, PIN_OLED_SCL);
  ui.splash();
  ui.splashProgress(20);

  // Kalibrasi titik tengah: JANGAN sentuh joystick saat boot
  delay(300);
  long s = 0;
  for (int i = 0; i < 32; i++) { s += readAdcAvg(PIN_JOY_X, 4); delay(5); }
  joyCenter = (int)(s / 32);
  rawMinSide = max(joyCenter - 80, 600);           // jarak efektif ke ujung rendah (sisakan margin)
  rawMaxSide = max(4095 - joyCenter - 80, 600);    // jarak efektif ke ujung tinggi
  ui.splashProgress(60);

  bool ok = initEspNow();
  Serial.printf("ESP-NOW %s | center=%d minSide=%d maxSide=%d | MAC remote: %s\n",
                ok ? "OK" : "GAGAL", joyCenter, rawMinSide, rawMaxSide,
                WiFi.macAddress().c_str());
  ui.splashProgress(100);
  delay(400);

  lastActivityMs = millis();
  neutralSince = millis();
}

// ===================== LOOP =====================
void loop() {
  static uint32_t lastSend = 0, lastDraw = 0, lastLog = 0;
  static uint8_t seq = 0;
  uint32_t now = millis();

  // ---- Baca joystick ----
  int raw = readAdcAvg(PIN_JOY_X, 4);
  int axis = axisToThrottle(raw);               // + = maju (kiri)
  bool neutral = (axis == 0);

  // ---- Status link ----
  uint32_t ackAt, telAt;
  bool acked, telEver;
  TelemetryPacket t;
  portENTER_CRITICAL(&mux);
  ackAt = lastAckMs; acked = everAcked;
  telAt = lastTelemMs; telEver = telemEver;
  t = telem;
  portEXIT_CRITICAL(&mux);
  uint32_t ackGap = acked ? ageSince(now, ackAt) : 0;
  static uint32_t maxGap = 0;
  if (ackGap > maxGap) maxGap = ackGap;
  bool linkOk = acked && (ackGap < LINK_TIMEOUT_MS);
  bool linkDead = !acked || (ackGap >= LINK_DEAD_MS);
  bool telemValid = telEver && (ageSince(now, telAt) < TELEM_TIMEOUT_MS);

  // ---- Interlock netral ----
  if (linkDead) { armed = false; neutralSince = now; }
  else if (!linkOk) { /* gangguan singkat: pertahankan status arm */ }
  else if (!neutral) { if (!armed) neutralSince = now; }
  else if (!armed && (now - neutralSince) >= ARM_NEUTRAL_MS) armed = true;

  // ---- Tombol ----
  bool activity = !neutral;
  BtnEvent ev = pollButton(now);
  if (ev != BTN_NONE) {
    activity = true;
    if (!displayOn) {
      displayOn = true;
      ui.setPower(true);                       // klik pertama hanya membangunkan layar
    } else if (ev == BTN_SHORT) {
      // Klik pendek: ganti SLOW <-> NORMAL. Hanya saat joystick netral supaya
      // kecepatan tidak melonjak ketika stick sedang didorong.
      if (neutral) {
        slowMode = !slowMode;
        showToast(slowMode ? "Mode SLOW" : "Mode NORMAL");
      } else {
        showToast("Lepas stick dulu");
      }
    } else if (ev == BTN_LONG) {
      // Tahan 1 detik: layar utama <-> telemetri detail
      if (screen == SCR_DETAIL) screen = SCR_MAIN;
      else { screen = SCR_DETAIL; detailSince = now; }
    }
  }
  if (activity) {
    lastActivityMs = now;
    if (!displayOn) { displayOn = true; ui.setPower(true); }
  }

  // ---- Auto-return & sleep ----
  if (screen == SCR_DETAIL && (now - detailSince) >= DETAIL_AUTORETURN_MS) screen = SCR_MAIN;
  if (activity && screen == SCR_DETAIL) detailSince = now;
  if (displayOn && (now - lastActivityMs) >= DISPLAY_SLEEP_MS && linkOk) {
    displayOn = false;
    ui.setPower(false);
  }
  // Link putus selalu membangunkan layar
  if (linkDead && acked && !displayOn) { displayOn = true; ui.setPower(true); lastActivityMs = now; }

  // ---- Kirim perintah ----
  int throttle = 0;
  if (armed && linkOk) {
    throttle = axis;
    if (slowMode) throttle = (throttle * SLOW_LIMIT) / 1000;
  }
  if (now - lastSend >= SEND_INTERVAL_MS) {
    lastSend = now;
    ControlPacket p;
    p.magic = PACKET_MAGIC;
    p.seq = seq++;
    p.throttle = (int16_t)throttle;
    p.steer = 0;
    p.mode = slowMode ? 0 : 1;
    p.checksum = xorSum((const uint8_t *)&p, sizeof(p) - 1);
    esp_err_t e = esp_now_send(RECEIVER_MAC, (const uint8_t *)&p, sizeof(p));
    (void)e;
  }

  // ---- Gambar ----
  if (displayOn && (now - lastDraw) >= DRAW_INTERVAL_MS) {
    lastDraw = now;
    UiScreen s = screen;
    if (linkDead && acked) s = SCR_LINK;
    UiData d;
    d.linkOk = linkOk;
    d.telemValid = telemValid;
    d.armed = armed;
    d.slowMode = slowMode;
    d.throttle = throttle;
    d.vbat = t.vbat_cV / 100.0f;
    d.current = t.cur_cA / 100.0f;
    d.soc = t.soc;
    d.fault = t.fault;
    d.alert = t.alert;
    d.stickPct = axis / 10;
    d.rawX = raw;
    d.telemAgeMs = telEver ? ageSince(now, telAt) : 0;
    d.uptimeS = now / 1000;
    d.toast = toastText;
    d.toastUntilMs = toastUntil;
    ui.draw(s, d, now);
  }

  if (now - lastLog >= 1000) {
    lastLog = now;
    Serial.printf("maxAckGap=%lums | ", (unsigned long)maxGap);
    maxGap = 0;
    Serial.printf("rawX=%4d axis=%5d thr=%5d armed=%d link=%d telem=%d mode=%s V=%.2f I=%.2f soc=%d\n",
                  raw, axis, throttle, armed, linkOk, telemValid,
                  slowMode ? "SLOW" : "NORMAL", t.vbat_cV / 100.0f, t.cur_cA / 100.0f, t.soc);
  }

  delay(2);
}