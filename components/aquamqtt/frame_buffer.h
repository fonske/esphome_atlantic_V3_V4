#pragma once

#include "dhw_state.h"
#include "ring_buffer.h"

namespace esphome {
namespace aquamqtt {

/// Byte-wise frame parser for the Atlantic one-wire serial protocol (port of AquaMQTT FrameBuffer).
/// Detects protocol variant (LEGACY / NEXT / ODYSSEE) and checksum type (XOR / CRC16), validates frames
/// and stores the ones relevant to this channel into the DHWState.
class FrameBuffer {
 public:
  FrameBuffer(msg::FrameBufferChannel channel, DHWState *state);

  /// Push one received byte. Returns the frame id if a complete valid frame was parsed, 0 otherwise.
  int push_byte(uint8_t val);

  uint64_t get_dropped_count() const { return this->dropped_; }
  uint64_t get_crc_failed_count() const { return this->crc_fail_; }
  uint64_t get_unhandled_count() const { return this->unhandled_; }
  uint64_t get_handled_count() const { return this->handled_; }

 protected:
  int handle_frame_();
  bool is_sync_() const;
  bool handles_(uint8_t frame_id) const;

  DHWState *state_;
  msg::FrameBufferChannel channel_;
  msg::ProtocolVersion locked_protocol_{msg::PROTOCOL_UNKNOWN};
  msg::ProtocolChecksum locked_checksum_{msg::CHECKSUM_TYPE_UNKNOWN};

  RingBuffer<uint8_t, msg::HEATPUMP_MAX_FRAME_LENGTH> buffer_;
  uint8_t transfer_[msg::HEATPUMP_MAX_FRAME_LENGTH]{};

  uint64_t dropped_{0};
  uint64_t crc_fail_{0};
  uint64_t unhandled_{0};
  uint64_t handled_{0};
};

}  // namespace aquamqtt
}  // namespace esphome
