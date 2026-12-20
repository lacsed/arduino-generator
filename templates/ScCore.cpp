#include "ScCore.h"

#if (SC_PLATFORM_ARDUINO_GENERIC || SC_PLATFORM_ESP8266) && !defined(SC_QUEUE_LOCK)
#include "ScHal.h"
void scQueueCriticalEnter() { scHalCriticalEnter(); }
void scQueueCriticalExit() { scHalCriticalExit(); }
#endif

ScEngine::ScEngine(ScAutomaton* plants, size_t numPlants, ScAutomaton* supervisors,
                   size_t numSupervisors, const ScEventMask& controllableMask,
                   const ScEventMask& uncontrollableMask, const ScEngineConfig& config)
    : plants_(plants), supervisors_(supervisors), numPlants_(plants ? numPlants : 0),
      numSupervisors_(supervisors ? numSupervisors : 0), config_(config),
      controllableMask_(controllableMask), uncontrollableMask_(uncontrollableMask) {
    // Machine descriptors and alphabets stay fixed for the engine's lifetime.
    for (size_t i = 0; i < numPlants_; ++i) {
        ScEventMask alphabet;
        plants_[i].getAlphabet(alphabet);
        scMaskOr(plantAlphabetUnion_, plantAlphabetUnion_, alphabet);
    }
}

void ScEngine::reset(bool invokeEnterHooks, uint32_t nowMs) {
    if (inStep_ || inReset_) return;
    inReset_ = true;
    queue_.clear();
    clearAllControllableRequests();
    rrCursor_ = 0;
    clearFault();
    supervisorFaultCount_ = 0;
    impossibleEventCount_ = 0;
    invalidPolicyPickCount_ = 0;
    for (size_t i = 0; i < numPlants_; ++i) plants_[i].reset(false, nowMs);
    for (size_t i = 0; i < numSupervisors_; ++i) supervisors_[i].reset(false, nowMs);
    plantCacheDirty_ = true;
    supCacheDirty_ = true;
    if (invokeEnterHooks) {
        for (size_t i = 0; i < numPlants_; ++i) plants_[i].invokeEnterHook(plants_[i].currentState());
        for (size_t i = 0; i < numSupervisors_; ++i)
            supervisors_[i].invokeEnterHook(supervisors_[i].currentState());
    }
    inReset_ = false;
}

void ScEngine::arm() {
    if (supervisorFaulted_) return;
    // Do not replay commands issued while the actuators were disarmed.
    if (!armed_) clearAllControllableRequests();
    armed_ = true;
    lastSafeReason_ = SC_SAFE_NONE;
}

void ScEngine::disarm(ScSafeReason reason) {
    armed_ = false;
    lastSafeReason_ = reason;
    clearAllControllableRequests();
    if (config_.onSafeOutputs) config_.onSafeOutputs(reason);
}

void ScEngine::clearFault() {
    supervisorFaulted_ = false;
    if (lastSafeReason_ == SC_SAFE_SUPERVISOR_DESYNC || lastSafeReason_ == SC_SAFE_STATE_TIMEOUT)
        lastSafeReason_ = SC_SAFE_NONE;
}

void ScEngine::checkStateTimeouts(uint32_t nowMs) {
    if (!armed_ || supervisorFaulted_ || !config_.timeoutRules) return;
    for (uint16_t i = 0; i < config_.timeoutRuleCount; ++i) {
        const ScStateTimeoutRule& rule = config_.timeoutRules[i];
        const uint8_t index = SC_READ_BYTE(&rule.automatonIndex);
        if (index >= numPlants_) continue;
        const ScAutomaton& plant = plants_[index];
        if (plant.currentState() != sc_detail::readTable(&rule.stateId)) continue;
        const uint32_t elapsed = nowMs - plant.stateEnteredAtMs();
        if (elapsed < SC_READ_DWORD(&rule.timeoutMs)) continue;
        supervisorFaulted_ = true;
        lastSafeReason_ = SC_SAFE_STATE_TIMEOUT;
        if (config_.onSafeOutputs) config_.onSafeOutputs(SC_SAFE_STATE_TIMEOUT);
        break;
    }
}

