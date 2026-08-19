#ifndef SAHAYA_PROTOCOL_H
#define SAHAYA_PROTOCOL_H

#pragma once

#include <stdint.h>

// Magic identifier — ASCII "SH" (0x53 0x48)
#define SAHAYA_MAGIC 0x5348

// ─── ShelterDataPacket ───────────────────────────────────────────────
// Binary packet sent over ESP-NOW from Node A ──► Node B
struct __attribute__((packed)) ShelterDataPacket {
  uint16_t magic;               // Magic bytes  (0x5348)
  uint16_t packet_id;           // Sequence number
  char     shelter_id[12];      // e.g. "CAMP-A"
  char     coordinator_id[16];  // e.g. "CORD-101"
  uint16_t headcount;           // Total headcount at shelter
  uint8_t  water_days;          // Days of drinking water remaining
  uint8_t  food_days;           // Days of food remaining
  uint8_t  medical_emergencies; // Critical medical emergency count
  uint8_t  is_verified;         // 1 = Coordinator-attested data
  uint8_t  hop_count;           // 1 = from Node A, 0 = Node B local
  char     relay_path[24];      // e.g. "NodeA->NodeB"
  uint32_t timestamp;           // Seconds since boot (millis/1000)
};

#endif // SAHAYA_PROTOCOL_H
