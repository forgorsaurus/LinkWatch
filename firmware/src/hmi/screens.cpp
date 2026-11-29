#include "hmi/screens.h"
#include <stdio.h>
#include <string.h>
#include "hmi/colors.h"
#include "app_config.h"

// ---------- helper ----------
static void txt(Adafruit_ST7735 &tft, int x, int y, uint16_t fg, uint16_t bg,
                const char *s, uint8_t size = 1) {
  tft.setTextSize(size);
  tft.setTextColor(fg, bg);
  tft.setCursor(x, y);
  tft.print(s);
}

static void header(Adafruit_ST7735 &tft, const char *right) {
  tft.fillRect(0, 0, SCR_W, 14, Color::PINK);
  txt(tft, 4, 3, Color::WHITE, Color::PINK, "LinkWatch");
  int w = (int)strlen(right) * 6;
  txt(tft, SCR_W - 4 - w, 3, Color::WHITE, Color::PINK, right);
}

// ---------- boot ----------
void drawBootup(Adafruit_ST7735 &tft, bool w5500Ok, bool linkUp) {
  tft.fillScreen(Color::BG);
  txt(tft, 26, 22, Color::PINK, Color::BG, "LinkWatch", 2);
  txt(tft, 8, 48, Color::GRAY, Color::BG, "Network Monitoring Probe");
  txt(tft, 8, 76, Color::WHITE, Color::BG, "W5500 :");
  txt(tft, 64, 76, w5500Ok ? Color::GREEN : Color::RED, Color::BG, w5500Ok ? "OK" : "TIDAK ADA");
  txt(tft, 8, 90, Color::WHITE, Color::BG, "Kabel :");
  txt(tft, 64, 90, linkUp ? Color::GREEN : Color::YELLOW, Color::BG, linkUp ? "TERSAMBUNG" : "BELUM ADA");
}

// ---------- konfigurasi IP ----------
static const char *const IP_CFG_LABELS[IP_CFG_FIELD_COUNT] = {
  "IP",
  "DNS",
  "Default Gateway",
  "Subnet Mask",
};

static int ipFieldBoxY(uint8_t fieldIdx) {
  return 16 + (int)fieldIdx * 23;
}

void drawIpConfigOctets(Adafruit_ST7735 &tft, const IpConfigState &st, uint8_t fieldIdx) {
  if (fieldIdx >= IP_CFG_FIELD_COUNT) return;

  const IpField &f = st.fields[fieldIdx];
  const bool isSel = (st.selectedItem == fieldIdx);
  const bool isEditing = isSel && (st.editingOctet >= 0);

  const int valY = ipFieldBoxY(fieldIdx) + 11;
  const uint16_t boxBg = isEditing ? Color::EDIT_BG : (isSel ? Color::SEL_BG : Color::BG);

  if (isEditing) {
    // Format lebar tetap 3 karakter per oktet (" 10. 10. 10.___") dengan highlight pada oktet aktif
    for (uint8_t o = 0; o < 4; o++) {
      char buf[6];
      if (f.octets[o] < 0) {
        strcpy(buf, "___");
      } else {
        snprintf(buf, sizeof buf, "%3d", (int)f.octets[o]);
      }
      const bool activeOct = (st.editingOctet == (int8_t)o);
      const uint16_t fg = Color::WHITE;
      const uint16_t bg = activeOct ? Color::PINK : boxBg;
      txt(tft, 6 + (int)o * 24, valY, fg, bg, buf);
      if (o < 3) {
        txt(tft, 6 + (int)o * 24 + 18, valY, Color::WHITE, boxBg, ".");
      }
    }
  } else {
    // Format ringkas bila sudah lengkap ("10.10.10.3"), atau "___" untuk oktet yang belum diisi
    char line[20] = "";
    for (uint8_t o = 0; o < 4; o++) {
      char part[6];
      if (f.octets[o] < 0) {
        strcpy(part, "___");
      } else {
        snprintf(part, sizeof part, "%d", (int)f.octets[o]);
      }
      strcat(line, part);
      if (o < 3) strcat(line, ".");
    }
    txt(tft, 6, valY, Color::WHITE, boxBg, line);
  }
}

