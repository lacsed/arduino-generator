#include "ScCore.h"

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

void ScEngine::reset(bool invokeEnterHooks) {
    queue_.clear();
    scMaskZero(requests_);
    rrCursor_ = 0;
    for (size_t i = 0; i < numPlants_; ++i) plants_[i].reset(invokeEnterHooks);
    for (size_t i = 0; i < numSupervisors_; ++i) supervisors_[i].reset(invokeEnterHooks);
    plantCacheDirty_ = true;
    supCacheDirty_ = true;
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
    scMaskAnd(out, plantEnabled(), supervisorEnabled());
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

bool ScEngine::selectControllable(ScEventId& eventId) {
    if (scMaskIsZero(requests_)) return false;
    ScEventMask candidates;
    computeEnabledEvents(candidates);
    scMaskAnd(candidates, candidates, requests_);

    const bool roundRobin = config_.controllablePolicy == ScPriorityPolicy::RoundRobin;
    if (!roundRobin && config_.controllablePriorityOrder) {
        if (scMaskIsZero(candidates)) return false;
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

static void applyToGroup(ScAutomaton* machines, size_t count, ScEventId eventId, bool& dirty) {
    for (size_t i = 0; i < count; ++i) {
        const ScStateId before = machines[i].currentState();
        machines[i].applyEvent(eventId);
        if (machines[i].currentState() != before) dirty = true;
    }
}

void ScEngine::execute(ScEventId eventId, uint32_t nowMs) {
    applyToGroup(supervisors_, numSupervisors_, eventId, supCacheDirty_);
    applyToGroup(plants_, numPlants_, eventId, plantCacheDirty_);
    if (config_.onEventExecuted) config_.onEventExecuted(eventId, nowMs);
}

uint8_t ScEngine::step(uint32_t nowMs) {
    // Zero removes the configured limit, up to the representable return count.
    const uint8_t limit = config_.maxTransitionsPerCycle ? config_.maxTransitionsPerCycle : UINT8_MAX;
    uint8_t fired = 0;
    while (fired < limit) {
        ScEventId eventId;
        if (queue_.pop(eventId)) {
            // Physical occurrences cannot be vetoed by a supervisor. Recheck
            // against the current plant state after every preceding transition.
            if (!scMaskGetBit(uncontrollableMask_, eventId) || !scMaskGetBit(plantEnabled(), eventId)) continue;
        } else {
            if (!selectControllable(eventId)) break;
            clearControllableRequest(eventId);
        }
        execute(eventId, nowMs);
        ++fired;
    }
    for (size_t i = 0; i < numPlants_; ++i) plants_[i].runLoop();
    return fired;
}
