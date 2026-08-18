/*
 * SahayaSetu — Node A Firmware (Shelter Kiosk Node)
 * Reads coordinator JSON commands from Serial (Kiosk Web UI)
 * Transmits structured ShelterDataPacket to Node B via ESP-NOW with ACK retry queue
 */

#include <WiFi.h>
#include <esp_now.h>
#include <ArduinoJson.h>
#include "../include/SahayaProtocol.h"
#include "../include/RetryQueue.h"
#include "../include/NetworkConfig.h"

// Global instances
RetryQueue retryQueue;
uint16_t globalPacketSeq = 1;
esp_now_peer_info_t peerB;
esp_now_peer_info_t peerBroadcast;

// Last sent packet ID for callback tracking
volatile uint16_t lastSentPacketId = 0;

// ESP-NOW Send Callback (ESP-IDF / Arduino ESP32 core compatible)
#if defined(ESP_IDF_VERSION_MAJOR) && ESP_IDF_VERSION_MAJOR >= 5
void OnDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
#else
void OnDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
#endif
  bool isSuccess = (status == ESP_NOW_SEND_SUCCESS);
  Serial.print("[NODE_A] ESP-NOW Send Callback -> Status: ");
  Serial.println(isSuccess ? "SUCCESS (ACK Received)" : "FAIL (Retrying)");
  
  if (lastSentPacketId > 0) {
    retryQueue.handleAck(lastSentPacketId, isSuccess);
  }
}

void registerPeers() {
  // Add Node B (Relay)
  memset(&peerB, 0, sizeof(peerB));
  memcpy(peerB.peer_addr, MAC_NODE_B, 6);
  peerB.channel = ESPNOW_WIFI_CHANNEL;
  peerB.encrypt = false;
  esp_now_add_peer(&peerB);

  // Add Broadcast Peer
  memset(&peerBroadcast, 0, sizeof(peerBroadcast));
  memcpy(peerBroadcast.peer_addr, MAC_BROADCAST, 6);
  peerBroadcast.channel = ESPNOW_WIFI_CHANNEL;
  peerBroadcast.encrypt = false;
  esp_now_add_peer(&peerBroadcast);
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n==============================================");
  Serial.println("SahayaSetu — Node A (Shelter Kiosk)");
  Serial.println("Mode: Offline Kiosk Input -> ESP-NOW Mesh");
  Serial.println("==============================================");

  WiFi.mode(WIFI_STA);
  Serial.print("[NODE_A] MAC Address: ");
  Serial.println(WiFi.macAddress());

  if (esp_now_init() != ESP_OK) {
    Serial.println("[NODE_A] ERROR: ESP-NOW Init Failed!");
    return;
  }

  esp_now_register_send_cb(OnDataSent);
  registerPeers();
  Serial.println("[NODE_A] Ready to receive Kiosk commands over Serial.");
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

  // Construct binary packet
  ShelterDataPacket pkt;
  memset(&pkt, 0, sizeof(pkt));

  pkt.magic = SAHAYA_MAGIC;
  pkt.version = SAHAYA_VERSION;
  pkt.packet_type = PACKET_TYPE_SHELTER_DATA;
  pkt.packet_id = globalPacketSeq++;
  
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

  Serial.printf("[NODE_A] Packet #%d Created -> Shelter: %s, Headcount: %d, Needs: [Water:%d, Food:%d, Med:%d]\n",
                pkt.packet_id, pkt.shelter_id, pkt.headcount, pkt.water_days, pkt.food_days, pkt.medical_emergencies);

  // Push into retry queue targeting Node B
  retryQueue.push(pkt, MAC_NODE_B);
}

void loop() {
  processSerialInput();

  // Handle retry queue transmissions
  uint32_t now = millis();
  QueueItem* item = retryQueue.getNextToTransmit(now);
  if (item != nullptr) {
    lastSentPacketId = item->packet.packet_id;
    Serial.printf("[NODE_A] Transmitting Packet #%d (Attempt %d) to MAC: %02X:%02X:%02X:%02X:%02X:%02X...\n",
                  item->packet.packet_id, item->retry_count + 1,
                  item->target_mac[0], item->target_mac[1], item->target_mac[2],
                  item->target_mac[3], item->target_mac[4], item->target_mac[5]);

    esp_err_t result = esp_now_send(item->target_mac, (uint8_t*)&item->packet, sizeof(item->packet));
    if (result != ESP_OK) {
      Serial.println("[NODE_A] Transmission Trigger Failed!");
      retryQueue.handleAck(item->packet.packet_id, false);
    }
  }

  delay(50);
}
