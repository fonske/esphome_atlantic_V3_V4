#include "bus_tasks.h"

#include "proto_Factory.h"

namespace esphome {
namespace aquamqtt {

static constexpr uint32_t STATS_INTERVAL_MS = 1000;

#if CONFIG_FREERTOS_UNICORE
static constexpr BaseType_t BUS_TASK_CORE = 0;
#else
static constexpr BaseType_t BUS_TASK_CORE = 1;
#endif

// ---------------------------------------------------------------------------------------------------------------------
// BusTask
// ---------------------------------------------------------------------------------------------------------------------

void BusTask::start(uint32_t stack_size, UBaseType_t priority) {
  if (this->tx_enable_ != nullptr) {
    this->tx_enable_->setup();
    this->tx_enable_->digital_write(false);
  }
  xTaskCreatePinnedToCore(BusTask::task_entry_, this->name_, stack_size, this, priority, &this->handle_,
                          BUS_TASK_CORE);
}

void BusTask::task_entry_(void *param) {
  auto *self = static_cast<BusTask *>(param);
  while (true) {
    self->loop_();
  }
}

void BusTask::publish_stats_(bool force) {
  const uint32_t now = millis();
  if (!force && (now - this->last_stats_) < STATS_INTERVAL_MS)
    return;
  this->last_stats_ = now;
  BufferStatistics s;
  s.msg_handled = this->buffer_.get_handled_count();
  s.msg_unhandled = this->buffer_.get_unhandled_count();
  s.msg_crc_fail = this->buffer_.get_crc_failed_count();
  s.dropped_bytes = this->buffer_.get_dropped_count();
  s.msg_sent = this->messages_sent_;
  this->state_->update_statistics(this->channel_, s);
}

void BusTask::flush_read_buffer_() {
  uint8_t b;
  while (this->uart_->available() > 0)
    this->uart_->read_byte(&b);
}

void BusTask::tx_begin_() {
  if (this->tx_enable_ != nullptr)
    this->tx_enable_->digital_write(true);
}

void BusTask::tx_end_() {
  this->uart_->flush();
  if (this->tx_enable_ != nullptr)
    this->tx_enable_->digital_write(false);
}

void BusTask::write_frame_(int frame_id, const uint8_t *payload, size_t length, msg::ProtocolChecksum checksum) {
  this->tx_begin_();
  if (frame_id >= 0)
    this->uart_->write_byte(static_cast<uint8_t>(frame_id));
  this->uart_->write_array(payload, length);
  if (checksum == msg::CHECKSUM_TYPE_CRC16) {
    const uint16_t crc = crc16_ccitt(payload, length);
    this->uart_->write_byte(static_cast<uint8_t>(crc >> 8));
    this->uart_->write_byte(static_cast<uint8_t>(crc & 0xFF));
  } else {
    this->uart_->write_byte(msg::generateXorChecksum(payload, length));
  }
  this->tx_end_();
  this->messages_sent_++;
}

// ---------------------------------------------------------------------------------------------------------------------
// ListenerTask
// ---------------------------------------------------------------------------------------------------------------------

void ListenerTask::loop_() {
  vTaskDelay(pdMS_TO_TICKS(50));
  uint8_t b;
  while (this->uart_->available() > 0) {
    if (!this->uart_->read_byte(&b))
      break;
    this->buffer_.push_byte(b);
  }
  this->publish_stats_();
}

// ---------------------------------------------------------------------------------------------------------------------
// ControllerTask (talks to the main controller, impersonates the HMI)
// ---------------------------------------------------------------------------------------------------------------------

void ControllerTask::loop_() {
  vTaskDelay(pdMS_TO_TICKS(5));
  uint8_t val;
  while (this->uart_->available() > 0) {
    if (!this->uart_->read_byte(&val))
      break;

    if (val == msg::HMI_MESSAGE_IDENTIFIER) {
      // legacy/next sequence: 67 -> 193 -> (74) -> 194
      // odyssee sequence:     67 -> 217 -> 193 -> 194 -> 74
      const int a = this->sequence_[0];
      const int b = this->sequence_[1];
      if ((a == msg::ENERGY_MESSAGE_IDENTIFIER && b == msg::MAIN_MESSAGE_IDENTIFIER) ||
          (a == msg::MAIN_MESSAGE_IDENTIFIER && b == msg::ERROR_MESSAGE_IDENTIFIER) ||
          (a == msg::EXTRA_MESSAGE_IDENTIFIER && b == msg::MAIN_MESSAGE_IDENTIFIER)) {
        this->send_message_194_();
        this->flush_read_buffer_();
        this->sequence_.clear();
        continue;
      }
    }

    const int result = this->buffer_.push_byte(val);
    if (result > 0)
      this->sequence_.push_overwrite(result);
  }
  this->publish_stats_();
}

void ControllerTask::send_message_194_() {
  msg::ProtocolVersion version = msg::PROTOCOL_UNKNOWN;
  msg::ProtocolChecksum checksum = msg::CHECKSUM_TYPE_UNKNOWN;
  const size_t length = this->proxy_->copy_frame(msg::HMI_MESSAGE_IDENTIFIER, this->transfer_, version, checksum);
  if (length == 0 || version == msg::PROTOCOL_UNKNOWN)
    return;  // no hmi message yet, cannot forward
  // the frame id (194) has already been put on the bus by the main controller
  this->write_frame_(-1, this->transfer_, length, checksum);
}

// ---------------------------------------------------------------------------------------------------------------------
// HMITask (talks to the HMI, impersonates the main controller)
// ---------------------------------------------------------------------------------------------------------------------

void HMITask::loop_() {
  if (this->version_ == msg::PROTOCOL_UNKNOWN)
    this->version_ = this->state_->get_version();

  const bool odyssee = this->version_ == msg::PROTOCOL_ODYSSEE;
  const bool perform = (millis() - this->last_message_sent_) >= msg::MESSAGE_PERIOD_MS;

  uint8_t b;
  while (this->uart_->available() > 0) {
    if (!this->uart_->read_byte(&b))
      break;
    this->buffer_.push_byte(b);
  }

  switch (this->state_machine_) {
    case HMITaskState::REQUEST_194:
      this->state_machine_ = HMITaskState::SLEEP_194;
      this->last_message_sent_ = millis();
      this->tx_begin_();
      this->uart_->write_byte(msg::HMI_MESSAGE_IDENTIFIER);
      this->tx_end_();
      // on rev 1.0 boards our read buffer may now contain the 194 loopback, drop it
      this->flush_read_buffer_();
      // make sure 194 is in the frame buffer before the actual data arrives
      this->buffer_.push_byte(msg::HMI_MESSAGE_IDENTIFIER);
      break;
    case HMITaskState::SLEEP_194:
      this->await_state_change_to_(odyssee ? HMITaskState::SEND_74POST : HMITaskState::SEND_67, perform);
      break;
    case HMITaskState::SEND_67:
      this->state_machine_ = HMITaskState::SLEEP_67;
      this->last_message_sent_ = millis();
      this->send_simple_(msg::ENERGY_MESSAGE_IDENTIFIER);
      this->flush_read_buffer_();
      break;
    case HMITaskState::SLEEP_67:
      this->await_state_change_to_(odyssee ? HMITaskState::SEND_217 : HMITaskState::SEND_193, perform);
      break;
    case HMITaskState::SEND_74POST:
      this->state_machine_ = HMITaskState::SLEEP_74POST;
      this->last_message_sent_ = millis();
      this->send_message_74_();
      this->flush_read_buffer_();
      break;
    case HMITaskState::SLEEP_74POST:
      this->await_state_change_to_(HMITaskState::SEND_67, perform);
      break;
    case HMITaskState::SEND_193:
      this->state_machine_ = HMITaskState::SLEEP_193;
      this->last_message_sent_ = millis();
      this->send_simple_(msg::MAIN_MESSAGE_IDENTIFIER);
      this->flush_read_buffer_();
      break;
    case HMITaskState::SLEEP_193:
      this->await_state_change_to_(odyssee ? HMITaskState::REQUEST_194 : HMITaskState::SEND_74PRE, perform);
      break;
    case HMITaskState::SEND_217:
      this->state_machine_ = HMITaskState::SLEEP_217;
      this->last_message_sent_ = millis();
      this->send_simple_(msg::EXTRA_MESSAGE_IDENTIFIER);
      this->flush_read_buffer_();
      break;
    case HMITaskState::SLEEP_217:
      this->await_state_change_to_(HMITaskState::SEND_193, perform);
      break;
    case HMITaskState::SEND_74PRE:
      this->state_machine_ = HMITaskState::SLEEP_74PRE;
      this->last_message_sent_ = millis();
      this->send_message_74_();
      this->flush_read_buffer_();
      break;
    case HMITaskState::SLEEP_74PRE:
      this->await_state_change_to_(HMITaskState::REQUEST_194, perform);
      break;
  }

  this->publish_stats_();
}

void HMITask::await_state_change_to_(HMITaskState state, bool perform) {
  if (perform) {
    this->state_machine_ = state;
  } else {
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

void HMITask::send_simple_(uint8_t frame_id) {
  msg::ProtocolVersion version = msg::PROTOCOL_UNKNOWN;
  msg::ProtocolChecksum checksum = msg::CHECKSUM_TYPE_UNKNOWN;
  const size_t length = this->proxy_->copy_frame(frame_id, this->transfer_, version, checksum);
  if (length == 0 || version == msg::PROTOCOL_UNKNOWN)
    return;  // nothing received from the main controller yet
  this->write_frame_(frame_id, this->transfer_, length, checksum);
}

void HMITask::send_message_74_() {
  // which error message does the HMI request?
  uint8_t request_id = UINT8_MAX;
  {
    msg::ProtocolVersion version;
    msg::ProtocolChecksum checksum = msg::CHECKSUM_TYPE_UNKNOWN;
    const size_t length = this->state_->copy_frame(msg::HMI_MESSAGE_IDENTIFIER, this->transfer_, version, checksum);
    if (length > 0) {
      auto message = msg::createHmiMessageFromBuffer(version, this->transfer_);
      request_id = message->getAttr(msg::HMI_ATTR_U8::HMI_ERROR_ID_REQUESTED);
    }
  }

  // error messages are emitted just once
  if (this->last_emitted_request_id_ == request_id)
    return;

  // do we have the requested error message in cache?
  uint8_t available_id = 0;
  msg::ProtocolVersion version;
  msg::ProtocolChecksum checksum = msg::CHECKSUM_TYPE_UNKNOWN;
  const size_t length = this->state_->copy_frame(msg::ERROR_MESSAGE_IDENTIFIER, this->transfer_, version, checksum);
  if (length > 0) {
    auto err = msg::createErrorMessageFromBuffer(version, this->transfer_);
    available_id = err->getAttr(msg::ERROR_ATTR_U8::ERROR_REQUEST_ID);
  }

  if (length > 0 && request_id == available_id) {
    this->write_frame_(msg::ERROR_MESSAGE_IDENTIFIER, this->transfer_, length, checksum);
    this->last_emitted_request_id_ = request_id;
  }
}

}  // namespace aquamqtt
}  // namespace esphome
