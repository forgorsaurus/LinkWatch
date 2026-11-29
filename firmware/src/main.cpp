#include <Arduino.h>
#include "hw_config.h"
#include "app_config.h"
#include "hal/onboard_led.h"
#include "hal/st7735.h"
#include "hal/spi_bus.h"
#include "hal/rot_enc.h"
#include "hal/w5500.h"
#include "hal/boot_button.h"
#include "core/sim_probe.h"
#include "core/w5500_probe.h"
#include "core/ping_runner.h"
#include "core/result_json.h"
#include "hmi/ui.h"

#include <WiFi.h>
#include <PubSubClient.h>

WiFiClient espClient;
PubSubClient client(espClient);
long lastMsg = 0;
char msg[50];
int value = 0;

RotaryEncoder rotenc = RotaryEncoder(ENCODER_A_PIN, ENCODER_B_PIN, ENCODER_SW_PIN, 50);
SPIClass hspi(HSPI);
SPIBus spiTFT(hspi, TFT_SCLK, -1, TFT_MOSI, TFT_CS);
SPIBus spiEth(SPI, W5500_SCLK, W5500_MISO, W5500_MOSI, W5500_CS);
TFTLCD tft(spiTFT.getBus(), TFT_CS, TFT_A0, TFT_RST);
EthModule eth(W5500_CS, W5500_RST);
OnboardLED led;
BootButton bootBtn(BOOT_BTN_PIN);

SimProbe simProbe;
W5500Probe w5500Probe(REALTARGETS, REAL_TARGET_COUNT);
PingRunner runner(simProbe, TARGETS, TARGET_COUNT);
ProbeMode activeMode = ProbeMode::DEMO;
NetConfig netCfg;
Ui ui(tft.gfx());

static void initDefaultNetConfig() {
  netCfg.ipSet      = true;
  netCfg.ip         = IPAddress(DEFAULT_IP[0], DEFAULT_IP[1], DEFAULT_IP[2], DEFAULT_IP[3]);
  netCfg.dnsSet     = true;
  netCfg.dns        = IPAddress(DEFAULT_DNS[0], DEFAULT_DNS[1], DEFAULT_DNS[2], DEFAULT_DNS[3]);
  netCfg.gatewaySet = true;
  netCfg.gateway    = IPAddress(DEFAULT_GATEWAY[0], DEFAULT_GATEWAY[1], DEFAULT_GATEWAY[2], DEFAULT_GATEWAY[3]);
  netCfg.subnetSet  = true;
  netCfg.subnet     = IPAddress(DEFAULT_SUBNET[0], DEFAULT_SUBNET[1], DEFAULT_SUBNET[2], DEFAULT_SUBNET[3]);
}

static void applyNetConfig(const NetConfig &cfg) {
  const IPAddress defaultIp(DEFAULT_IP[0], DEFAULT_IP[1], DEFAULT_IP[2], DEFAULT_IP[3]);
  const IPAddress defaultDns(DEFAULT_DNS[0], DEFAULT_DNS[1], DEFAULT_DNS[2], DEFAULT_DNS[3]);
  const IPAddress defaultGateway(DEFAULT_GATEWAY[0], DEFAULT_GATEWAY[1], DEFAULT_GATEWAY[2], DEFAULT_GATEWAY[3]);
  const IPAddress defaultSubnet(DEFAULT_SUBNET[0], DEFAULT_SUBNET[1], DEFAULT_SUBNET[2], DEFAULT_SUBNET[3]);

  IPAddress ip     = cfg.ipSet      ? cfg.ip      : defaultIp;
  IPAddress dns    = cfg.dnsSet     ? cfg.dns     : defaultDns;
  IPAddress gw     = cfg.gatewaySet ? cfg.gateway : defaultGateway;
  IPAddress subnet = cfg.subnetSet  ? cfg.subnet  : defaultSubnet;

  eth.init(ip, dns, gw, subnet);
  Serial.printf("Net Konfig -> IP: %s | DNS: %s | GW: %s | Mask: %s\n",
                ip.toString().c_str(), dns.toString().c_str(),
                gw.toString().c_str(), subnet.toString().c_str());
}

static void applyProbeMode(ProbeMode mode) {
  activeMode = mode;
  if (mode == ProbeMode::W5500) {
    w5500Probe.setTargets(REALTARGETS, REAL_TARGET_COUNT);
    runner.configure(w5500Probe, REALTARGETS, REAL_TARGET_COUNT);
  } else {
    runner.configure(simProbe, TARGETS, TARGET_COUNT);
  }
}

static void runMainMenuFlow() {
  MainMenuChoice cursor = (activeMode == ProbeMode::W5500)
                              ? MainMenuChoice::W5500
                              : MainMenuChoice::DEMO;
  while (true) {
    MainMenuChoice choice = ui.promptMainMenu(rotenc, cursor);
    if (choice == MainMenuChoice::IP_CONFIG) {
      cursor = MainMenuChoice::IP_CONFIG;
      netCfg = ui.promptIpConfig(rotenc, &netCfg);
      applyNetConfig(netCfg);
      continue;
    }

    ProbeMode chosen = (choice == MainMenuChoice::W5500) ? ProbeMode::W5500 : ProbeMode::DEMO;
    applyProbeMode(chosen);
    (void)bootBtn.wasPressed();
    Serial.printf("Mode dipilih: %s (%u target)\n",
                  chosen == ProbeMode::W5500 ? "Probe Sungguhan (W5500)" : "Mode Demo (sim_probe)",
                  (unsigned)runner.targetCount());
    break;
  }
}

