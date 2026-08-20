#ifndef NETWORK_CONFIG_H
#define NETWORK_CONFIG_H

#include <stdint.h>

// ΓöÇΓöÇΓöÇ ESP-NOW Configuration ΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇ
// Wi-Fi channel for ESP-NOW  (must match on BOTH ESP32 boards)
#define ESPNOW_WIFI_CHANNEL 6

// ΓöÇΓöÇΓöÇ Node A (Sender) MAC Address ΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇ
// MAC address of Board 2 (Node A)
static const uint8_t MAC_NODE_A[6] = {0xB4, 0xBF, 0xE9, 0x00, 0x49, 0xC8};

// ΓöÇΓöÇΓöÇ Node B (Gateway) MAC Address ΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇ
// Replace with the real MAC printed by WiFi.macAddress() on your Node B ESP32
static const uint8_t MAC_NODE_B[6] = {0x00, 0x70, 0x07, 0x2D, 0x33, 0x70};

// ΓöÇΓöÇΓöÇ Wi-Fi Credentials (Node B connects to hotspot / router) ΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇ
#define DEMO_WIFI_SSID     "Nothing Phone (3a)_6860"
#define DEMO_WIFI_PASSWORD "qwertyuiop"

// ΓöÇΓöÇΓöÇ Supabase Cloud REST Endpoint & Credentials ΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇ
#define SUPABASE_URL        "https://fhgktczuremvbgynelmo.supabase.co"
#define SUPABASE_ANON_KEY   "sb_publishable_f_jNci2ZW-j_uhe3KQ8ERg_iPaOY5xZ"
#define SUPABASE_REST_URL   "https://fhgktczuremvbgynelmo.supabase.co/rest/v1/telemetry"

// Optional Local Fallback URL
#define BACKEND_SERVER_URL  "http://10.20.115.191:3000/api/telemetry"

#endif // NETWORK_CONFIG_H
