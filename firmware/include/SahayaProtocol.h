#ifndef SAHAYA_PROTOCOL_H
#define SAHAYA_PROTOCOL_H

#include <stdint.h>

#define SAHAYA_MAGIC 0x5348 // "SH" Magic identifier

// Packet structure sent over ESP-NOW from Node A to Node B
struct __attribute__((packed)) ShelterDataPacket {
  uint16_t magic;              // Magic bytes (0x5348)
  uint16_t packet_id;          // Sequence ID
  char     shelter_id[12];     // e.g. "CAMP-A" or "CAMP-B"
  char     coordinator_id[16]; // e.g. "CORD-101"
  uint16_t headcount;          // Total headcount
  uint8_t  water_days;         // Water supply days remaining
  uint8_t  food_days;          // Food supply days remaining
  uint8_t  medical_emergencies;// Critical emergency count
  uint8_t  is_verified;        // 1 = Coordinator attested
  uint8_t  hop_count;          // Hop counter (1 for Node A, 0 for Node B direct)
  char     relay_path[24];     // Path string, e.g. "NodeA->NodeB"
  uint32_t timestamp;          // Seconds timestamp
};

#endif // SAHAYA_PROTOCOL_H
