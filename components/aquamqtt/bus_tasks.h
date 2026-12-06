#pragma once

#include "esphome/components/uart/uart.h"
#include "esphome/core/hal.h"

#include "frame_buffer.h"
#include "state_proxy.h"

namespace esphome {
namespace aquamqtt {

/// Base for the serial bus workers. Each worker runs in its own FreeRTOS task (like the original
/// AquaMQTT firmware) because the MITM protocol has tight timing requirements (100 ms frame slots,
/// immediate response to a 194 request) which the ESPHome main loop cannot guarantee.
/// A worker is the only user of its UART; the ESPHome main loop never touches it.
class BusTask {
 public:
  BusTask(const char *name, msg::FrameBufferChannel ch, uart::UARTComponent *uart, GPIOPin *tx_enable,
          DHWState *state, StateProxy *proxy)
      : name_(name), channel_(ch), uart_(uart), tx_enable_(tx_enable), state_(state), proxy_(proxy),
        buffer_(ch, state) {}
  virtual ~BusTask() = default;

  void start(uint32_t stack_size, UBaseType_t priority);

 protected:
  static void task_entry_(void *param);
  virtual void loop_() = 0;

  void publish_stats_(bool force = false);
  void flush_read_buffer_();
  void tx_begin_();
  void tx_end_();
  /// write [frame_id] + payload + checksum
  void write_frame_(int frame_id, const uint8_t *payload, size_t length, msg::ProtocolChecksum checksum);

  const char *name_;
  msg::FrameBufferChannel channel_;
  uart::UARTComponent *uart_;
  GPIOPin *tx_enable_;
  DHWState *state_;
  StateProxy *proxy_;
  FrameBuffer buffer_;
  uint8_t transfer_[msg::HEATPUMP_MAX_FRAME_LENGTH]{};
  uint64_t messages_sent_{0};
  uint32_t last_stats_{0};
  TaskHandle_t handle_{nullptr};
};

/// LISTENER mode: passively read all traffic from a single bus.
class ListenerTask : public BusTask {
 public:
  ListenerTask(uart::UARTComponent *uart, DHWState *state, StateProxy *proxy)
      : BusTask("aquamqtt_listen", msg::FrameBufferChannel::CH_LISTENER, uart, nullptr, state, proxy) {}

 protected:
  void loop_() override;
};

/// MITM mode, main controller side: we impersonate the HMI.
/// Reads 193/67/74/217 from the main controller, answers 194 requests with the (overridden) HMI frame.
class ControllerTask : public BusTask {
 public:
  ControllerTask(uart::UARTComponent *uart, GPIOPin *tx_enable, DHWState *state, StateProxy *proxy)
      : BusTask("aquamqtt_main", msg::FrameBufferChannel::CH_MAIN, uart, tx_enable, state, proxy) {}

 protected:
  void loop_() override;
  void send_message_194_();
  RingBuffer<int, 2> sequence_;
};

enum class HMITaskState : uint8_t {
  REQUEST_194,
  SLEEP_194,
  SEND_67,
  SLEEP_67,
  SEND_74POST,
  SLEEP_74POST,
  SEND_193,
  SLEEP_193,
  SEND_217,
  SLEEP_217,
  SEND_74PRE,
  SLEEP_74PRE
};

/// MITM mode, HMI side: we impersonate the main controller.
/// Replays 67/(217)/193/(74) towards the HMI every 100 ms and requests 194 from the HMI.
class HMITask : public BusTask {
 public:
  HMITask(uart::UARTComponent *uart, GPIOPin *tx_enable, DHWState *state, StateProxy *proxy)
      : BusTask("aquamqtt_hmi", msg::FrameBufferChannel::CH_HMI, uart, tx_enable, state, proxy) {}

 protected:
  void loop_() override;
  void await_state_change_to_(HMITaskState state, bool perform);
  void send_simple_(uint8_t frame_id);
  void send_message_74_();

  HMITaskState state_machine_{HMITaskState::REQUEST_194};
  msg::ProtocolVersion version_{msg::PROTOCOL_UNKNOWN};
  uint32_t last_message_sent_{0};
  uint8_t last_emitted_request_id_{UINT8_MAX};
};

}  // namespace aquamqtt
}  // namespace esphome
