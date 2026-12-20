#pragma once

#include "ScConfig.h"
#include <stddef.h>
#if defined(SC_QUEUE_LOCK) != defined(SC_QUEUE_UNLOCK)
#error "Define both SC_QUEUE_LOCK() and SC_QUEUE_UNLOCK()"
#endif

#if defined(SC_QUEUE_LOCK)
// Optional standalone port: provide ISR-safe hooks in every translation unit.
#elif SC_PLATFORM_AVR
#include <avr/interrupt.h>
#elif SC_PLATFORM_HOST
#include <atomic>
#elif SC_PLATFORM_ESP32
#include <freertos/FreeRTOS.h>
#else
// The implementation lives in ScCore.cpp to keep Arduino.h out of this header.
void scQueueCriticalEnter();
void scQueueCriticalExit();
#endif

// Avoid a dependency on <type_traits> on AVR.
template <bool Small> struct ScQueueIndex { using Type = uint16_t; };
template <> struct ScQueueIndex<true> { using Type = uint8_t; };

// Serialize the entire ring operation, including the payload copy. Atomic
// indices alone cannot protect simultaneous foreground and ISR producers.
template <size_t Capacity = SC_EVENT_QUEUE_CAPACITY>
class ScEventQueueT {
    static_assert(Capacity > 0 && Capacity < UINT16_MAX,
                  "Invalid queue capacity");
    using Index = typename ScQueueIndex<(Capacity < 256U)>::Type;
    struct Guard {
#if defined(SC_QUEUE_LOCK)
        explicit Guard(bool = false) { SC_QUEUE_LOCK(); }
        ~Guard() { SC_QUEUE_UNLOCK(); }
#elif SC_PLATFORM_AVR
        uint8_t saved = SREG;
        explicit Guard(bool = false) { cli(); }
        ~Guard() {
            __asm__ __volatile__("" ::: "memory");
            SREG = saved;
        }
#elif SC_PLATFORM_ESP32
        static portMUX_TYPE* mux() {
            static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
            return &lock;
        }
        bool isr;
        explicit Guard(bool fromIsr = false) : isr(fromIsr) {
            if (isr) portENTER_CRITICAL_ISR(mux());
            else portENTER_CRITICAL(mux());
        }
        ~Guard() {
            if (isr) portEXIT_CRITICAL_ISR(mux());
            else portEXIT_CRITICAL(mux());
        }
#elif SC_PLATFORM_HOST
        static std::atomic_flag& lock() {
            static std::atomic_flag flag = ATOMIC_FLAG_INIT;
            return flag;
        }
        explicit Guard(bool = false) {
            while (lock().test_and_set(std::memory_order_acquire)) {}
        }
        ~Guard() { lock().clear(std::memory_order_release); }
#else
        // A generic Arduino ISR already has interrupts disabled and must not
        // enable them on return. Xtensa can restore the actual prior level.
        bool lock;
        explicit Guard(bool fromIsr = false) : lock(!fromIsr || SC_PLATFORM_ESP8266) {
            if (lock) scQueueCriticalEnter();
        }
        ~Guard() { if (lock) scQueueCriticalExit(); }
#endif
    };

    // The spare slot distinguishes empty from full without a shared count.
    volatile uint32_t overflowCount_ = 0;
    volatile Index head_ = 0;
    volatile Index tail_ = 0;
    ScEventId buffer_[Capacity + 1U];

    static Index next(Index index) { return index == Capacity ? 0 : index + 1U; }

    bool pushLocked(ScEventId eventId) {
        const Index head = head_;
        const Index after = next(head);
        if (after == tail_) {
            ++overflowCount_;
            return false;
        }
        buffer_[head] = eventId;
        head_ = after;
        return true;
    }

public:
    bool push(ScEventId eventId) {
        Guard guard;
        return pushLocked(eventId);
    }

    bool pushFromIsr(ScEventId eventId) {
        Guard guard(true);
        return pushLocked(eventId);
    }

    bool pop(ScEventId& eventId) {
        Guard guard;
        const Index tail = tail_;
        if (tail == head_) return false;
        eventId = buffer_[tail];
        tail_ = next(tail);
        return true;
    }

    bool isEmpty() const { return size() == 0; }
    bool isFull() const { return size() == Capacity; }
    size_t capacity() const { return Capacity; }

    size_t size() const {
        Guard guard;
        const size_t head = head_;
        const size_t tail = tail_;
        return head >= tail ? head - tail : (Capacity + 1U - tail) + head;
    }

    uint32_t overflowCount() const {
        Guard guard;
        return overflowCount_;
    }

    void clear() {
        Guard guard;
        tail_ = static_cast<Index>(head_);
        overflowCount_ = 0;
    }
};

typedef ScEventQueueT<SC_EVENT_QUEUE_CAPACITY> ScEventQueue;
