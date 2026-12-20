#pragma once

#include "Automaton.h"
#include "EventQueue.h"

enum class ScPriorityPolicy : uint8_t { RoundRobin = 0, DeterministicPriority = 1, DynamicPolicy = 2 };
enum class ScRequestPolicy : uint8_t { Latched = 0, SingleCycle = 1 };
enum ScSafeReason : uint8_t {
    SC_SAFE_NONE = 0,
    SC_SAFE_SUPERVISOR_DESYNC = 1,
    SC_SAFE_EMERGENCY_STOP = 2,
    SC_SAFE_STATE_TIMEOUT = 3,
    SC_SAFE_MANUAL_DISARM = 4,
    SC_SAFE_BOOT_UNSAFE = 5
};

class ScEngine;
typedef void (*ScEventCallbackFn)(ScEventId eventId, uint32_t timestampMs);
typedef ScEventId (*ScControllableChooseFn)(const ScEventMask& candidates, const ScEngine& engine,
                                         uint32_t nowMs);
typedef void (*ScSafeOutputsFn)(ScSafeReason reason);

struct ScStateTimeoutRule {
    uint32_t timeoutMs;
    ScStateId stateId;
    uint8_t automatonIndex;
};

struct ScEngineConfig {
    const ScEventId* controllablePriorityOrder;
    ScEventCallbackFn onEventExecuted;
    ScSafeOutputsFn onSafeOutputs;
    ScControllableChooseFn chooseFn;
    const ScStateTimeoutRule* timeoutRules;
    uint16_t controllablePriorityCount;
    uint16_t timeoutRuleCount;
    ScPriorityPolicy controllablePolicy;
    uint8_t maxTransitionsPerCycle;
    ScRequestPolicy requestPolicy;

    // Preserve the original positional initialization order while grouping pointers.
    constexpr ScEngineConfig(ScPriorityPolicy policy = ScPriorityPolicy::RoundRobin,
                             uint8_t limit = 0, const ScEventId* order = nullptr,
                             uint16_t count = 0, ScEventCallbackFn callback = nullptr,
                             ScSafeOutputsFn safeOutputs = nullptr,
                             ScControllableChooseFn chooseFn = nullptr,
                             ScRequestPolicy requestPolicy = ScRequestPolicy::Latched,
                             const ScStateTimeoutRule* timeoutRules = nullptr,
                             uint16_t timeoutRuleCount = 0)
        : controllablePriorityOrder(order), onEventExecuted(callback),
          onSafeOutputs(safeOutputs), chooseFn(chooseFn), timeoutRules(timeoutRules),
          controllablePriorityCount(count), timeoutRuleCount(timeoutRuleCount),
          controllablePolicy(policy), maxTransitionsPerCycle(limit), requestPolicy(requestPolicy) {}
};

class ScEngine {
public:
    ScEngine(ScAutomaton* plants, size_t numPlants, ScAutomaton* supervisors,
             size_t numSupervisors, const ScEventMask& controllableMask,
             const ScEventMask& uncontrollableMask, const ScEngineConfig& config);
    void reset(bool invokeEnterHooks = true, uint32_t nowMs = 0);
    void arm();
    void disarm(ScSafeReason reason = SC_SAFE_MANUAL_DISARM);
    void triggerEmergencyStop() { disarm(SC_SAFE_EMERGENCY_STOP); }
    bool isArmed() const { return armed_; }
    ScSafeReason lastSafeReason() const { return lastSafeReason_; }
    uint32_t invalidPolicyPickCount() const { return invalidPolicyPickCount_; }
    size_t plantCount() const { return numPlants_; }
    size_t supervisorCount() const { return numSupervisors_; }
    ScStateId plantState(size_t index) const {
        return index < numPlants_ ? plants_[index].currentState() : 0;
    }
    ScStateId supervisorState(size_t index) const {
        return index < numSupervisors_ ? supervisors_[index].currentState() : 0;
    }
    void computePlantEnabled(ScEventMask& out) const;
    void computeSupervisorEnabled(ScEventMask& out) const;
    void computeEnabledEvents(ScEventMask& out) const;
    bool isSupervisorFaulted() const { return supervisorFaulted_; }
    uint32_t supervisorFaultCount() const { return supervisorFaultCount_; }
    uint32_t impossibleEventCount() const { return impossibleEventCount_; }
    void clearFault();

    bool enqueueUncontrollable(ScEventId eventId);
    bool enqueueUncontrollableFromIsr(ScEventId eventId);
    bool requestControllable(ScEventId eventId);
    void clearControllableRequest(ScEventId eventId);
    void clearAllControllableRequests() { scMaskZero(requests_); }
    void setControllableRequests(const ScEventMask& requests);
    uint8_t step(uint32_t nowMs);
    // Recheck a second, nonblocking ISR FIFO at each controllable decision.
    uint8_t stepWithIngress(uint32_t nowMs, bool (*receive)(ScEventId&));
    uint32_t queueOverflowCount() const { return queue_.overflowCount(); }
    size_t queueSize() const { return queue_.size(); }

private:
    const ScEventMask& plantEnabled() const;
    const ScEventMask& supervisorEnabled() const;
    void checkStateTimeouts(uint32_t nowMs);
    bool selectControllable(ScEventId& eventId, uint32_t nowMs);
    bool execute(ScEventId eventId, uint32_t nowMs);
    static bool resolveGroup(ScAutomaton* machines, size_t count, ScEventId eventId);
    static void commitGroup(ScAutomaton* machines, size_t count, uint32_t nowMs);
    static void notifyGroup(ScAutomaton* machines, size_t count);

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
    uint32_t supervisorFaultCount_ = 0;
    uint32_t impossibleEventCount_ = 0;
    uint32_t invalidPolicyPickCount_ = 0;
    ScEventId rrCursor_ = 0;
    ScSafeReason lastSafeReason_ = SC_SAFE_NONE;
    bool armed_ = true;
    bool supervisorFaulted_ = false;
    bool inStep_ = false;
    bool inReset_ = false;
    mutable bool plantCacheDirty_ = true;
    mutable bool supCacheDirty_ = true;
};
