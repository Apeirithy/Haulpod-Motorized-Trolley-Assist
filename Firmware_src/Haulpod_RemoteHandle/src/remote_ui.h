/*
 * remote_ui.h - Tampilan OLED SSD1306 128x64 untuk Remote Handle
 * Simpan di src/remote_ui.h (satu folder dengan main.cpp)
 *
 * Layar:
 *   MAIN    : persen baterai besar + arah (MAJU/MUNDUR/IDLE) + bar throttle
 *   DETAIL  : telemetri lengkap (V, A, W, persen, link, mode, fault)
 *   LINK    : peringatan layar penuh saat koneksi ke Drive Pod hilang
 *   SLEEP   : layar mati (hemat baterai remote)
 *
 * Semua teks yang lebarnya bergantung font diukur dengan getStrWidth(), jadi tidak
 * ada posisi yang ditebak dan tidak ada teks yang keluar layar.
 */
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>

enum UiScreen : uint8_t { SCR_MAIN = 0, SCR_DETAIL, SCR_LINK, SCR_SLEEP };

struct UiData {
  bool     linkOk;        // paket kita sampai ke Drive Pod (ACK)
  bool     telemValid;    // telemetri dari Drive Pod masih segar
  bool     armed;         // joystick sudah di netral, perintah dikirim
  bool     slowMode;
  int      throttle;      // -1000..1000, positif = MAJU
  float    vbat, current;
  int      soc;
  uint8_t  fault, alert;
  int      stickPct;      // posisi stick X -100..100 (positif = kiri/maju)
  int      rawX;
  uint32_t telemAgeMs;
  uint32_t uptimeS;
  uint32_t toastUntilMs;  // pesan singkat (mis. ganti mode)
  const char *toast;
};

class RemoteUi {
public:
  RemoteUi() : u8g2(U8G2_R0, U8X8_PIN_NONE) {}

  bool begin(int sda, int scl) {
    Wire.begin(sda, scl);
    Wire.setClock(400000);
    bool ok = u8g2.begin();
    u8g2.setContrast(180);
    u8g2.setFontMode(1);
    u8g2.setBitmapMode(1);
    return ok;
  }

  void setPower(bool on) { u8g2.setPowerSave(on ? 0 : 1); }

  void splash() {
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_helvB10_tr);
    centerText("DRIVE POD", 28);
    u8g2.setFont(u8g2_font_5x7_tr);
    centerText("Remote Handle", 42);
    u8g2.drawFrame(14, 50, 100, 7);
    u8g2.sendBuffer();
  }

  void splashProgress(int pct) {
    pct = constrain(pct, 0, 100);
    u8g2.drawBox(16, 52, (96 * pct) / 100, 3);
    u8g2.sendBuffer();
  }

  void draw(UiScreen s, const UiData &d, uint32_t now) {
    u8g2.clearBuffer();
    switch (s) {
      case SCR_MAIN:   drawMain(d, now);   break;
      case SCR_DETAIL: drawDetail(d, now); break;
      case SCR_LINK:   drawLink(d, now);   break;
      default: break;
    }
    if (d.toast && now < d.toastUntilMs && s != SCR_LINK) drawToast(d.toast);
    u8g2.sendBuffer();
  }

