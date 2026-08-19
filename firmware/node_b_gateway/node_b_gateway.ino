/*
 * ═══════════════════════════════════════════════════════════════════
 *  SahayaSetu — Node B Firmware  (Camp B Kiosk + Gateway ESP32)
 * ═══════════════════════════════════════════════════════════════════
 *  3 Jobs:
 *    1. Read local Camp B Serial JSON from Laptop 2 (kiosk.html)
 *    2. Receive incoming ESP-NOW packets from Node A
 *    3. HTTP POST both local & relayed payloads over Wi-Fi
 *       to Laptop 3 (server.js)
 * ═══════════════════════════════════════════════════════════════════
 */

#include <WiFi.h>
#include <esp_now.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "../include/SahayaProtocol.h"
#include "../include/NetworkConfig.h"

// ─── Globals ─────────────────────────────────────────────────────────
static uint16_t localSeq = 1;

// ─── Job 3: HTTP POST Helper ────────────────────────────────────────
bool sendHttpToBackend(const char* shelter_id,
                       const char* coordinator_id,
                       uint16_t    headcount,
                       uint8_t     water_days,
                       uint8_t     food_days,
                       uint8_t     medical_emergencies,
                       uint8_t     is_verified,
                       uint8_t     hop_count,
                       const char* relay_path,
                       uint16_t    packet_id)
{
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[NODE_B] Wi-Fi disconnected — cannot POST to Laptop 3.");
    return false;
  }

  HTTPClient http;
  http.begin(BACKEND_SERVER_URL);
  http.addHeader("Content-Type", "application/json");

  StaticJsonDocument<512> doc;
  doc["shelter_id"]           = shelter_id;
  doc["coordinator_id"]       = coordinator_id;
  doc["headcount"]            = headcount;
  doc["water_days"]           = water_days;
  doc["food_days"]            = food_days;
  doc["medical_emergencies"]  = medical_emergencies;
  doc["is_verified"]          = (is_verified == 1);
  doc["hop_count"]            = hop_count;
  doc["relay_path"]           = relay_path;
  doc["packet_id"]            = packet_id;
  doc["gateway_mac"]          = WiFi.macAddress();

  String jsonStr;
  serializeJson(doc, jsonStr);

  Serial.printf("[NODE_B] POST → %s\n", BACKEND_SERVER_URL);
  int httpCode = http.POST(jsonStr);

  if (httpCode == HTTP_CODE_OK || httpCode == 201) {
    Serial.printf("[NODE_B] ✅ Uplink OK  (HTTP %d)\n", httpCode);
    http.end();
    return true;
  } else {
    Serial.printf("[NODE_B] ⚠️ Uplink FAIL (HTTP %d)\n", httpCode);
    http.end();
    return false;
  }
}

// ─── Job 2: ESP-NOW Receive Callback (packets from Node A) ─────────
void OnDataRecv(const uint8_t *mac_addr, const uint8_t *incomingData, int len) {
  if (len != sizeof(ShelterDataPacket)) return;

  ShelterDataPacket pkt;
  memcpy(&pkt, incomingData, sizeof(pkt));

  if (pkt.magic != SAHAYA_MAGIC) return;

  // Append this node to the relay path
  char updatedPath[32];
  snprintf(updatedPath, sizeof(updatedPath), "%s->NodeB", pkt.relay_path);

  Serial.printf("\n[NODE_B] [ESP-NOW RX] Packet #%d from Shelter %s  Path: %s\n",
                pkt.packet_id, pkt.shelter_id, updatedPath);

  // Upload the relayed packet to backend over Wi-Fi
  sendHttpToBackend(pkt.shelter_id,
                    pkt.coordinator_id,
                    pkt.headcount,
                    pkt.water_days,
                    pkt.food_days,
                    pkt.medical_emergencies,
                    pkt.is_verified,
                    pkt.hop_count + 1,
                    updatedPath,
                    pkt.packet_id);
}

// ─── Job 1: Read Local Camp B Serial JSON from Laptop 2 ────────────
void processLocalSerialInput() {
  if (!Serial.available()) return;

  String line = Serial.readStringUntil('\n');
  line.trim();
  if (line.length() == 0) return;

  StaticJsonDocument<512> doc;
  DeserializationError err = deserializeJson(doc, line);
  if (err) {
    Serial.printf("[NODE_B] JSON Parse Error: %s\n", err.c_str());
    return;
  }

  const char* shelter  = doc["shelter_id"]     | "CAMP-B";
  const char* coord    = doc["coordinator_id"] | "CORD-102";
  uint16_t headcount   = doc["headcount"]            | 0;
  uint8_t  water_days  = doc["water_days"]           | 0;
  uint8_t  food_days   = doc["food_days"]            | 0;
  uint8_t  medical     = doc["medical_emergencies"]  | 0;
  uint8_t  is_verified = doc["is_verified"]          | 1;
  uint16_t pktId       = localSeq++;

  Serial.println("[NODE_B] [LOCAL] Camp B JSON received — uploading to Laptop 3 …");

  sendHttpToBackend(shelter, coord, headcount,
                    water_days, food_days, medical,
                    is_verified, 0, "NodeB(Local)", pktId);
}

// ─── setup() ────────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("\n==============================================");
  Serial.println("  SahayaSetu — Node B  (Camp B Kiosk + GW)");
  Serial.println("  Roles: Serial | ESP-NOW Recv | Wi-Fi POST");
  Serial.println("==============================================");

  // AP+STA allows ESP-NOW and Wi-Fi to coexist on the same radio
  WiFi.mode(WIFI_AP_STA);
  Serial.printf("[NODE_B] MAC Address: %s\n", WiFi.macAddress().c_str());

  // Connect to hotspot / router for internet uplink
  Serial.printf("[NODE_B] Connecting to Wi-Fi: %s …\n", DEMO_WIFI_SSID);
  WiFi.begin(DEMO_WIFI_SSID, DEMO_WIFI_PASSWORD);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\n[NODE_B] Wi-Fi connected — IP: %s\n",
                  WiFi.localIP().toString().c_str());
  } else {
    Serial.println("\n[NODE_B] Wi-Fi offline — check SSID/password in NetworkConfig.h");
  }

  // Initialise ESP-NOW
  if (esp_now_init() != ESP_OK) {
    Serial.println("[NODE_B] FATAL: ESP-NOW init failed!");
    return;
  }

  esp_now_register_recv_cb(OnDataRecv);
  Serial.println("[NODE_B] Ready — listening for Serial AND ESP-NOW …");
}

// ─── loop() ─────────────────────────────────────────────────────────
void loop() {
  // Job 1: check for local Serial JSON
  processLocalSerialInput();

  // Auto-reconnect Wi-Fi every 5 s when disconnected
  static uint32_t lastWifiCheck = 0;
  if (millis() - lastWifiCheck > 5000) {
    lastWifiCheck = millis();
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("[NODE_B] Wi-Fi lost — reconnecting …");
      WiFi.reconnect();
    }
  }

  delay(50);
}
