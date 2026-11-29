#pragma once
#include <stdint.h>

// Parameter alur Test Ping (keputusan tim)
constexpr uint8_t  PING_ATTEMPTS    = 3;     // jumlah percobaan
constexpr uint32_t PING_INTERVAL_MS = 5000;  // jeda antar percobaan
constexpr uint16_t PING_TIMEOUT_MS  = 1000;  // batas tunggu balasan ICMP W5500 (ms)
constexpr uint16_t SNMP_TIMEOUT_MS  = 300;   // batas tunggu balasan SNMP UDP 161 (ms)
constexpr const char* SNMP_COMMUNITY = "public";
constexpr int      SCROLL_DIR       = 1;     // ubah ke -1 kalau arah putar encoder terbalik

// Konfigurasi jaringan default (digunakan bila field pada layar Konfigurasi IP dikosongkan)
constexpr uint8_t DEFAULT_IP[4]      = {192, 168, 137, 2};
constexpr uint8_t DEFAULT_DNS[4]     = {8, 8, 8, 8};
constexpr uint8_t DEFAULT_GATEWAY[4] = {192, 168, 137, 1};
constexpr uint8_t DEFAULT_SUBNET[4]  = {255, 255, 255, 0};

// Wi-Fi
constexpr const char* ssid = "MySSID";
constexpr const char* password = "myPassword";

// MQTT
constexpr const char* mqtt_server = "YOUR_MQTT_BROKER_IP_ADDRESS";

