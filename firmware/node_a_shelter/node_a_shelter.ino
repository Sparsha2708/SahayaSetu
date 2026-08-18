/*
 * SahayaSetu — Node A Firmware (Camp A Kiosk ESP32 — Offline Sender)
 * Job: Reads Serial JSON from Laptop 1 (kiosk.html) and transmits directly
 * over ESP-NOW to Node B's MAC address. Node A never receives or relays.
 */

#include <WiFi.h>
#include <esp_now.h>
#include <ArduinoJson.h>
#include "../include/SahayaProtocol.h"
#include "../include/NetworkConfig.h"

uint16_t packetSequence = 1;
esp_now_peer_info_t peerB;

void OnDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
  Serial.print("[NODE_A] ESP-NOW Send Callback Status: ");
  if (status == ESP_NOW_SEND_SUCCESS) {
    Serial.println("SUCCESS (Delivered to Node B)");
  } else {
    Serial.println("FAIL (Node B unreachable or out of range)");
  }
}

void registerPeerB() {
  memset(&peerB, 0, sizeof(peerB));
  memcpy(peerB.peer_addr, MAC_NODE_B, 6);
  peerB.channel = ESPNOW_WIFI_CHANNEL;
  peerB.encrypt = false;
  
  if (esp_now_add_peer(&peerB) == ESP_OK) {
    Serial.println("[NODE_A] Added Node B MAC to ESP-NOW Peer Table.");
  } else {
    Serial.println("[NODE_A] Note: Peer B already exists or register error.");
  }
}

void processSerialInput() {
  if (!Serial.available()) return;

  String line = Serial.readStringUntil('\n');
  line.trim();
  if (line.length() == 0) return;

  StaticJsonDocument<512> doc;
  DeserializationError err = deserializeJson(doc, line);
  if (err) {
    Serial.print("[NODE_A] JSON Parse Error: ");
    Serial.println(err.c_str());
    return;
  }

  ShelterDataPacket pkt;
  memset(&pkt, 0, sizeof(pkt));

  pkt.magic = SAHAYA_MAGIC;
  pkt.packet_id = packetSequence++;
  
  const char* shelter = doc["shelter_id"] | "CAMP-A";
  const char* coord = doc["coordinator_id"] | "CORD-101";
  strncpy(pkt.shelter_id, shelter, sizeof(pkt.shelter_id) - 1);
  strncpy(pkt.coordinator_id, coord, sizeof(pkt.coordinator_id) - 1);

  pkt.headcount = doc["headcount"] | 0;
  pkt.water_days = doc["water_days"] | 0;
  pkt.food_days = doc["food_days"] | 0;
  pkt.medical_emergencies = doc["medical_emergencies"] | 0;
  pkt.is_verified = doc["is_verified"] | 1;
  pkt.hop_count = 1;
  strncpy(pkt.relay_path, "NodeA", sizeof(pkt.relay_path) - 1);
  pkt.timestamp = millis() / 1000;

  Serial.printf("[NODE_A] Transmitting Packet #%d to Node B via ESP-NOW -> Shelter: %s | Headcount: %d\n",
                pkt.packet_id, pkt.shelter_id, pkt.headcount);

  esp_err_t result = esp_now_send(MAC_NODE_B, (uint8_t*)&pkt, sizeof(pkt));
  if (result != ESP_OK) {
    Serial.println("[NODE_A] ESP-NOW Send Command Failed!");
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n==============================================");
  Serial.println("SahayaSetu — Node A (Camp A Kiosk)");
  Serial.println("Role: Offline Sender -> ESP-NOW Direct to Node B");
  Serial.println("==============================================");

  WiFi.mode(WIFI_STA);
  Serial.print("[NODE_A] MAC Address: ");
  Serial.println(WiFi.macAddress());

  if (esp_now_init() != ESP_OK) {
    Serial.println("[NODE_A] ERROR: ESP-NOW Init Failed!");
    return;
  }

  esp_now_register_send_cb(OnDataSent);
  registerPeerB();
  Serial.println("[NODE_A] Ready. Listening for USB Serial commands from Laptop 1...");
}

void loop() {
  processSerialInput();
  delay(50);
}