// A component only constrains events in its own alphabet.
static void intersectEnabled(const ScAutomaton* machines, size_t count, ScEventMask& out) {
    for (size_t i = 0; i < count; ++i) {
        ScEventMask alphabet, enabled;
        machines[i].getAlphabet(alphabet);
        machines[i].getEnabledEvents(enabled);
        scMaskNot(alphabet, alphabet);
        scMaskOr(enabled, enabled, alphabet);
        scMaskAnd(out, out, enabled);
    }
}

const ScEventMask& ScEngine::plantEnabled() const {
    if (plantCacheDirty_) {
        cachedPlantEnabled_ = plantAlphabetUnion_;
        intersectEnabled(plants_, numPlants_, cachedPlantEnabled_);
        plantCacheDirty_ = false;
    }
    return cachedPlantEnabled_;
}

const ScEventMask& ScEngine::supervisorEnabled() const {
    if (supCacheDirty_) {
        scMaskFillAll(cachedSupEnabled_);
        intersectEnabled(supervisors_, numSupervisors_, cachedSupEnabled_);
        supCacheDirty_ = false;
    }
    return cachedSupEnabled_;
}

void ScEngine::computePlantEnabled(ScEventMask& out) const {
    out = plantEnabled();
}

void ScEngine::computeSupervisorEnabled(ScEventMask& out) const {
    out = supervisorEnabled();
}

void ScEngine::computeEnabledEvents(ScEventMask& out) const {
    // E = (P & U) | (P & S & C). Supervisors cannot veto physical inputs.
    scMaskAnd(out, supervisorEnabled(), controllableMask_);
    scMaskOr(out, out, uncontrollableMask_);
    scMaskAnd(out, out, plantEnabled());
}

bool ScEngine::enqueueUncontrollable(ScEventId eventId) {
    return scMaskGetBit(uncontrollableMask_, eventId) && queue_.push(eventId);
}

bool ScEngine::enqueueUncontrollableFromIsr(ScEventId eventId) {
    return scMaskGetBit(uncontrollableMask_, eventId) && queue_.pushFromIsr(eventId);
}

bool ScEngine::requestControllable(ScEventId eventId) {
    if (!scMaskGetBit(controllableMask_, eventId)) return false;
    scMaskSetBit(requests_, eventId);
    return true;
}

void ScEngine::clearControllableRequest(ScEventId eventId) {
    scMaskSetBit(requests_, eventId, false);
}

void ScEngine::setControllableRequests(const ScEventMask& requests) {
    scMaskAnd(requests_, requests, controllableMask_);
}

bool ScEngine::selectControllable(ScEventId& eventId, uint32_t nowMs) {
    if (!armed_ || supervisorFaulted_ || scMaskIsZero(requests_)) return false;
    ScEventMask candidates;
    computeEnabledEvents(candidates);
    scMaskAnd(candidates, candidates, controllableMask_);
    scMaskAnd(candidates, candidates, requests_);
    if (scMaskIsZero(candidates)) return false;

    const bool roundRobin = config_.controllablePolicy == ScPriorityPolicy::RoundRobin;
    if (config_.controllablePolicy == ScPriorityPolicy::DynamicPolicy && config_.chooseFn) {
        const ScEventId pick = config_.chooseFn(candidates, *this, nowMs);
        if (!armed_ || supervisorFaulted_ || pick == SC_INVALID_EVENT) return false;
        if (pick < SC_NUM_EVENTS && scMaskGetBit(candidates, pick)) {
            eventId = pick;
            return true;
        }
        ++invalidPolicyPickCount_;  // Fall through to ascending IDs, ignoring any priority list.
    } else if (config_.controllablePolicy == ScPriorityPolicy::DeterministicPriority &&
               config_.controllablePriorityOrder) {
        for (size_t i = 0; i < config_.controllablePriorityCount; ++i) {
            const ScEventId id = config_.controllablePriorityOrder[i];
            if (scMaskGetBit(candidates, id)) {
                eventId = id;
                return true;
            }
        }
    }

    // Unlisted priorities use ascending event IDs. Wrap without a divide on AVR.
    const size_t start = roundRobin ? rrCursor_ : 0;
    size_t index;
    if (!scMaskFindNextSetBit(candidates, start, index) &&
        (!start || !scMaskFindNextSetBit(candidates, 0, index))) return false;
    eventId = static_cast<ScEventId>(index);
    if (roundRobin) {
        rrCursor_ = static_cast<ScEventId>(index + 1U == SC_NUM_EVENTS ? 0 : index + 1U);
    }
    return true;
}

