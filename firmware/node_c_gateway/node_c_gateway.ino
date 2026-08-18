/*
 * SahayaSetu — Node C Firmware (Gateway / Proxy Node)
 * Receives relayed ESP-NOW packets from mesh nodes (Node B/A).
 * Bridges local mesh data to Central Dashboard Backend over HTTP POST / Wi-Fi.
 */

#include <WiFi.h>
#include <esp_now.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "../include/SahayaProtocol.h"
#include "../include/NetworkConfig.h"

// Ring buffer for offline storage when Wi-Fi uplink is momentarily lost
#define UPLINK_BUFFER_SIZE 20
ShelterDataPacket offlineBuffer[UPLINK_BUFFER_SIZE];
uint8_t bufferHead = 0;
uint8_t bufferTail = 0;

void queueForUplink(const ShelterDataPacket& pkt) {
  offlineBuffer[bufferHead] = pkt;
  bufferHead = (bufferHead + 1) % UPLINK_BUFFER_SIZE;
}

bool postTelemetryToBackend(const ShelterDataPacket& pkt) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[NODE_C] Wi-Fi Uplink Disconnected! Queuing packet locally...");
    queueForUplink(pkt);
    return false;
  }

  HTTPClient http;
  http.begin(GATEWAY_SERVER_URL);
  http.addHeader("Content-Type", "application/json");

  StaticJsonDocument<512> doc;
  doc["shelter_id"] = pkt.shelter_id;
  doc["coordinator_id"] = pkt.coordinator_id;
  doc["headcount"] = pkt.headcount;
  doc["water_days"] = pkt.water_days;
  doc["food_days"] = pkt.food_days;
  doc["medical_emergencies"] = pkt.medical_emergencies;
  doc["is_verified"] = pkt.is_verified == 1;
  doc["hop_count"] = pkt.hop_count;
  doc["relay_path"] = String(pkt.relay_path) + "->NodeC";
  doc["packet_id"] = pkt.packet_id;
  doc["timestamp"] = pkt.timestamp;
  doc["gateway_mac"] = WiFi.macAddress();

  String jsonStr;
  serializeJson(doc, jsonStr);

  Serial.printf("[NODE_C] HTTP POSTing packet #%d to %s...\n", pkt.packet_id, GATEWAY_SERVER_URL);
  int httpCode = http.POST(jsonStr);

  if (httpCode == HTTP_CODE_OK || httpCode == 201) {
    Serial.printf("[NODE_C] ✅ UPLINK SUCCESS! HTTP Status: %d\n", httpCode);
    http.end();
    return true;
  } else {
    Serial.printf("[NODE_C] ⚠️ UPLINK FAIL! HTTP Error Code: %d\n", httpCode);
    http.end();
    queueForUplink(pkt);
    return false;
  }
}

// Receive callback for incoming mesh packets
void OnDataRecv(const uint8_t *mac_addr, const uint8_t *incomingData, int len) {
  if (len != sizeof(ShelterDataPacket)) return;

  ShelterDataPacket pkt;
  memcpy(&pkt, incomingData, sizeof(pkt));

  if (pkt.magic != SAHAYA_MAGIC) return;

  Serial.printf("\n[NODE_C] [MESH GATEWAY] Received Packet #%d from Shelter %s via Path: %s\n",
                pkt.packet_id, pkt.shelter_id, pkt.relay_path);

  postTelemetryToBackend(pkt);
}

void flushOfflineBuffer() {
  if (bufferHead == bufferTail || WiFi.status() != WL_CONNECTED) return;

  Serial.println("[NODE_C] Flushing cached offline packets to uplink...");
  while (bufferTail != bufferHead && WiFi.status() == WL_CONNECTED) {
    ShelterDataPacket pkt = offlineBuffer[bufferTail];
    if (postTelemetryToBackend(pkt)) {
      bufferTail = (bufferTail + 1) % UPLINK_BUFFER_SIZE;
    } else {
      break;
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n==============================================");
  Serial.println("SahayaSetu — Node C (Gateway Node)");
  Serial.println("Mode: ESP-NOW Mesh Gateway -> Wi-Fi Dashboard Uplink");
  Serial.println("==============================================");

  // Initialize Wi-Fi for STA mode + connect to uplink router
  WiFi.mode(WIFI_AP_STA);
  Serial.print("[NODE_C] MAC Address: ");
  Serial.println(WiFi.macAddress());

  Serial.printf("[NODE_C] Connecting to Wi-Fi Network: %s...\n", GATEWAY_WIFI_SSID);
  WiFi.begin(GATEWAY_WIFI_SSID, GATEWAY_WIFI_PASSWORD);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 10) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n[NODE_C] Wi-Fi Connected! IP Address: " + WiFi.localIP().toString());
  } else {
    Serial.println("\n[NODE_C] Wi-Fi Connection Pending/Offline. Offline buffer active.");
  }

  // Initialize ESP-NOW on same channel as Wi-Fi
  if (esp_now_init() != ESP_OK) {
    Serial.println("[NODE_C] ERROR: ESP-NOW Init Failed!");
    return;
  }

  esp_now_register_recv_cb(OnDataRecv);
  Serial.println("[NODE_C] Gateway active. Listening for mesh arrivals...");
}

void loop() {
  // Check Wi-Fi reconnection and flush buffer
  static uint32_t lastCheck = 0;
  if (millis() - lastCheck > 5000) {
    lastCheck = millis();
    if (WiFi.status() == WL_CONNECTED) {
      flushOfflineBuffer();
    } else {
      WiFi.reconnect();
    }
  }
  delay(100);
}
