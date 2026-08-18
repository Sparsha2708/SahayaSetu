/*
 * SahayaSetu — Node B Firmware (Camp B Kiosk + Gateway ESP32 — Online)
 * 3 Jobs:
 *   1. Reads local Camp B Serial JSON from Laptop 2 (kiosk.html).
 *   2. Receives incoming ESP-NOW packets from Node A.
 *   3. HTTP POSTs both local & relayed payloads over Wi-Fi to Laptop 3 (server.js).
 */

#include <WiFi.h>
#include <esp_now.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "../include/SahayaProtocol.h"
#include "../include/NetworkConfig.h"

uint16_t localSeq = 1;

bool sendHttpToBackend(const char* shelter_id, const char* coordinator_id, uint16_t headcount,
                       uint8_t water_days, uint8_t food_days, uint8_t medical_emergencies,
                       uint8_t is_verified, uint8_t hop_count, const char* relay_path, uint16_t packet_id) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[NODE_B] Wi-Fi Disconnected! Cannot HTTP POST to Laptop 3.");
    return false;
  }

  HTTPClient http;
  http.begin(BACKEND_SERVER_URL);
  http.addHeader("Content-Type", "application/json");

  StaticJsonDocument<512> doc;
  doc["shelter_id"] = shelter_id;
  doc["coordinator_id"] = coordinator_id;
  doc["headcount"] = headcount;
  doc["water_days"] = water_days;
  doc["food_days"] = food_days;
  doc["medical_emergencies"] = medical_emergencies;
  doc["is_verified"] = (is_verified == 1);
  doc["hop_count"] = hop_count;
  doc["relay_path"] = relay_path;
  doc["packet_id"] = packet_id;
  doc["gateway_mac"] = WiFi.macAddress();

  String jsonStr;
  serializeJson(doc, jsonStr);

  Serial.printf("[NODE_B] HTTP POSTing to Backend (%s) -> %s\n", BACKEND_SERVER_URL, jsonStr.c_str());
  int httpCode = http.POST(jsonStr);

  if (httpCode == HTTP_CODE_OK || httpCode == 201) {
    Serial.printf("[NODE_B] ✅ UPLINK SUCCESS! HTTP Status: %d\n", httpCode);
    http.end();
    return true;
  } else {
    Serial.printf("[NODE_B] ⚠️ UPLINK FAIL! HTTP Code: %d\n", httpCode);
    http.end();
    return false;
  }
}

// Job 2: ESP-NOW Receive Callback (Receives packets from Node A)
void OnDataRecv(const uint8_t *mac_addr, const uint8_t *incomingData, int len) {
  if (len != sizeof(ShelterDataPacket)) return;

  ShelterDataPacket pkt;
  memcpy(&pkt, incomingData, sizeof(pkt));

  if (pkt.magic != SAHAYA_MAGIC) return;

  char updatedPath[32];
  snprintf(updatedPath, sizeof(updatedPath), "%s->NodeB", pkt.relay_path);

  Serial.printf("\n[NODE_B] [ESP-NOW RECV] Ingested Packet #%d from Shelter %s via Path: %s\n",
                pkt.packet_id, pkt.shelter_id, updatedPath);

  // Upload relayed packet to backend over Wi-Fi
  sendHttpToBackend(pkt.shelter_id, pkt.coordinator_id, pkt.headcount,
                    pkt.water_days, pkt.food_days, pkt.medical_emergencies,
                    pkt.is_verified, pkt.hop_count + 1, updatedPath, pkt.packet_id);
}

// Job 1: Process Local Serial Input from Laptop 2
void processLocalSerialInput() {
  if (!Serial.available()) return;

  String line = Serial.readStringUntil('\n');
  line.trim();
  if (line.length() == 0) return;

  StaticJsonDocument<512> doc;
  DeserializationError err = deserializeJson(doc, line);
  if (err) {
    Serial.print("[NODE_B] JSON Parse Error: ");
    Serial.println(err.c_str());
    return;
  }

  const char* shelter = doc["shelter_id"] | "CAMP-B";
  const char* coord = doc["coordinator_id"] | "CORD-102";
  uint16_t headcount = doc["headcount"] | 0;
  uint8_t water_days = doc["water_days"] | 0;
  uint8_t food_days = doc["food_days"] | 0;
  uint8_t medical = doc["medical_emergencies"] | 0;
  uint8_t is_verified = doc["is_verified"] | 1;
  uint16_t pktId = localSeq++;

  Serial.printf("[NODE_B] [LOCAL INPUT] Received Camp B JSON over Serial -> Uploading to Laptop 3...\n");

  sendHttpToBackend(shelter, coord, headcount, water_days, food_days, medical, is_verified, 1, "NodeB(Local)", pktId);
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n==============================================");
  Serial.println("SahayaSetu — Node B (Camp B Kiosk + Gateway)");
  Serial.println("Roles: (1) Local Serial, (2) ESP-NOW Recv, (3) Wi-Fi POST");
  Serial.println("==============================================");

  WiFi.mode(WIFI_AP_STA);
  Serial.print("[NODE_B] MAC Address: ");
  Serial.println(WiFi.macAddress());

  Serial.printf("[NODE_B] Connecting to Wi-Fi: %s...\n", DEMO_WIFI_SSID);
  WiFi.begin(DEMO_WIFI_SSID, DEMO_WIFI_PASSWORD);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 10) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n[NODE_B] Wi-Fi Connected! IP Address: " + WiFi.localIP().toString());
  } else {
    Serial.println("\n[NODE_B] Wi-Fi Pending/Offline. Make sure hotspot details are correct in NetworkConfig.h.");
  }

  if (esp_now_init() != ESP_OK) {
    Serial.println("[NODE_B] ERROR: ESP-NOW Init Failed!");
    return;
  }

  esp_now_register_recv_cb(OnDataRecv);
  Serial.println("[NODE_B] Ready. Listening for local USB Serial AND ESP-NOW arrivals...");
}

void loop() {
  processLocalSerialInput();

  static uint32_t lastWifiCheck = 0;
  if (millis() - lastWifiCheck > 5000) {
    lastWifiCheck = millis();
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.reconnect();
    }
  }

  delay(50);
}