bool ScEngine::resolveGroup(ScAutomaton* machines, size_t count, ScEventId eventId) {
    bool complete = true;
    for (size_t i = 0; i < count; ++i) {
        ScAutomaton& machine = machines[i];
        const ScApplyResult result = machine.tryResolveEvent(eventId, machine.pendingState_);
        machine.pendingTransition_ = result == ScApplyResult::Applied;
        if (result == ScApplyResult::MissingTransition) complete = false;
    }
    return complete;
}

void ScEngine::commitGroup(ScAutomaton* machines, size_t count, uint32_t nowMs) {
    for (size_t i = 0; i < count; ++i) {
        ScAutomaton& machine = machines[i];
        // Self-loops count as progress, but events outside this alphabet do not.
        if (!machine.pendingTransition_) continue;
        const ScStateId previous = machine.currentState();
        machine.commitState(machine.pendingState_, nowMs);
        machine.pendingState_ = previous;
    }
}

void ScEngine::notifyGroup(ScAutomaton* machines, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        ScAutomaton& machine = machines[i];
        if (machine.pendingState_ == machine.currentState()) continue;
        machine.invokeExitHook(machine.pendingState_);
        machine.invokeEnterHook(machine.currentState());
    }
}

bool ScEngine::execute(ScEventId eventId, uint32_t nowMs) {
    const bool plantsReady = resolveGroup(plants_, numPlants_, eventId);
    const bool supervisorsReady = resolveGroup(supervisors_, numSupervisors_, eventId);
    if (!plantsReady || (!supervisorsReady && !scMaskGetBit(uncontrollableMask_, eventId)))
        return false;
    if (!supervisorsReady) {
        supervisorFaulted_ = true;
        lastSafeReason_ = SC_SAFE_SUPERVISOR_DESYNC;
        ++supervisorFaultCount_;  // One discrepancy per occurrence, not per supervisor.
    }
    commitGroup(supervisors_, numSupervisors_, nowMs);
    commitGroup(plants_, numPlants_, nowMs);
    plantCacheDirty_ = true;
    supCacheDirty_ = true;

    notifyGroup(supervisors_, numSupervisors_);
    notifyGroup(plants_, numPlants_);
    if (!supervisorsReady && config_.onSafeOutputs) config_.onSafeOutputs(SC_SAFE_SUPERVISOR_DESYNC);
    if (config_.onEventExecuted) config_.onEventExecuted(eventId, nowMs);
    return true;
}

uint8_t ScEngine::step(uint32_t nowMs) {
    return stepWithIngress(nowMs, nullptr);
}

uint8_t ScEngine::stepWithIngress(uint32_t nowMs, bool (*receive)(ScEventId&)) {
    if (inStep_ || inReset_) return 0;
    inStep_ = true;
    checkStateTimeouts(nowMs);
    // Zero removes the configured limit, up to the representable return count.
    const uint8_t limit = config_.maxTransitionsPerCycle ? config_.maxTransitionsPerCycle : UINT8_MAX;
    uint8_t fired = 0;
    // Each iteration either fires, consumes one rejection, or stops. Never skip
    // queued observations to issue a command when the rejection budget runs out.
    size_t rejectsLeft = SC_EVENT_QUEUE_CAPACITY;
    while (fired < limit && rejectsLeft) {
        ScEventId eventId;
        if (queue_.pop(eventId) || (receive && receive(eventId))) {
            if (!scMaskGetBit(uncontrollableMask_, eventId) || !scMaskGetBit(plantEnabled(), eventId) ||
                !execute(eventId, nowMs)) {
                ++impossibleEventCount_;
                --rejectsLeft;
                continue;
            }
        } else {
            if (!selectControllable(eventId, nowMs)) break;
            clearControllableRequest(eventId);
            if (!execute(eventId, nowMs)) break;
        }
        ++fired;
    }
    for (size_t i = 0; i < numPlants_; ++i) plants_[i].runLoop();
    if (config_.requestPolicy == ScRequestPolicy::SingleCycle) clearAllControllableRequests();
    inStep_ = false;
    return fired;
}
