
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_now.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include "../include/SahayaProtocol.h"
#include "../include/NetworkConfig.h"

// ΓöÇΓöÇΓöÇ Constants & Globals ΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇ
#define QUEUE_FILE       "/queue.jsonl"
#define TEMP_QUEUE_FILE  "/temp_queue.jsonl"
#define MAX_QUEUE_BYTES  (500 * 1024) // 500 KB limit

static uint16_t localSeq     = 1;
static bool     isSyncing    = false;
static bool     wasConnected = false;
static bool     triggerSync  = false;

// ISR-safe queue buffer for ESP-NOW
static volatile bool     hasRelayPacket = false;
static ShelterDataPacket relayPktBuffer;

// ΓöÇΓöÇΓöÇ Forward Declarations ΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇ
void trySyncQueue();

// ΓöÇΓöÇΓöÇ Supabase HTTPS POST Single Record Helper ΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇ
bool postJsonToSupabase(const String& jsonPayload) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[NODE_B] [SUPABASE] POST aborted ΓÇö Wi-Fi is not connected.");
    return false;
  }

  WiFiClientSecure client;
  client.setInsecure(); // Bypass SSL cert validation for ESP32

  HTTPClient http;
  if (!http.begin(client, SUPABASE_REST_URL)) {
    Serial.println("[NODE_B] [SUPABASE] Failed to initialize secure HTTPS connection.");
    return false;
  }

  http.addHeader("Content-Type", "application/json");
  http.addHeader("apikey", SUPABASE_ANON_KEY);
  http.addHeader("Authorization", String("Bearer ") + SUPABASE_ANON_KEY);
  http.addHeader("Prefer", "return=minimal");

  Serial.printf("[NODE_B] [SUPABASE] Transmitting record to %s ...\n", SUPABASE_REST_URL);
  int httpCode = http.POST(jsonPayload);

  bool success = (httpCode == HTTP_CODE_OK || httpCode == 201 || httpCode == 204);
  if (success) {
    Serial.printf("[NODE_B] [SUPABASE: SUCCESS] Ingested successfully (HTTP %d)\n", httpCode);
  } else {
    Serial.printf("[NODE_B] [SUPABASE: FAILED] HTTP %d: %s\n", httpCode, http.getString().c_str());
    if (httpCode < 0) {
      Serial.printf("[NODE_B] [HTTP Error Detail] %s\n", http.errorToString(httpCode).c_str());
    }
  }

  http.end();
  return success;
}

// ΓöÇΓöÇΓöÇ Queue Sync Routine (Reads /queue.jsonl line-by-line) ΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇ
void trySyncQueue() {
  if (isSyncing) return;

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[NODE_B] [SYNC: PAUSED] Wi-Fi is offline. Waiting for network connection to sync queue...");
    return;
  }

  if (!LittleFS.exists(QUEUE_FILE)) return;

  File qFile = LittleFS.open(QUEUE_FILE, "r");
  if (!qFile || qFile.size() == 0) {
    if (qFile) qFile.close();
    return;
  }

  isSyncing = true;
  Serial.printf("\n[NODE_B] [SYNC: START] Transmitting queued records to Supabase (Queue size: %d bytes) ...\n", (int)qFile.size());

  File tmpFile = LittleFS.open(TEMP_QUEUE_FILE, "w");
  if (!tmpFile) {
    Serial.println("[NODE_B] [SYNC] Failed to create temp queue file.");
    qFile.close();
    isSyncing = false;
    return;
  }

  int syncedCount = 0;
  int failedCount = 0;
  bool stopSyncing = false;

  while (qFile.available()) {
    String line = qFile.readStringUntil('\n');
    line.trim();
    if (line.length() == 0) continue;

    if (stopSyncing) {
      tmpFile.println(line);
      failedCount++;
      continue;
    }

    if (postJsonToSupabase(line)) {
      syncedCount++;
    } else {
      // POST failed: keep this line & all remaining records in queue
      tmpFile.println(line);
      failedCount++;
      stopSyncing = true;
      Serial.println("[NODE_B] [SYNC: RETRY-QUEUED] Transmission failed or interrupted. Remaining records retained in flash for auto-retry.");
    }
  }

  qFile.close();
  tmpFile.close();

  // Replace queue file with remaining unsynced records
  LittleFS.remove(QUEUE_FILE);
  if (failedCount > 0) {
    LittleFS.rename(TEMP_QUEUE_FILE, QUEUE_FILE);
    Serial.printf("[NODE_B] [SYNC: SUMMARY] Batch finished. Synced: %d | Remaining in Queue: %d (will retry)\n", syncedCount, failedCount);
  } else {
    LittleFS.remove(TEMP_QUEUE_FILE);
    Serial.printf("[NODE_B] [SYNC: COMPLETE] All %d queued record(s) synced to Supabase successfully! Queue is now empty.\n", syncedCount);
  }

  isSyncing = false;
}

