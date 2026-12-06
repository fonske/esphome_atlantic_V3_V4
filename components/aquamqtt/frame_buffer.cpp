#include "frame_buffer.h"

namespace esphome {
namespace aquamqtt {

static constexpr int FRAME_ID_LEN_BYTES = 1;

FrameBuffer::FrameBuffer(msg::FrameBufferChannel channel, DHWState *state) : state_(state), channel_(channel) {}

bool FrameBuffer::handles_(uint8_t frame_id) const {
  switch (this->channel_) {
    case msg::FrameBufferChannel::CH_LISTENER:
      return true;
    case msg::FrameBufferChannel::CH_HMI:
      // the HMI channel only receives 194 from the HMI controller
      return frame_id == msg::HMI_MESSAGE_IDENTIFIER;
    case msg::FrameBufferChannel::CH_MAIN:
    default:
      // the main channel receives 193, 67, 74 and 217 from the main controller
      return frame_id == msg::MAIN_MESSAGE_IDENTIFIER || frame_id == msg::ENERGY_MESSAGE_IDENTIFIER ||
             frame_id == msg::ERROR_MESSAGE_IDENTIFIER || frame_id == msg::EXTRA_MESSAGE_IDENTIFIER;
  }
}

int FrameBuffer::push_byte(uint8_t val) {
  // if buffer is full, drop elements from the beginning
  if (this->buffer_.is_full()) {
    uint8_t dropped = 0;
    this->buffer_.pop(dropped);
    this->dropped_++;
  }
  this->buffer_.push(val);
  return this->handle_frame_();
}

int FrameBuffer::handle_frame_() {
  if (this->buffer_.size() < 2)
    return 0;

  if (!this->is_sync_())
    return 0;

  const int payload_length = this->buffer_[1];

  int crc_len = this->locked_checksum_ == msg::CHECKSUM_TYPE_XOR ? 1 : 2;

  // wait until buffer holds a complete frame
  if (static_cast<int>(this->buffer_.size()) < FRAME_ID_LEN_BYTES + payload_length + crc_len)
    return 0;

  uint8_t frame_id = 0;
  this->buffer_.pop(frame_id);

  for (int i = 0; i < payload_length; i++) {
    uint8_t v = 0;
    this->buffer_.pop(v);
    this->transfer_[i] = v;
  }

  msg::ProtocolVersion protocol = this->locked_protocol_;
  if (protocol == msg::PROTOCOL_UNKNOWN)
    protocol = msg::getVersionByIdentifier(frame_id, payload_length);

  bool crc_ok = false;
  if (protocol == msg::PROTOCOL_NEXT || protocol == msg::PROTOCOL_ODYSSEE) {
    uint8_t actual = 0;
    this->buffer_.pop(actual);
    crc_ok = actual == msg::generateXorChecksum(this->transfer_, payload_length);
    if (crc_ok)
      this->locked_checksum_ = msg::CHECKSUM_TYPE_XOR;
  } else {
    // legacy protocol uses either XOR or CRC16
    if (this->locked_checksum_ == msg::CHECKSUM_TYPE_UNKNOWN) {
      uint8_t c1 = 0;
      this->buffer_.pop(c1);
      if (c1 == msg::generateXorChecksum(this->transfer_, payload_length)) {
        this->locked_checksum_ = msg::CHECKSUM_TYPE_XOR;
        crc_ok = true;
      } else {
        uint8_t c2 = 0;
        this->buffer_.pop(c2);
        uint16_t desired = static_cast<uint16_t>(c1 << 8 | c2);
        if (desired == crc16_ccitt(this->transfer_, payload_length)) {
          this->locked_checksum_ = msg::CHECKSUM_TYPE_CRC16;
          crc_ok = true;
        }
      }
    } else if (this->locked_checksum_ == msg::CHECKSUM_TYPE_XOR) {
      uint8_t actual = 0;
      this->buffer_.pop(actual);
      crc_ok = actual == msg::generateXorChecksum(this->transfer_, payload_length);
    } else {
      uint8_t c1 = 0, c2 = 0;
      this->buffer_.pop(c1);
      this->buffer_.pop(c2);
      uint16_t desired = static_cast<uint16_t>(c1 << 8 | c2);
      crc_ok = desired == crc16_ccitt(this->transfer_, payload_length);
    }
  }

  if (!crc_ok) {
    this->crc_fail_++;
    return 0;
  }

  // valid frame: lock protocol version
  if (this->locked_protocol_ != protocol) {
    this->locked_protocol_ = protocol;
    this->state_->set_protocol(protocol, this->locked_checksum_);
  }

  if (this->handles_(frame_id)) {
    this->state_->store_frame(frame_id, payload_length, this->transfer_);
    this->handled_++;
  } else {
    this->unhandled_++;
  }
  return frame_id;
}

// wait until ring buffer starts with the beginning of a potential message
bool FrameBuffer::is_sync_() const {
  const uint8_t id = this->buffer_[0];
  const uint8_t len = this->buffer_[1];

  auto legacy = [&]() {
    return (id == msg::HMI_MESSAGE_IDENTIFIER && len == msg::HMI_MESSAGE_LENGTH_LEGACY) ||
           (id == msg::MAIN_MESSAGE_IDENTIFIER && len == msg::MAIN_MESSAGE_LENGTH_LEGACY) ||
           (id == msg::ENERGY_MESSAGE_IDENTIFIER && len == msg::ENERGY_MESSAGE_LENGTH_LEGACY) ||
           (id == msg::ERROR_MESSAGE_IDENTIFIER && len == msg::ERROR_MESSAGE_LENGTH_LEGACY);
  };
  auto next = [&]() {
    return (id == msg::HMI_MESSAGE_IDENTIFIER && len == msg::HMI_MESSAGE_LENGTH_NEXT) ||
           (id == msg::MAIN_MESSAGE_IDENTIFIER && len == msg::MAIN_MESSAGE_LENGTH_NEXT) ||
           (id == msg::ENERGY_MESSAGE_IDENTIFIER && len == msg::ENERGY_MESSAGE_LENGTH_NEXT) ||
           (id == msg::ERROR_MESSAGE_IDENTIFIER && len == msg::ERROR_MESSAGE_LENGTH_NEXT);
  };
  auto odyssee = [&]() {
    return (id == msg::HMI_MESSAGE_IDENTIFIER && len == msg::HMI_MESSAGE_LENGTH_ODYSSEE) ||
           (id == msg::MAIN_MESSAGE_IDENTIFIER && len == msg::MAIN_MESSAGE_LENGTH_ODYSSEE) ||
           (id == msg::ENERGY_MESSAGE_IDENTIFIER && len == msg::ENERGY_MESSAGE_LENGTH_ODYSSEE) ||
           (id == msg::ERROR_MESSAGE_IDENTIFIER && len == msg::ERROR_MESSAGE_LENGTH_ODYSSEE) ||
           (id == msg::EXTRA_MESSAGE_IDENTIFIER && len == msg::EXTRA_MESSAGE_LENGTH_ODYSSEE);
  };

  switch (this->locked_protocol_) {
    case msg::PROTOCOL_LEGACY:
      return legacy();
    case msg::PROTOCOL_NEXT:
      return next();
    case msg::PROTOCOL_ODYSSEE:
      return odyssee();
    default:
      return legacy() || next() || odyssee();
  }
}

}  // namespace aquamqtt
}  // namespace esphome
