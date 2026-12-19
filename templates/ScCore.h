#pragma once

#include "Automaton.h"
#include "EventQueue.h"

enum class ScPriorityPolicy : uint8_t { RoundRobin = 0, DeterministicPriority = 1 };
typedef void (*ScEventCallbackFn)(ScEventId eventId, uint32_t timestampMs);

struct ScEngineConfig {
    ScPriorityPolicy controllablePolicy;
    uint8_t maxTransitionsPerCycle;
    const ScEventId* controllablePriorityOrder;
    uint16_t controllablePriorityCount;
    ScEventCallbackFn onEventExecuted;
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
    bool selectControllable(ScEventId& eventId);
    void execute(ScEventId eventId, uint32_t nowMs);

    ScAutomaton* plants_;
    size_t numPlants_;
    ScAutomaton* supervisors_;
    size_t numSupervisors_;
    ScEventMask controllableMask_;
    ScEventMask uncontrollableMask_;
    ScEngineConfig config_;
    ScEventQueue queue_;
    ScEventMask requests_{};
    ScEventId rrCursor_ = 0;
};
