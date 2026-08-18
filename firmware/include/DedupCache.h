#ifndef DEDUP_CACHE_H
#define DEDUP_CACHE_H

#include <stdint.h>
#include <string.h>

#define DEDUP_CACHE_SIZE 64
#define DEDUP_TTL_SEC 300 // 5-minute deduplication window

struct DedupEntry {
  uint32_t hash;
  uint32_t timestamp;
};

class DedupCache {
private:
  DedupEntry cache[DEDUP_CACHE_SIZE];
  uint8_t head;

  // DJB2 Hash function for shelter_id + packet_id
  uint32_t calculateHash(const char* shelter_id, uint16_t packet_id) {
    uint32_t hash = 5381;
    for (const char* p = shelter_id; *p; p++) {
      hash = ((hash << 5) + hash) + (uint8_t)(*p);
    }
    hash = ((hash << 5) + hash) + (uint8_t)(packet_id & 0xFF);
    hash = ((hash << 5) + hash) + (uint8_t)((packet_id >> 8) & 0xFF);
    return hash;
  }

public:
  DedupCache() : head(0) {
    memset(cache, 0, sizeof(cache));
  }

  // Returns true if packet is duplicate within TTL; otherwise stores packet and returns false
  bool isDuplicateOrAdd(const char* shelter_id, uint16_t packet_id, uint32_t current_time_sec) {
    uint32_t hash = calculateHash(shelter_id, packet_id);

    for (int i = 0; i < DEDUP_CACHE_SIZE; i++) {
      if (cache[i].hash == hash) {
        // Check if within TTL
        if ((current_time_sec - cache[i].timestamp) < DEDUP_TTL_SEC) {
          return true; // Duplicate hit!
        }
      }
    }

    // Insert new entry into ring buffer
    cache[head].hash = hash;
    cache[head].timestamp = current_time_sec;
    head = (head + 1) % DEDUP_CACHE_SIZE;
    return false;
  }

  void clear() {
    memset(cache, 0, sizeof(cache));
    head = 0;
  }
};

#endif // DEDUP_CACHE_H
