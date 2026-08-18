/*
 * SahayaSetu — Node B Firmware (Relay Node)
 * Receives ESP-NOW packets from Node A (or other relays), checks 64-entry DedupCache ring buffer,
 * appends hop path ("->NodeB"), and forwards packet to Node C (Gateway).
 */

#include <WiFi.h>
#include <esp_now.h>
#include "../include/SahayaProtocol.h"
#include "../include/DedupCache.h"
#include "../include/NetworkConfig.h"

// Global Dedup Engine
DedupCache dedupCache;
esp_now_peer_info_t peerC;
esp_now_peer_info_t peerBroadcast;

void registerPeers() {
  // Add Node C (Gateway)
  memset(&peerC, 0, sizeof(peerC));
  memcpy(peerC.peer_addr, MAC_NODE_C, 6);
  peerC.channel = ESPNOW_WIFI_CHANNEL;
  peerC.encrypt = false;
  esp_now_add_peer(&peerC);

  // Add Broadcast Peer
  memset(&peerBroadcast, 0, sizeof(peerBroadcast));
  memcpy(peerBroadcast.peer_addr, MAC_BROADCAST, 6);
  peerBroadcast.channel = ESPNOW_WIFI_CHANNEL;
  peerBroadcast.encrypt = false;
  esp_now_add_peer(&peerBroadcast);
}

// Receive callback for incoming ESP-NOW packets
void OnDataRecv(const uint8_t *mac_addr, const uint8_t *incomingData, int len) {
  if (len != sizeof(ShelterDataPacket)) {
    Serial.printf("[NODE_B] Ignored packet: Invalid length (%d bytes, expected %d)\n", len, sizeof(ShelterDataPacket));
    return;
  }

  ShelterDataPacket pkt;
  memcpy(&pkt, incomingData, sizeof(pkt));

  // Check Magic Bytes
  if (pkt.magic != SAHAYA_MAGIC) {
    Serial.println("[NODE_B] Ignored packet: Invalid Magic Bytes!");
    return;
  }

  uint32_t nowSec = millis() / 1000;
  Serial.printf("[NODE_B] Received Packet #%d from Shelter %s (Hop %d)\n", pkt.packet_id, pkt.shelter_id, pkt.hop_count);

  // De-duplication Check
  if (dedupCache.isDuplicateOrAdd(pkt.shelter_id, pkt.packet_id, nowSec)) {
    Serial.printf("[NODE_B] [DEDUP] Duplicate packet #%d from %s detected within 5-min TTL window -> DROPPED\n", pkt.packet_id, pkt.shelter_id);
    return;
  }

  // Update Hop Info & Path
  pkt.hop_count++;
  strncat(pkt.relay_path, "->NodeB", sizeof(pkt.relay_path) - strlen(pkt.relay_path) - 1);

  Serial.printf("[NODE_B] Forwarding Packet #%d to Gateway (Node C) | Path: %s | Headcount: %d\n",
                pkt.packet_id, pkt.relay_path, pkt.headcount);

  // Forward packet to Gateway MAC (or broadcast if needed)
  esp_err_t result = esp_now_send(MAC_NODE_C, (uint8_t*)&pkt, sizeof(pkt));
  if (result != ESP_OK) {
    Serial.println("[NODE_B] Targeted forwarding failed -> Re-trying via Broadcast MAC...");
    esp_now_send(MAC_BROADCAST, (uint8_t*)&pkt, sizeof(pkt));
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n==============================================");
  Serial.println("SahayaSetu — Node B (Relay Node)");
  Serial.println("Mode: Deduplication Engine + Hop Forwarder");
  Serial.println("==============================================");

  WiFi.mode(WIFI_STA);
  Serial.print("[NODE_B] MAC Address: ");
  Serial.println(WiFi.macAddress());

  if (esp_now_init() != ESP_OK) {
    Serial.println("[NODE_B] ERROR: ESP-NOW Init Failed!");
    return;
  }

  esp_now_register_recv_cb(OnDataRecv);
  registerPeers();
  Serial.println("[NODE_B] Relay operational. Listening for mesh packets...");
}

void loop() {
  // Relay node operates statelessly via interrupts/callbacks
  delay(1000);
}