// ΓöÇΓöÇΓöÇ Queue-In Logic (Append record to LittleFS /queue.jsonl) ΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇ
void queueRecord(const char* shelter_id,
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

  // Check queue file size limit
  size_t currentSize = 0;
  if (LittleFS.exists(QUEUE_FILE)) {
    File f = LittleFS.open(QUEUE_FILE, "r");
    if (f) {
      currentSize = f.size();
      f.close();
    }
  }

  if (currentSize >= MAX_QUEUE_BYTES) {
    Serial.printf("[NODE_B] [QUEUE] Flash queue limit reached (%d KB)! Dropping record.\n", MAX_QUEUE_BYTES / 1024);
    return;
  }

  File f = LittleFS.open(QUEUE_FILE, "a");
  if (!f) {
    Serial.println("[NODE_B] [QUEUE] Failed to open /queue.jsonl for append!");
    return;
  }

  f.println(jsonStr);
  f.close();

  Serial.printf("[NODE_B] [QUEUE: STORED] Packet #%d for %s (Headcount: %d) saved to flash queue. Total buffer: %d bytes\n",
                packet_id, shelter_id, headcount, (int)(currentSize + jsonStr.length() + 1));

  // Flag main loop to trigger sync
  triggerSync = true;

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("[NODE_B] [WIFI: ONLINE] Wi-Fi connected. Cloud sync queued.");
  } else {
    Serial.println("[NODE_B] [WIFI: OFFLINE] Wi-Fi offline. Record safely preserved in flash memory.");
    WiFi.reconnect();
  }
}

// ΓöÇΓöÇΓöÇ Job 2: ESP-NOW Receive Callback (Interrupt-Safe) ΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇ
void OnDataRecv(const uint8_t *mac_addr, const uint8_t *incomingData, int len) {
  if (len != sizeof(ShelterDataPacket)) return;

  // Quickly copy into RAM buffer ΓÇö NEVER do file I/O or network calls in ISR!
  if (!hasRelayPacket) {
    memcpy((void*)&relayPktBuffer, incomingData, sizeof(ShelterDataPacket));
    hasRelayPacket = true;
  }
}

