#pragma once

#include <cstddef>
#include <cstdint>

namespace esphome {
namespace aquamqtt {

/// Minimal fixed-size FIFO replacing locoduino/RingBuf used by the original AquaMQTT firmware.
template<typename T, size_t N> class RingBuffer {
 public:
  bool push(const T &value) {
    if (this->is_full())
      return false;
    this->data_[(this->head_ + this->size_) % N] = value;
    this->size_++;
    return true;
  }

  /// Push and drop the oldest element if the buffer is full.
  void push_overwrite(const T &value) {
    if (this->is_full()) {
      T dummy;
      this->pop(dummy);
    }
    this->push(value);
  }

  bool pop(T &out) {
    if (this->is_empty())
      return false;
    out = this->data_[this->head_];
    this->head_ = (this->head_ + 1) % N;
    this->size_--;
    return true;
  }

  /// Element access relative to the oldest element. Out of range returns a default value
  /// (the original code relies on this being safe before the buffer is filled).
  T operator[](size_t index) const {
    if (index >= this->size_)
      return T{};
    return this->data_[(this->head_ + index) % N];
  }

  void clear() {
    this->head_ = 0;
    this->size_ = 0;
  }
  size_t size() const { return this->size_; }
  bool is_full() const { return this->size_ >= N; }
  bool is_empty() const { return this->size_ == 0; }

 protected:
  T data_[N]{};
  size_t head_{0};
  size_t size_{0};
};

/// CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF), identical to FastCRC16::ccitt().
inline uint16_t crc16_ccitt(const uint8_t *data, size_t len) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; i++) {
    crc ^= static_cast<uint16_t>(data[i]) << 8;
    for (int b = 0; b < 8; b++)
      crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021) : static_cast<uint16_t>(crc << 1);
  }
  return crc;
}

}  // namespace aquamqtt
}  // namespace esphome
