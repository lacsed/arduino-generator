#pragma once

#include "Automaton.h"
#include "EventQueue.h"

enum class ScPriorityPolicy : uint8_t { RoundRobin = 0, DeterministicPriority = 1 };
typedef void (*ScEventCallbackFn)(ScEventId eventId, uint32_t timestampMs);

struct ScEngineConfig {
    const ScEventId* controllablePriorityOrder;
    ScEventCallbackFn onEventExecuted;
    uint16_t controllablePriorityCount;
    ScPriorityPolicy controllablePolicy;
    uint8_t maxTransitionsPerCycle;

    // Preserve the original positional initialization order while grouping pointers.
    constexpr ScEngineConfig(ScPriorityPolicy policy = ScPriorityPolicy::RoundRobin,
                             uint8_t limit = 0, const ScEventId* order = nullptr,
                             uint16_t count = 0, ScEventCallbackFn callback = nullptr)
        : controllablePriorityOrder(order), onEventExecuted(callback),
          controllablePriorityCount(count), controllablePolicy(policy), maxTransitionsPerCycle(limit) {}
};

class ScEngine {
public:
    ScEngine(ScAutomaton* plants, size_t numPlants, ScAutomaton* supervisors,
             size_t numSupervisors, const ScEventMask& controllableMask,
             const ScEventMask& uncontrollableMask, const ScEngineConfig& config);
    void reset(bool invokeEnterHooks = true);
    void computePlantEnabled(ScEventMask& out) const;
    void computeSupervisorEnabled(ScEventMask& out) const;
    void computeEnabledEvents(ScEventMask& out) const;

    bool enqueueUncontrollable(ScEventId eventId);
    bool enqueueUncontrollableFromIsr(ScEventId eventId);
    bool requestControllable(ScEventId eventId);
    void clearControllableRequest(ScEventId eventId);
    void setControllableRequests(const ScEventMask& requests);
    uint8_t step(uint32_t nowMs);
    uint32_t queueOverflowCount() const { return queue_.overflowCount(); }
    size_t queueSize() const { return queue_.size(); }

private:
    const ScEventMask& plantEnabled() const;
    const ScEventMask& supervisorEnabled() const;
    bool selectControllable(ScEventId& eventId);
    void execute(ScEventId eventId, uint32_t nowMs);

    ScAutomaton* plants_;
    ScAutomaton* supervisors_;
    size_t numPlants_;
    size_t numSupervisors_;
    ScEngineConfig config_;
    ScEventQueue queue_;
    ScEventMask controllableMask_;
    ScEventMask uncontrollableMask_;
    ScEventMask plantAlphabetUnion_{};
    mutable ScEventMask cachedPlantEnabled_{};
    mutable ScEventMask cachedSupEnabled_{};
    ScEventMask requests_{};
    ScEventId rrCursor_ = 0;
    mutable bool plantCacheDirty_ = true;
    mutable bool supCacheDirty_ = true;
};