// ΓöÇΓöÇΓöÇ Process Buffered ESP-NOW Relayed Packet in Main Loop ΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇ
void processPendingRelay() {
  if (!hasRelayPacket) return;

  ShelterDataPacket pkt;
  memcpy(&pkt, (void*)&relayPktBuffer, sizeof(ShelterDataPacket));
  hasRelayPacket = false;

  if (pkt.magic != SAHAYA_MAGIC) return;

  char updatedPath[32];
  snprintf(updatedPath, sizeof(updatedPath), "%s->NodeB", pkt.relay_path);

  Serial.printf("\n[NODE_B] [ESP-NOW RX] Packet #%d from Shelter %s  Path: %s\n",
                pkt.packet_id, pkt.shelter_id, updatedPath);

  queueRecord(pkt.shelter_id,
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

// ΓöÇΓöÇΓöÇ Job 1: Read Local Camp B Serial JSON from Laptop 2 ΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇ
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

  const char* shelter = doc["shelter_id"] | doc["camp_id"] | "CAMP-B";
  const char* coord   = doc["coordinator_id"] | "CORD-102";
  uint16_t headcount  = doc["headcount"]            | 0;
  uint8_t  water_days = doc["water_days"]           | 0;
  uint8_t  food_days  = doc["food_days"]            | 0;
  uint8_t  medical    = doc["medical_emergencies"]  | 0;
  uint8_t  is_verified = doc["is_verified"]         | 1;
  uint16_t pktId      = localSeq++;

  Serial.println("[NODE_B] [LOCAL] Camp B Serial JSON received ΓÇö queuing record ...");

  queueRecord(shelter, coord, headcount,
              water_days, food_days, medical,
              is_verified, 0, "NodeB(Local)", pktId);
}

// ΓöÇΓöÇΓöÇ setup() ΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇ
void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("\n==============================================");
  Serial.println("  SahayaSetu ΓÇö Node B  (Camp B + Gateway)");
  Serial.println("  Storage: LittleFS Flash Queue (/queue.jsonl)");
  Serial.println("  Sync: Supabase Cloud REST (HTTPS)");
  Serial.println("==============================================");

  // Initialize LittleFS Flash Storage
  if (!LittleFS.begin(true)) {
    Serial.println("[NODE_B] LittleFS Mount Failed (flash queue unavailable)");
  } else {
    Serial.println("[NODE_B] LittleFS Mounted Successfully (Offline Queue Active)");
    if (LittleFS.exists(QUEUE_FILE)) {
      File q = LittleFS.open(QUEUE_FILE, "r");
      if (q) {
        Serial.printf("[NODE_B] Existing Queue Found: %d bytes waiting to sync.\n", (int)q.size());
        q.close();
      }
    }
  }

  // AP+STA allows ESP-NOW and Wi-Fi to coexist on the same radio
  WiFi.mode(WIFI_AP_STA);
  delay(100); // Let radio hardware fully initialize — without this the MAC
              // can read as 00:00:00:00:00:00 on a cold boot
  Serial.printf("[NODE_B] MAC Address: %s\n", WiFi.macAddress().c_str());

  // Connect to Wi-Fi / Hotspot for internet uplink
  Serial.printf("[NODE_B] Connecting to Wi-Fi: %s ΓÇª\n", DEMO_WIFI_SSID);
  WiFi.begin(DEMO_WIFI_SSID, DEMO_WIFI_PASSWORD);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    wasConnected = true;
    Serial.printf("\n[NODE_B] Wi-Fi connected! IP: %s | Channel: %d\n",
                  WiFi.localIP().toString().c_str(), WiFi.channel());
    triggerSync = true;
    if (WiFi.status() == WL_CONNECTED) {
    wasConnected = true;
    Serial.printf("\n[NODE_B] Wi-Fi connected! IP: %s\n",
                  WiFi.localIP().toString().c_str());
    Serial.printf("[NODE_B] WiFi channel: %d\n", WiFi.channel());   // <-- add this
    triggerSync = true;
}
  } else {
    wasConnected = false;
    Serial.println("\n[NODE_B] [STATUS: OFFLINE] Wi-Fi offline ΓÇö records will queue safely in LittleFS flash.");
  }

  // Initialize ESP-NOW
  if (esp_now_init() != ESP_OK) {
    Serial.println("[NODE_B] FATAL: ESP-NOW init failed!");
    return;
  }

  // Cast to esp_now_recv_cb_t to support both ESP32 Core 2.x and 3.x signatures
  esp_now_register_recv_cb((esp_now_recv_cb_t)OnDataRecv);
  Serial.println("[NODE_B] Ready ΓÇö listening for Serial AND ESP-NOW ΓÇª");
}

// ΓöÇΓöÇΓöÇ loop() ΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇΓöÇ
void loop() {
  // Job 1: Check for local Serial JSON from kiosk
  processLocalSerialInput();

  // Job 2: Check for incoming ESP-NOW packets safely in main task
  processPendingRelay();

  // Track Wi-Fi status transitions
  bool isConnected = (WiFi.status() == WL_CONNECTED);
  if (isConnected && !wasConnected) {
    wasConnected = true;
    Serial.printf("\n[NODE_B] [WIFI: RECONNECTED] Online! IP: %s\n", WiFi.localIP().toString().c_str());
    Serial.println("[NODE_B] [AUTO-RETRY] Network restored! Triggering queue sync to Supabase...");
    triggerSync = true;
  } else if (!isConnected && wasConnected) {
    wasConnected = false;
    Serial.println("\n[NODE_B] [WIFI: LOST] Connection lost! Entering offline flash queue mode.");
  }

  // Auto-reconnect Wi-Fi every 5s when disconnected
  static uint32_t lastWifiCheck = 0;
  if (millis() - lastWifiCheck > 5000) {
    lastWifiCheck = millis();
    if (!isConnected) {
      Serial.println("[NODE_B] [WIFI: RETRYING] Attempting to reconnect to Wi-Fi hotspot...");
      WiFi.reconnect();
    }
  }

  // Perform queued sync if requested or periodically every 15s
  static uint32_t lastSyncAttempt = 0;
  if (triggerSync || (millis() - lastSyncAttempt > 15000)) {
    triggerSync = false;
    lastSyncAttempt = millis();
    if (isConnected) {
      trySyncQueue();
    }
  }

  delay(30);
}
