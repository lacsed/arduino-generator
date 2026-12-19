#pragma once

#include <freertos/FreeRTOS.h>

using TaskFunction_t = void (*)(void*);
using TaskHandle_t = void*;

// Register the task without executing the runner's infinite scheduling loop.
inline TaskFunction_t mockTask = nullptr;
inline BaseType_t xTaskCreatePinnedToCore(TaskFunction_t task, const char*, uint32_t,
                                         void*, UBaseType_t, TaskHandle_t* handle, BaseType_t) {
    mockTask = task;
    if (handle) *handle = &mockTask;
    return pdPASS;
}
inline void vTaskDelay(TickType_t) {}