private:
  U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2;

  void centerText(const char *t, int baseline) {
    int w = u8g2.getStrWidth(t);
    u8g2.drawStr((128 - w) / 2, baseline, t);
  }

  // Ikon antena 3 batang; batang terisi sesuai kualitas, silang jika putus
  void drawLinkIcon(int x, int y, bool ok) {
    if (ok) {
      u8g2.drawBox(x,     y + 6, 2, 2);
      u8g2.drawBox(x + 3, y + 4, 2, 4);
      u8g2.drawBox(x + 6, y + 2, 2, 6);
      u8g2.drawBox(x + 9, y,     2, 8);
    } else {
      u8g2.drawFrame(x,     y + 6, 2, 2);
      u8g2.drawFrame(x + 3, y + 4, 2, 4);
      u8g2.drawFrame(x + 6, y + 2, 2, 6);
      u8g2.drawLine(x, y, x + 10, y + 8);
      u8g2.drawLine(x, y + 8, x + 10, y);
    }
  }

  // Ikon baterai 20x9 di (x,y)
  void drawBatteryIcon(int x, int y, int soc, bool valid, bool blink) {
    u8g2.drawFrame(x, y, 18, 9);
    u8g2.drawBox(x + 18, y + 2, 2, 5);
    if (!valid) {
      u8g2.drawStr(x + 6, y + 8, "?");
      return;
    }
    int w = (14 * constrain(soc, 0, 100)) / 100;
    if (soc <= 15 && blink) return;      // berkedip saat hampir habis
    if (w > 0) u8g2.drawBox(x + 2, y + 2, w, 5);
  }

  // Panah besar: dir = +1 menunjuk KIRI (maju), -1 menunjuk KANAN (mundur)
  // Arah panah mengikuti arah dorong joystick, sehingga operator langsung paham.
  void drawArrow(int cx, int cy, int dir) {
    int tipX  = cx + (dir > 0 ? -12 : 12);
    int baseX = cx + (dir > 0 ?  2 : -2);
    u8g2.drawTriangle(tipX, cy, baseX, cy - 9, baseX, cy + 9);
    u8g2.drawBox(dir > 0 ? baseX : baseX - 8, cy - 3, 8, 7);   // batang panah
  }

  void drawMain(const UiData &d, uint32_t now) {
    bool blink = (now / 400) & 1;

    // ---- Bar atas (y 0..9) ----
    drawLinkIcon(0, 0, d.linkOk);
    u8g2.setFont(u8g2_font_5x7_tr);
    u8g2.drawStr(15, 7, d.linkOk ? (d.slowMode ? "SLOW" : "NORMAL") : "NO LINK");
    drawBatteryIcon(106, 0, d.soc, d.telemValid, blink);
    u8g2.drawHLine(0, 11, 128);

    // ---- Persen baterai besar (kiri) ----
    char buf[8];
    u8g2.setFont(u8g2_font_logisoso32_tn);
    if (d.telemValid) snprintf(buf, sizeof(buf), "%d", constrain(d.soc, 0, 100));
    else              snprintf(buf, sizeof(buf), "--");
    int wNum = u8g2.getStrWidth(buf);
    bool lowBlink = d.telemValid && d.soc <= 15 && blink;
    if (!lowBlink) u8g2.drawStr(2, 50, buf);
    u8g2.setFont(u8g2_font_helvB10_tr);
    u8g2.drawStr(2 + wNum + 2, 50, "%");

    // ---- Panel status (kanan) ----
    const int px = 80;                       // batas kiri panel
    u8g2.drawVLine(px - 4, 14, 38);
    int cx = px + (128 - px) / 2;            // pusat panel
    int pct = abs(d.throttle) / 10;

    const char *label;
    if (!d.armed)            label = "NETRAL";
    else if (d.throttle > 0) label = "MAJU";
    else if (d.throttle < 0) label = "MUNDUR";
    else                     label = "IDLE";

    if (d.armed && d.throttle != 0) {
      drawArrow(cx, 27, d.throttle > 0 ? +1 : -1);
    } else {
      // Idle: lingkaran kecil
      u8g2.drawCircle(cx, 27, 6);
    }
    u8g2.setFont(u8g2_font_helvB08_tr);
    int w = u8g2.getStrWidth(label);
    u8g2.drawStr(cx - w / 2, 48, label);

    // ---- Bar throttle (y 54..63), nol di tengah, KIRI = maju, KANAN = mundur ----
    u8g2.drawFrame(0, 54, 128, 10);
    u8g2.drawVLine(64, 52, 14);
    int len = (62 * pct) / 100;
    if (d.armed && len > 0) {
      if (d.throttle > 0) u8g2.drawBox(64 - len, 56, len, 6);   // ke kiri = maju
      else                u8g2.drawBox(65,       56, len, 6);   // ke kanan = mundur
    }
  }

  void drawDetail(const UiData &d, uint32_t now) {
    u8g2.setFont(u8g2_font_6x10_tr);
    u8g2.drawStr(0, 8, "TELEMETRI");
    drawLinkIcon(117, 0, d.linkOk);
    u8g2.drawHLine(0, 10, 128);

    char l[24];
    int y = 21;
    const int step = 10;

    if (d.telemValid) {
      float p = d.vbat * d.current;
      snprintf(l, sizeof(l), "Batt %5.2f V  %3d%%", d.vbat, constrain(d.soc, 0, 100));
      u8g2.drawStr(0, y, l); y += step;
      snprintf(l, sizeof(l), "Arus %5.2f A  %3.0f W", d.current, p);
      u8g2.drawStr(0, y, l); y += step;
    } else {
      u8g2.drawStr(0, y, "Batt  --.-- V   --%"); y += step;
      u8g2.drawStr(0, y, "Arus  --.-- A   -- W"); y += step;
    }

    const char *st = !d.linkOk ? "PUTUS" : (d.telemValid ? "TERHUBUNG" : "TANPA DATA");
    snprintf(l, sizeof(l), "Pod  %s", st);
    u8g2.drawStr(0, y, l); y += step;

    const char *flt = "Normal";
    if (d.fault == 1 || d.alert == 2) flt = "OVERLOAD";
    else if (d.fault == 2 || d.alert == 3) flt = "BATT RENDAH";
    else if (d.alert == 1) flt = "ARUS TINGGI";
    snprintf(l, sizeof(l), "Stat %s", d.telemValid ? flt : "-");
    u8g2.drawStr(0, y, l); y += step;

    snprintf(l, sizeof(l), "X%+4d%% %s", d.stickPct, d.slowMode ? "SLOW" : "NORMAL");
    u8g2.drawStr(0, y, l);
    snprintf(l, sizeof(l), "%lus", (unsigned long)d.uptimeS);
    int w = u8g2.getStrWidth(l);
    u8g2.drawStr(128 - w, y, l);
  }

  void drawLink(const UiData &d, uint32_t now) {
    bool blink = (now / 500) & 1;
    if (blink) u8g2.drawFrame(0, 0, 128, 64);
    drawLinkIcon(59, 6, false);
    u8g2.setFont(u8g2_font_helvB10_tr);
    centerText("LINK PUTUS", 36);
    u8g2.setFont(u8g2_font_5x7_tr);
    centerText("Motor berhenti otomatis", 48);
    centerText("Dekatkan remote ke Pod", 58);
  }

  void drawToast(const char *t) {
    u8g2.setFont(u8g2_font_6x10_tr);
    int w = u8g2.getStrWidth(t) + 10;
    int x = (128 - w) / 2;
    u8g2.setDrawColor(0);
    u8g2.drawBox(x - 1, 22, w + 2, 18);
    u8g2.setDrawColor(1);
    u8g2.drawFrame(x, 23, w, 16);
    u8g2.drawStr(x + 5, 35, t);
  }
};