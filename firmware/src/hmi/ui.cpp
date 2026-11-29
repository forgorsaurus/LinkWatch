#include "hmi/ui.h"
#include "hmi/screens.h"
#include "app_config.h"

void Ui::begin() {
  tft_.setRotation(1);          // landscape 160 x 128
  tft_.setTextWrap(false);
  tft_.fillScreen(0x0000);
}

void Ui::showBoot(bool w5500Ok, bool linkUp) {
  drawBootup(tft_, w5500Ok, linkUp);
}

static IPAddress fieldToIp(const IpField &f) {
  return IPAddress((uint8_t)f.octets[0], (uint8_t)f.octets[1],
                   (uint8_t)f.octets[2], (uint8_t)f.octets[3]);
}

static IpField ipToField(const IPAddress &ip) {
  return {{(int16_t)ip[0], (int16_t)ip[1], (int16_t)ip[2], (int16_t)ip[3]}};
}

static IpField bytesToField(const uint8_t b[4]) {
  return {{(int16_t)b[0], (int16_t)b[1], (int16_t)b[2], (int16_t)b[3]}};
}

NetConfig Ui::promptIpConfig(RotaryEncoder &rotenc, const NetConfig *initial) {
  IpConfigState st;
  // Secara bawaan sudah terisi IP default (atau konfigurasi aktif terakhir)
  st.fields[0] = (initial && initial->ipSet)      ? ipToField(initial->ip)      : bytesToField(DEFAULT_IP);
  st.fields[1] = (initial && initial->dnsSet)     ? ipToField(initial->dns)     : bytesToField(DEFAULT_DNS);
  st.fields[2] = (initial && initial->gatewaySet) ? ipToField(initial->gateway) : bytesToField(DEFAULT_GATEWAY);
  st.fields[3] = (initial && initial->subnetSet)  ? ipToField(initial->subnet)  : bytesToField(DEFAULT_SUBNET);
  st.selectedItem = 0;
  st.editingOctet = -1;

  drawIpConfigScreen(tft_, st);

  // Sinkronkan posisi awal & bersihkan event klik sisa sebelum mulai interaksi
  int lastPos = rotenc.getPosition();
  (void)rotenc.getButtonState();

  while (true) {
    int pos = rotenc.getPosition();
    int d = (pos - lastPos) * SCROLL_DIR;
    if (d != 0) {
      lastPos = pos;
      if (st.editingOctet < 0) {
        // Mode pilih section (0..4)
        int nextItem = constrain((int)st.selectedItem + d, 0, (int)IP_CFG_ITEM_COUNT - 1);
        if (nextItem != (int)st.selectedItem) {
          uint8_t prevItem = st.selectedItem;
          st.selectedItem = (uint8_t)nextItem;
          drawIpConfigItem(tft_, st, prevItem);
          drawIpConfigItem(tft_, st, st.selectedItem);
        }
      } else {
        // Mode edit oktet (wrap-around 0..255)
        IpField &f = st.fields[st.selectedItem];
        int val = ((int)f.octets[st.editingOctet] + d) % 256;
        if (val < 0) val += 256;
        f.octets[st.editingOctet] = (int16_t)val;
        drawIpConfigOctets(tft_, st, st.selectedItem);
      }
    }

    if (rotenc.getButtonState()) {
      if (st.editingOctet < 0) {
        if (st.selectedItem == IP_CFG_FIELD_COUNT) {
          // Tombol | Confirm | ditekan -> selesai konfigurasi
          break;
        }
        // Masuk mode edit oktet pertama (0)
        st.editingOctet = 0;
        if (st.fields[st.selectedItem].octets[0] < 0) {
          st.fields[st.selectedItem].octets[0] = 0;
        }
        drawIpConfigItem(tft_, st, st.selectedItem);
      } else {
        // Lanjut ke oktet berikutnya, atau kembali ke mode pilih section setelah oktet ke-4
        if (st.editingOctet < 3) {
          st.editingOctet++;
          if (st.fields[st.selectedItem].octets[st.editingOctet] < 0) {
            st.fields[st.selectedItem].octets[st.editingOctet] = 0;
          }
          drawIpConfigOctets(tft_, st, st.selectedItem);
        } else {
          st.editingOctet = -1;
          drawIpConfigItem(tft_, st, st.selectedItem);
        }
      }
    }

    delay(5);
  }

  NetConfig out;
  if (st.fields[0].isComplete()) {
    out.ipSet = true;
    out.ip = fieldToIp(st.fields[0]);
  }
  if (st.fields[1].isComplete()) {
    out.dnsSet = true;
    out.dns = fieldToIp(st.fields[1]);
  }
  if (st.fields[2].isComplete()) {
    out.gatewaySet = true;
    out.gateway = fieldToIp(st.fields[2]);
  }
  if (st.fields[3].isComplete()) {
    out.subnetSet = true;
    out.subnet = fieldToIp(st.fields[3]);
  }
  return out;
}

