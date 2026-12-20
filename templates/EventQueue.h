#pragma once

#include "ScConfig.h"
#include <stddef.h>
#if SC_PLATFORM_AVR
#include <avr/interrupt.h>
#else
#include <atomic>
#endif

// Avoid a dependency on <type_traits> on AVR.
template <bool Small> struct ScQueueIndex { using Type = uint16_t; };
template <> struct ScQueueIndex<true> { using Type = uint8_t; };

// One producer and one consumer. On AVR, mask interrupts for the whole
// operation so that foreground and ISR pushes can also share a queue.
template <size_t Capacity = SC_EVENT_QUEUE_CAPACITY>
class ScEventQueueT {
    static_assert(Capacity > 0 && Capacity < SIZE_MAX && Capacity <= UINT16_MAX,
                  "Invalid queue capacity");
    using Index = typename ScQueueIndex<(Capacity < 256U)>::Type;
#if SC_PLATFORM_AVR
    struct Guard {
        uint8_t saved = SREG;
        Guard() { cli(); }
        ~Guard() { SREG = saved; }
    };
    template <typename T> using Counter = T;
#else
    struct Guard {};
    template <typename T> using Counter = std::atomic<T>;
#endif

    // The spare slot distinguishes empty from full without a shared count.
    volatile Counter<uint32_t> overflowCount_{0};
    volatile Counter<Index> head_{0};
    volatile Counter<Index> tail_{0};
    ScEventId buffer_[Capacity + 1U];

    static Index next(Index index) { return index == Capacity ? 0 : index + 1U; }

public:
    bool push(ScEventId eventId) {
        Guard guard;
        (void)guard;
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

    bool pushFromIsr(ScEventId eventId) { return push(eventId); }

    bool pop(ScEventId& eventId) {
        Guard guard;
        (void)guard;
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
        (void)guard;
        const size_t head = head_;
        const size_t tail = tail_;
        return head >= tail ? head - tail : (Capacity + 1U - tail) + head;
    }

    uint32_t overflowCount() const {
        Guard guard;
        (void)guard;
        return overflowCount_;
    }

    void clear() {
        Guard guard;
        (void)guard;
        tail_ = static_cast<Index>(head_);
        overflowCount_ = 0;
    }
};

typedef ScEventQueueT<SC_EVENT_QUEUE_CAPACITY> ScEventQueue;
