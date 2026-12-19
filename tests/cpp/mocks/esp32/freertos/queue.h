#pragma once

#include <freertos/FreeRTOS.h>
#include <deque>
#include <string.h>
#include <vector>

struct MockQueue {
    UBaseType_t capacity;
    UBaseType_t itemSize;
    std::deque<std::vector<uint8_t>> items;
};
using QueueHandle_t = MockQueue*;

inline QueueHandle_t xQueueCreate(UBaseType_t capacity, UBaseType_t itemSize) {
    // The runner owns a single queue for the lifetime of the test process.
    static MockQueue queue;
    queue = {capacity, itemSize, {}};
    return &queue;
}
inline void vQueueDelete(QueueHandle_t queue) { queue->items.clear(); }
inline UBaseType_t uxQueueMessagesWaiting(QueueHandle_t queue) { return queue->items.size(); }
inline BaseType_t xQueueSendFromISR(QueueHandle_t queue, const void* data, BaseType_t*) {
    if (queue->items.size() == queue->capacity) return pdFALSE;
    const auto* bytes = static_cast<const uint8_t*>(data);
    queue->items.emplace_back(bytes, bytes + queue->itemSize);
    return pdTRUE;
}
inline BaseType_t xQueueReceive(QueueHandle_t queue, void* data, TickType_t) {
    if (queue->items.empty()) return pdFALSE;
    memcpy(data, queue->items.front().data(), queue->itemSize);
    queue->items.pop_front();
    return pdTRUE;
}
