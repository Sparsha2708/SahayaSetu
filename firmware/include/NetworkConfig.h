#ifndef NETWORK_CONFIG_H
#define NETWORK_CONFIG_H

#include <stdint.h>

// Wi-Fi Channel for ESP-NOW (Must match across both ESP32 boards)
#define ESPNOW_WIFI_CHANNEL 1

// Node B (Gateway) Physical MAC Address
// Replace with the real MAC address of your Node B ESP32 board (printed via WiFi.macAddress())
static const uint8_t MAC_NODE_B[6] = {0x24, 0x6F, 0x28, 0xAB, 0x02, 0x02};

// Demo Wi-Fi Credentials for Node B (Phone Hotspot / Wi-Fi Router)
#define DEMO_WIFI_SSID     "YOUR_HOTSPOT_NAME"
#define DEMO_WIFI_PASSWORD "YOUR_HOTSPOT_PASSWORD"

// Central Backend Server Endpoint running on Laptop 3
// Replace 192.168.1.100 with Laptop 3's local IP address on your Wi-Fi network
#define BACKEND_SERVER_URL "http://192.168.1.100:3000/api/telemetry"

#endif // NETWORK_CONFIG_H