void setup_wifi() {
  delay(10);
  // We start by connecting to a WiFi network
  Serial.println();
  Serial.print("Connecting to ");
  Serial.println(ssid);

  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("");
  Serial.println("WiFi connected");
  Serial.println("IP address: ");
  Serial.println(WiFi.localIP());
}

void callback(char* topic, byte* message, unsigned int length) {
  Serial.print("Message arrived on topic: ");
  Serial.print(topic);
  Serial.print(". Message: ");
  String messageTemp;
  
  for (int i = 0; i < length; i++) {
    Serial.print((char)message[i]);
    messageTemp += (char)message[i];
  }
  Serial.println();

  // Feel free to add more if statements to control more GPIOs with MQTT

  // If a message is received on the topic esp32/output, you check if the message is either "on" or "off". 
  // Changes the output state according to the message
  if (String(topic) == "esp32/output") {
    Serial.print("Changing output to ");
    if(messageTemp == "on"){
      Serial.println("on");
    }
    else if(messageTemp == "off"){
      Serial.println("off");
    }
  }
}

void reconnect() {
  // Loop until we're reconnected
  while (!client.connected()) {
    Serial.print("Attempting MQTT connection...");
    // Attempt to connect
    if (client.connect("ESP8266Client")) {
      Serial.println("connected");
      // Subscribe
      client.subscribe("esp32/output");
    } else {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" try again in 5 seconds");
      // Wait 5 seconds before retrying
      delay(5000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println("LinkWatch Network Monitoring Probe");

  led.init();
  rotenc.init();
  bootBtn.init();

  spiTFT.init();
  tft.init();
  ui.begin();

  setup_wifi();
  client.setServer(mqtt_server, 1883);
  client.setCallback(callback);

  // Deteksi hardware & link W5500 untuk layar bootup
  spiEth.init();
  eth.probe();
  delay(1500);   // beri waktu PHY auto-negotiation sebelum cek link
  bool w5500Ok = eth.isHardwareConnected();
  bool linkUp  = eth.isLinkUp();
  Serial.printf("W5500: %s | Kabel: %s\n", w5500Ok ? "OK" : "TIDAK ADA", linkUp ? "TERSAMBUNG" : "BELUM ADA");

  ui.showBoot(w5500Ok, linkUp);
  delay(2000);

  // Layar Konfigurasi IP (setelah bootup, sudah terisi nilai default)
  initDefaultNetConfig();
  netCfg = ui.promptIpConfig(rotenc, &netCfg);
  applyNetConfig(netCfg);

  // Layar Menu Utama (setelah Konfigurasi IP)
  runMainMenuFlow();
}

void loop() {
  if (!client.connected()) {
    reconnect();
  }
  client.loop();

  static uint8_t lastAttempt = 0;

  // 0) Klik rotary encoder saat tidak sedang RUNNING -> kembali ke Menu Utama
  if (runner.state() != RunState::RUNNING && rotenc.getButtonState()) {
    runMainMenuFlow();
    lastAttempt = 0;
    ui.update(runner, rotenc.getPosition());
    return;
  }

  // 1) Tombol BOOT = pengganti tombol "Test Ping" di aplikasi
  if (bootBtn.wasPressed() && runner.start()) {
    led.on();
    lastAttempt = 0;
    Serial.printf("[run %u] mulai (%s): %u target, %ux percobaan, jeda %u ms\n",
                  (unsigned)runner.runId(),
                  activeMode == ProbeMode::W5500 ? "W5500" : "DEMO",
                  (unsigned)runner.targetCount(),
                  (unsigned)PING_ATTEMPTS, (unsigned)PING_INTERVAL_MS);
    // Gambar layar RUNNING terlebih dahulu sebelum percobaan pertama berjalan
    ui.update(runner, rotenc.getPosition());
  }

  // 2) Jalankan scheduler percobaan
  runner.update();
  if (runner.state() != RunState::IDLE && runner.attemptsDone() != lastAttempt) {
    lastAttempt = runner.attemptsDone();
    Serial.printf("[run %u] percobaan %u/%u selesai\n",
                  (unsigned)runner.runId(), (unsigned)lastAttempt, (unsigned)PING_ATTEMPTS);
  }

  // 3) Hasil akhir: tampil di TFT (lewat ui.update) + cetak JSON (nanti jadi payload MQTT)
  if (runner.consumeDone()) {
    led.off();
    Serial.println(resultsToJson(runner, millis() / 1000));
  }

  // 4) Update layar (putar encoder = scroll tabel hasil)
  ui.update(runner, rotenc.getPosition());
  int dir = rotenc.getDirection();
  if (dir != 0) {
    Serial.printf("dir: %d, pos: %d\n", dir, rotenc.getPosition());
  }
}