void drawIpConfigItem(Adafruit_ST7735 &tft, const IpConfigState &st, uint8_t itemIdx) {
  if (itemIdx < IP_CFG_FIELD_COUNT) {
    const bool isSel = (st.selectedItem == itemIdx);
    const bool isEditing = isSel && (st.editingOctet >= 0);
    const uint16_t boxBg = isEditing ? Color::EDIT_BG : (isSel ? Color::SEL_BG : Color::BG);
    const uint16_t lblFg = isEditing ? Color::PINK : (isSel ? Color::YELLOW : Color::GRAY);

    const int boxY = ipFieldBoxY(itemIdx);
    tft.fillRect(2, boxY, SCR_W - 4, 21, boxBg);
    txt(tft, 6, boxY + 2, lblFg, boxBg, IP_CFG_LABELS[itemIdx]);
    drawIpConfigOctets(tft, st, itemIdx);
  } else if (itemIdx == IP_CFG_FIELD_COUNT) {
    // Tombol Confirm dengan style yang sama seperti tombol pada Menu Utama
    const bool isSel = (st.selectedItem == IP_CFG_FIELD_COUNT);
    const uint16_t bg = isSel ? Color::SEL_BG : Color::BG;
    const uint16_t border = isSel ? Color::PINK : Color::GRAY;
    const uint16_t fg = isSel ? Color::YELLOW : Color::WHITE;
    tft.fillRect(4, 109, SCR_W - 8, 16, bg);
    tft.drawRect(4, 109, SCR_W - 8, 16, border);
    const char *label = isSel ? "> Confirm" : "  Confirm";
    int w = (int)strlen(label) * 6;
    txt(tft, (SCR_W - w) / 2, 113, fg, bg, label);
  }
}

void drawIpConfigScreen(Adafruit_ST7735 &tft, const IpConfigState &st) {
  tft.fillScreen(Color::BG);
  tft.fillRect(0, 0, SCR_W, 14, Color::PINK);
  txt(tft, 4, 3, Color::WHITE, Color::PINK, "Konfigurasi IP");

  for (uint8_t i = 0; i < IP_CFG_ITEM_COUNT; i++) {
    drawIpConfigItem(tft, st, i);
  }
}

// ---------- menu utama ----------
static const char *const MAIN_MENU_TITLES[MAIN_MENU_ITEM_COUNT] = {
  "Mode Demo",
  "Probe Sungguhan",
  "Konfigurasi IP",
};

static const char *const MAIN_MENU_DESCS[MAIN_MENU_ITEM_COUNT] = {
  "Simulasi (sim_probe)",
  "Ethernet (W5500)",
  "Atur IP & Jaringan",
};

void drawMainMenuItem(Adafruit_ST7735 &tft, uint8_t itemIdx, uint8_t selectedIdx) {
  if (itemIdx >= MAIN_MENU_ITEM_COUNT) return;

  const bool isSel = (itemIdx == selectedIdx);
  const int boxY = 17 + (int)itemIdx * 31;
  const uint16_t bg = isSel ? Color::SEL_BG : Color::BG;
  const uint16_t border = isSel ? Color::PINK : Color::GRAY;
  const uint16_t titleFg = isSel ? Color::YELLOW : Color::WHITE;
  const uint16_t descFg = isSel ? Color::LIGHT : Color::GRAY;

  tft.fillRect(4, boxY, SCR_W - 8, 28, bg);
  tft.drawRect(4, boxY, SCR_W - 8, 28, border);

  char line[24];
  snprintf(line, sizeof line, "%s %s", isSel ? ">" : " ", MAIN_MENU_TITLES[itemIdx]);
  txt(tft, 10, boxY + 4, titleFg, bg, line);
  txt(tft, 22, boxY + 15, descFg, bg, MAIN_MENU_DESCS[itemIdx]);
}

void drawMainMenuScreen(Adafruit_ST7735 &tft, uint8_t selectedIdx) {
  tft.fillScreen(Color::BG);
  header(tft, "MENU");

  for (uint8_t i = 0; i < MAIN_MENU_ITEM_COUNT; i++) {
    drawMainMenuItem(tft, i, selectedIdx);
  }

  tft.drawFastHLine(0, 113, SCR_W, Color::GRAY);
  txt(tft, 20, 117, Color::GRAY, Color::BG, "Putar:Pilih  Klik:OK");
}

// ---------- idle ----------
void drawIdle(Adafruit_ST7735 &tft, size_t targetCount, ProbeMode probeMode) {
  tft.fillScreen(Color::BG);
  header(tft, probeMode == ProbeMode::W5500 ? "SIAP [ETH]" : "SIAP [SIM]");
  txt(tft, 20, 34, Color::WHITE, Color::BG, "Tekan BOOT", 2);
  txt(tft, 35, 56, Color::GRAY, Color::BG, "untuk Test Ping");
  char b[32];
  snprintf(b, sizeof b, "%u target | %ux | jeda %us",
           (unsigned)targetCount, (unsigned)PING_ATTEMPTS, (unsigned)(PING_INTERVAL_MS / 1000));
  int w = (int)strlen(b) * 6;
  txt(tft, (SCR_W - w) / 2, 84, Color::LIGHT, Color::BG, b);
  tft.drawFastHLine(0, 112, SCR_W, Color::GRAY);
  txt(tft, 20, 116, Color::GRAY, Color::BG, "Klik Enc: Menu Utama");
}

