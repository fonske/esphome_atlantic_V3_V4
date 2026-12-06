#pragma once

// FreeRTOS primitives used by this component. On ESP32 these are the real thing; on the ESPHome `host`
// platform (Linux/macOS, used for testing against a pseudo terminal) they are mapped onto std::thread/mutex.

#ifdef USE_HOST

#include <chrono>
#include <cstdint>
#include <mutex>
#include <thread>

using BaseType_t = int;
using UBaseType_t = unsigned int;
using TickType_t = uint32_t;
using TaskHandle_t = void *;
using SemaphoreHandle_t = std::mutex *;
using TaskFunction_t = void (*)(void *);

#ifndef pdTRUE
#define pdTRUE 1
#endif
#ifndef portMAX_DELAY
#define portMAX_DELAY 0xFFFFFFFFu
#endif
#ifndef pdMS_TO_TICKS
#define pdMS_TO_TICKS(ms) (static_cast<TickType_t>(ms))
#endif

inline SemaphoreHandle_t xSemaphoreCreateMutex() { return new std::mutex(); }  // NOLINT
inline BaseType_t xSemaphoreTake(SemaphoreHandle_t m, TickType_t /*timeout*/) {
  m->lock();
  return pdTRUE;
}
inline BaseType_t xSemaphoreGive(SemaphoreHandle_t m) {
  m->unlock();
  return pdTRUE;
}
inline void vTaskDelay(TickType_t ticks) { std::this_thread::sleep_for(std::chrono::milliseconds(ticks)); }
inline BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char * /*name*/, uint32_t /*stack*/, void *param,
                                          UBaseType_t /*prio*/, TaskHandle_t *handle, BaseType_t /*core*/) {
  std::thread t(fn, param);
  t.detach();
  if (handle != nullptr)
    *handle = nullptr;
  return pdTRUE;
}

#else

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#endif