MainMenuChoice Ui::promptMainMenu(RotaryEncoder &rotenc, MainMenuChoice initial) {
  uint8_t selectedIdx = (uint8_t)initial;
  if (selectedIdx >= MAIN_MENU_ITEM_COUNT) selectedIdx = 0;
  drawMainMenuScreen(tft_, selectedIdx);

  // Sinkronkan posisi awal & bersihkan event klik sisa sebelum mulai interaksi
  int lastPos = rotenc.getPosition();
  (void)rotenc.getButtonState();

  while (true) {
    int pos = rotenc.getPosition();
    int d = (pos - lastPos) * SCROLL_DIR;
    if (d != 0) {
      lastPos = pos;
      int nextIdx = constrain((int)selectedIdx + d, 0, (int)MAIN_MENU_ITEM_COUNT - 1);
      if (nextIdx != (int)selectedIdx) {
        uint8_t prevIdx = selectedIdx;
        selectedIdx = (uint8_t)nextIdx;
        drawMainMenuItem(tft_, prevIdx, selectedIdx);
        drawMainMenuItem(tft_, selectedIdx, selectedIdx);
      }
    }

    if (rotenc.getButtonState()) {
      break;
    }

    delay(5);
  }

  MainMenuChoice choice = (MainMenuChoice)selectedIdx;
  if (choice != MainMenuChoice::IP_CONFIG) {
    probeMode_ = (choice == MainMenuChoice::W5500) ? ProbeMode::W5500 : ProbeMode::DEMO;
    mode_ = Mode::NONE;
    scroll_ = 0;
    lastDone_ = lastSec_ = lastPct_ = -1;
    lastPos_ = rotenc.getPosition();
  }
  return choice;
}

void Ui::update(const PingRunner &r, int pos) {
  Mode want = Mode::IDLE;
  if (r.state() == RunState::RUNNING)   want = Mode::RUNNING;
  else if (r.state() == RunState::DONE) want = Mode::RESULT;

  // ganti layar -> gambar ulang penuh
  if (want != mode_) {
    mode_ = want;
    lastDone_ = lastSec_ = lastPct_ = -1;
    scroll_ = 0;
    lastPos_ = pos;
    switch (mode_) {
      case Mode::IDLE:    drawIdle(tft_, r.targetCount(), probeMode_); break;
      case Mode::RUNNING: drawRunningFrame(tft_, probeMode_); break;
      case Mode::RESULT:
        drawResultFrame(tft_, r.runId());
        drawResultRows(tft_, r.targets(), r.results(), r.targetCount(), scroll_);
        drawResultFooter(tft_, r.targetCount(), scroll_);
        break;
      default: break;
    }
  }

  if (mode_ == Mode::RUNNING) {
    int done = r.attemptsDone();
    int sec  = (int)((r.msToNextAttempt() + 999) / 1000);
    int pct  = r.progressPct();
    if (done != lastDone_ || sec != lastSec_ || pct != lastPct_) {
      drawRunningProgress(tft_, done, PING_ATTEMPTS, sec, pct);
      lastDone_ = done; lastSec_ = sec; lastPct_ = pct;
    }
  } else if (mode_ == Mode::RESULT) {
    int d = (pos - lastPos_) * SCROLL_DIR;
    if (d != 0) {
      lastPos_ = pos;
      int maxScroll = (int)r.targetCount() - ROWS_VISIBLE;
      if (maxScroll < 0) maxScroll = 0;
      int ns = constrain(scroll_ + d, 0, maxScroll);
      if (ns != scroll_) {
        scroll_ = ns;
        drawResultRows(tft_, r.targets(), r.results(), r.targetCount(), scroll_);
        drawResultFooter(tft_, r.targetCount(), scroll_);
      }
    }
  }
}