// ---------- running ----------
void drawRunningFrame(Adafruit_ST7735 &tft, ProbeMode probeMode) {
  tft.fillScreen(Color::BG);
  header(tft, probeMode == ProbeMode::W5500 ? "RUN [ETH]" : "RUN [SIM]");
  txt(tft, 26, 24, Color::PINK, Color::BG, "Test Ping", 2);
  txt(tft, 35, 44, Color::GRAY, Color::BG, "sedang berjalan");
  tft.drawRect(10, 92, 140, 10, Color::GRAY);
  txt(tft, 8, 110, Color::GRAY, Color::BG, "SNMP: percobaan terakhir");
}

void drawRunningProgress(Adafruit_ST7735 &tft, uint8_t done, uint8_t total, uint8_t secLeft, uint8_t pct) {
  char b[28];
  snprintf(b, sizeof b, "Selesai    : %u/%u  ", (unsigned)done, (unsigned)total);
  txt(tft, 8, 62, Color::WHITE, Color::BG, b);
  snprintf(b, sizeof b, "Berikutnya : %u dtk ", (unsigned)secLeft);
  txt(tft, 8, 74, Color::WHITE, Color::BG, b);
  tft.fillRect(11, 93, 138, 8, Color::BG);
  tft.fillRect(11, 93, 138 * pct / 100, 8, Color::PINK);
}

// ---------- hasil ----------
void drawResultFrame(Adafruit_ST7735 &tft, uint32_t runId) {
  tft.fillScreen(Color::BG);
  char r[12];
  snprintf(r, sizeof r, "Run #%u", (unsigned)runId);
  header(tft, r);
  txt(tft, 6,   17, Color::GRAY, Color::BG, "NAMA");
  txt(tft, 60,  17, Color::GRAY, Color::BG, "PORT");
  txt(tft, 96,  17, Color::GRAY, Color::BG, "STAT");
  txt(tft, 126, 17, Color::GRAY, Color::BG, "PING");
  tft.drawFastHLine(0, 26, SCR_W, Color::GRAY);
}

void drawResultRows(Adafruit_ST7735 &tft, const HostTarget *targets, const HostResult *res,
                    size_t targetCount, size_t first) {
  for (int line = 0; line < ROWS_VISIBLE; line++) {
    int y = ROW_Y0 + line * ROW_H;
    tft.fillRect(0, y, SCR_W, ROW_H, Color::BG);
    size_t i = first + line;
    if (!targets || !res || i >= targetCount) continue;

    const HostTarget &t = targets[i];
    const HostResult &r = res[i];

    txt(tft, 0,  y + 1, Color::GRAY,  Color::BG, r.simulated ? "*" : " ");
    txt(tft, 6,  y + 1, Color::WHITE, Color::BG, t.name ? t.name : "");
    txt(tft, 60, y + 1, Color::LIGHT, Color::BG, t.port ? t.port : "");

    uint16_t sc = r.portStatus == PortStatus::UP ? Color::GREEN
                : (r.portStatus == PortStatus::DOWN ? Color::RED : Color::GRAY);
    txt(tft, 96, y + 1, sc, Color::BG, portStatusText(r.portStatus));

    char b[8];
    uint16_t pc;
    if (r.received == 0) {
      strcpy(b, "NoRep");
      pc = Color::RED;
    } else {
      unsigned ms = r.rttMs > 999 ? 999 : r.rttMs;
      snprintf(b, sizeof b, "%ums", ms);
      pc = (r.received == r.sent) ? Color::GREEN : Color::YELLOW;   // kuning = kadang tidak membalas
    }
    txt(tft, 126, y + 1, pc, Color::BG, b);
  }
}

void drawResultFooter(Adafruit_ST7735 &tft, size_t targetCount, size_t first) {
  tft.drawFastHLine(0, 113, SCR_W, Color::GRAY);
  tft.fillRect(0, 114, SCR_W, 14, Color::BG);
  txt(tft, 2, 117, Color::GRAY, Color::BG, "BOOT:Tes Enc:Menu");
  size_t shownFirst = targetCount == 0 ? 0 : (first + 1);
  size_t last = first + ROWS_VISIBLE;
  if (last > targetCount) last = targetCount;
  char b[12];
  snprintf(b, sizeof b, "%u-%u/%u", (unsigned)shownFirst, (unsigned)last, (unsigned)targetCount);
  txt(tft, SCR_W - 2 - (int)strlen(b) * 6, 117, Color::WHITE, Color::BG, b);
}
