#pragma once

#include <atomic>
#include <cstdint>
#include <cstring>

#include "freertos_compat.h"

#include "proto_MessageConstants.h"

namespace esphome {
namespace aquamqtt {

namespace msg = ::atlantic::message;

/// Bits set in DHWState::dirty when a stored frame (or an override affecting it) changed.
enum DirtyBit : uint32_t {
  DIRTY_HMI = 1u << 0,     // 194
  DIRTY_MAIN = 1u << 1,    // 193
  DIRTY_ENERGY = 1u << 2,  // 67
  DIRTY_ERROR = 1u << 3,   // 74
  DIRTY_EXTRA = 1u << 4,   // 217
  DIRTY_ALL = 0x1F,
};

struct BufferStatistics {
  uint64_t msg_handled{0};
  uint64_t msg_unhandled{0};
  uint64_t msg_crc_fail{0};
  uint64_t dropped_bytes{0};
  uint64_t msg_sent{0};
};

/// Thread-safe store for the last known frame of each message type, as emitted by the original
/// DHW controllers (port of AquaMQTT's DHWState, without the singleton / task notifications).
class DHWState {
 public:
  DHWState() : mutex_(xSemaphoreCreateMutex()) {}

  msg::ProtocolVersion get_version() const {
    Lock l(this->mutex_);
    return this->version_;
  }
  msg::ProtocolChecksum get_checksum_type() const {
    Lock l(this->mutex_);
    return this->checksum_;
  }

  void set_protocol(msg::ProtocolVersion version, msg::ProtocolChecksum checksum) {
    Lock l(this->mutex_);
    this->version_ = version;
    this->checksum_ = checksum;
  }

  void store_frame(uint8_t frame_id, uint8_t payload_length, const uint8_t *payload) {
    Lock l(this->mutex_);
    uint8_t *dst;
    bool *has;
    uint32_t bit;
    if (!this->slot_(frame_id, dst, has, bit))
      return;
    if (*has && memcmp(dst, payload, payload_length) == 0)
      return;
    memcpy(dst, payload, payload_length);
    *has = true;
    this->dirty.fetch_or(bit);
  }

  /// Copies the last known frame payload (incl. leading length byte, excl. id / checksum).
  size_t copy_frame(uint8_t frame_id, uint8_t *buffer, msg::ProtocolVersion &version, msg::ProtocolChecksum &type) {
    Lock l(this->mutex_);
    size_t length = 0;
    uint8_t *src;
    bool *has;
    uint32_t bit;
    if (this->version_ != msg::PROTOCOL_UNKNOWN && this->slot_(frame_id, src, has, bit) && *has) {
      length = msg::lengthByFrameIdAndProtocol(frame_id, this->version_);
      memcpy(buffer, src, length);
    }
    version = this->version_;
    type = this->checksum_;
    return length;
  }

  void update_statistics(msg::FrameBufferChannel ch, const BufferStatistics &stats) {
    Lock l(this->mutex_);
    this->stats_[static_cast<int>(ch)] = stats;
  }
  BufferStatistics get_statistics(msg::FrameBufferChannel ch) const {
    Lock l(this->mutex_);
    return this->stats_[static_cast<int>(ch)];
  }

  std::atomic<uint32_t> dirty{0};

 protected:
  struct Lock {
    explicit Lock(SemaphoreHandle_t m) : m_(m) { xSemaphoreTake(m_, portMAX_DELAY); }
    ~Lock() { xSemaphoreGive(m_); }
    SemaphoreHandle_t m_;
  };

  bool slot_(uint8_t frame_id, uint8_t *&buf, bool *&has, uint32_t &bit) {
    switch (frame_id) {
      case msg::HMI_MESSAGE_IDENTIFIER:
        buf = this->hmi_, has = &this->has_hmi_, bit = DIRTY_HMI;
        return true;
      case msg::MAIN_MESSAGE_IDENTIFIER:
        buf = this->main_, has = &this->has_main_, bit = DIRTY_MAIN;
        return true;
      case msg::ENERGY_MESSAGE_IDENTIFIER:
        buf = this->energy_, has = &this->has_energy_, bit = DIRTY_ENERGY;
        return true;
      case msg::ERROR_MESSAGE_IDENTIFIER:
        buf = this->error_, has = &this->has_error_, bit = DIRTY_ERROR;
        return true;
      case msg::EXTRA_MESSAGE_IDENTIFIER:
        buf = this->extra_, has = &this->has_extra_, bit = DIRTY_EXTRA;
        return true;
      default:
        return false;
    }
  }

  SemaphoreHandle_t mutex_;
  msg::ProtocolVersion version_{msg::PROTOCOL_UNKNOWN};
  msg::ProtocolChecksum checksum_{msg::CHECKSUM_TYPE_UNKNOWN};

  bool has_hmi_{false}, has_main_{false}, has_energy_{false}, has_error_{false}, has_extra_{false};
  uint8_t hmi_[msg::HEATPUMP_MAX_FRAME_LENGTH]{};
  uint8_t main_[msg::HEATPUMP_MAX_FRAME_LENGTH]{};
  uint8_t energy_[msg::HEATPUMP_MAX_FRAME_LENGTH]{};
  uint8_t error_[msg::HEATPUMP_MAX_FRAME_LENGTH]{};
  uint8_t extra_[msg::HEATPUMP_MAX_FRAME_LENGTH]{};

  BufferStatistics stats_[3]{};
};

}  // namespace aquamqtt
}  // namespace esphome
