/*
 * ═══════════════════════════════════════════════════════════════════
 *  SahayaSetu — Node A Firmware  (Camp A Kiosk ESP32 — Offline Sender)
 * ═══════════════════════════════════════════════════════════════════
 *  Job:  Read Serial JSON from Laptop 1 (kiosk.html),
 *        parse it into a ShelterDataPacket,
 *        and transmit via esp_now_send() to Node B's MAC.
 *
 *  Node A is NEVER online — it only sends over the radio link.
 * ═══════════════════════════════════════════════════════════════════
 */

#include <WiFi.h>
#include <esp_now.h>
#include <ArduinoJson.h>
#include "../include/SahayaProtocol.h"
#include "../include/NetworkConfig.h"

// ─── Globals ─────────────────────────────────────────────────────────
static uint16_t          packetSequence = 1;
static esp_now_peer_info_t peerB;

// ─── ESP-NOW Send Callback ──────────────────────────────────────────
void OnDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
  Serial.print("[NODE_A] ESP-NOW Send Status: ");
  if (status == ESP_NOW_SEND_SUCCESS) {
    Serial.println("SUCCESS ✔  (Delivered to Node B)");
  } else {
    Serial.println("FAIL ✘  (Node B unreachable or out of range)");
  }
}

// ─── Register Node B as ESP-NOW Peer ────────────────────────────────
void registerPeerB() {
  memset(&peerB, 0, sizeof(peerB));
  memcpy(peerB.peer_addr, MAC_NODE_B, 6);
  peerB.channel = ESPNOW_WIFI_CHANNEL;
  peerB.encrypt = false;

  esp_err_t rc = esp_now_add_peer(&peerB);
  if (rc == ESP_OK) {
    Serial.println("[NODE_A] Registered Node B MAC in ESP-NOW peer table.");
  } else if (rc == ESP_ERR_ESPNOW_EXIST) {
    Serial.println("[NODE_A] Peer B already registered — skipping.");
  } else {
    Serial.printf("[NODE_A] add_peer error 0x%04X\n", rc);
  }
}

// ─── Serial JSON ➜ ShelterDataPacket ➜ esp_now_send() ───────────────
void processSerialInput() {
  if (!Serial.available()) return;

  String line = Serial.readStringUntil('\n');
  line.trim();
  if (line.length() == 0) return;

  // Parse JSON from kiosk.html
  StaticJsonDocument<512> doc;
  DeserializationError err = deserializeJson(doc, line);
  if (err) {
    Serial.printf("[NODE_A] JSON Parse Error: %s\n", err.c_str());
    return;
  }

  // Build binary packet
  ShelterDataPacket pkt;
  memset(&pkt, 0, sizeof(pkt));

  pkt.magic     = SAHAYA_MAGIC;
  pkt.packet_id = packetSequence++;

  const char* shelter = doc["shelter_id"] | doc["camp_id"] | "CAMP-A";
  const char* coord   = doc["coordinator_id"] | "CORD-101";
  strncpy(pkt.shelter_id,     shelter, sizeof(pkt.shelter_id)     - 1);
  strncpy(pkt.coordinator_id, coord,   sizeof(pkt.coordinator_id) - 1);

  pkt.headcount            = doc["headcount"]            | 0;
  pkt.water_days           = doc["water_days"]           | 0;
  pkt.food_days            = doc["food_days"]            | 0;
  pkt.medical_emergencies  = doc["medical_emergencies"]  | 0;
  pkt.is_verified          = doc["is_verified"]          | 1;
  pkt.hop_count            = 1;                          // originated at Node A
  strncpy(pkt.relay_path, "NodeA", sizeof(pkt.relay_path) - 1);
  pkt.timestamp            = millis() / 1000;

  // Transmit
  Serial.printf("[NODE_A] TX Packet #%d → Node B | Shelter: %s | Headcount: %d\n",
                pkt.packet_id, pkt.shelter_id, pkt.headcount);

  esp_err_t result = esp_now_send(MAC_NODE_B, (uint8_t*)&pkt, sizeof(pkt));
  if (result != ESP_OK) {
    Serial.printf("[NODE_A] esp_now_send() failed — error 0x%04X\n", result);
  }
}

// ─── setup() ────────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("\n==============================================");
  Serial.println("  SahayaSetu — Node A  (Camp A Kiosk)");
  Serial.println("  Role: Offline Sender → ESP-NOW Direct to B");
  Serial.println("==============================================");

  WiFi.mode(WIFI_STA);
  Serial.printf("[NODE_A] MAC Address: %s\n", WiFi.macAddress().c_str());

  if (esp_now_init() != ESP_OK) {
    Serial.println("[NODE_A] FATAL: ESP-NOW init failed!");
    return;
  }

  // Cast to esp_now_send_cb_t to support both ESP32 Core 2.x and 3.x signatures
  esp_now_register_send_cb((esp_now_send_cb_t)OnDataSent);
  registerPeerB();

  Serial.println("[NODE_A] Ready — listening for USB Serial JSON from Laptop 1 …");
}

// ─── loop() ─────────────────────────────────────────────────────────
void loop() {
  processSerialInput();
  delay(50);
}
