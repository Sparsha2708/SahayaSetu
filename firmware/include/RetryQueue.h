#ifndef RETRY_QUEUE_H
#define RETRY_QUEUE_H

#include "SahayaProtocol.h"
#include <stdint.h>
#include <string.h>

#define RETRY_QUEUE_SIZE 16
#define MAX_UNICAST_RETRIES 3
#define RETRY_INTERVAL_MS 200

struct QueueItem {
  ShelterDataPacket packet;
  uint8_t target_mac[6];
  uint8_t retry_count;
  uint32_t last_send_time;
  bool is_active;
  bool is_waiting_ack;
};

class RetryQueue {
private:
  QueueItem queue[RETRY_QUEUE_SIZE];
  uint8_t broadcast_mac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

public:
  RetryQueue() {
    memset(queue, 0, sizeof(queue));
  }

  bool push(const ShelterDataPacket& pkt, const uint8_t* target) {
    for (int i = 0; i < RETRY_QUEUE_SIZE; i++) {
      if (!queue[i].is_active) {
        queue[i].packet = pkt;
        memcpy(queue[i].target_mac, target, 6);
        queue[i].retry_count = 0;
        queue[i].last_send_time = 0;
        queue[i].is_active = true;
        queue[i].is_waiting_ack = false;
        return true;
      }
    }
    return false; // Queue full
  }

  void handleAck(uint16_t packet_id, bool success) {
    for (int i = 0; i < RETRY_QUEUE_SIZE; i++) {
      if (queue[i].is_active && queue[i].packet.packet_id == packet_id) {
        if (success) {
          queue[i].is_active = false; // Successfully transmitted & ACKed
        } else {
          queue[i].is_waiting_ack = false; // Trigger retry on next tick
          queue[i].retry_count++;
          if (queue[i].retry_count >= MAX_UNICAST_RETRIES) {
            // Fall back to broadcast MAC
            memcpy(queue[i].target_mac, broadcast_mac, 6);
          }
        }
        break;
      }
    }
  }

  // Returns pointer to next packet needing transmission, or nullptr
  QueueItem* getNextToTransmit(uint32_t current_time_ms) {
    for (int i = 0; i < RETRY_QUEUE_SIZE; i++) {
      if (queue[i].is_active && !queue[i].is_waiting_ack) {
        if (current_time_ms - queue[i].last_send_time >= RETRY_INTERVAL_MS) {
          queue[i].last_send_time = current_time_ms;
          queue[i].is_waiting_ack = true;
          return &queue[i];
        }
      }
    }
    return nullptr;
  }

  uint8_t countActive() {
    uint8_t cnt = 0;
    for (int i = 0; i < RETRY_QUEUE_SIZE; i++) {
      if (queue[i].is_active) cnt++;
    }
    return cnt;
  }
};

#endif // RETRY_QUEUE_H
