#include "Automaton.h"

ScAutomaton::ScAutomaton() = default;

ScAutomaton::ScAutomaton(const ScAutomatonDesc* desc) {
    attach(desc);
}

void ScAutomaton::attach(const ScAutomatonDesc* desc) {
    desc_ = desc && desc->initialState < desc->numStates ? desc : nullptr;
    reset(false);
}

void ScAutomaton::reset(bool invokeEnterHook) {
    state_ = desc_ ? desc_->initialState : 0;
    if (invokeEnterHook && desc_ && desc_->onEnterState) desc_->onEnterState(state_);
}

void ScAutomaton::getAlphabet(ScEventMask& out) const {
    if (desc_ && desc_->alphabetMask) scMaskFromProgmem(out, desc_->alphabetMask);
    else scMaskZero(out);
}

void ScAutomaton::getEnabledEvents(ScEventMask& out) const {
    if (desc_ && desc_->enabledByState) {
        scMaskFromProgmem(out, desc_->enabledByState + static_cast<size_t>(state_) * SC_EVENT_BYTES);
    } else {
        scMaskZero(out);
    }
}

namespace {
template <typename T>
inline T readTable(const T* entry) {
    return sizeof(T) == 1 ? SC_READ_BYTE(entry) : SC_READ_WORD(entry);
}

bool lookupTransition(const ScAutomatonDesc& desc, ScStateId state, ScEventId eventId,
                      ScStateId& next) {
    if (!desc.csrOffsets || !desc.csrEvents || !desc.csrTargets) return false;
    ScTransitionOffset start = readTable(desc.csrOffsets + state);
    ScTransitionOffset end = readTable(desc.csrOffsets + state + 1);
    if (start >= end) return false;
    if (end - start <= 8) {
        for (; start < end; ++start) {
            if (readTable(desc.csrEvents + start) == eventId) {
                next = readTable(desc.csrTargets + start);
                return true;
            }
        }
    } else {
        while (start < end) {
            const ScTransitionOffset mid = start + (end - start) / 2;
            const ScEventId id = readTable(desc.csrEvents + mid);
            if (id == eventId) {
                next = readTable(desc.csrTargets + mid);
                return true;
            }
            if (id < eventId) start = mid + 1;
            else end = mid;
        }
    }
    return false;
}
} // namespace

bool ScAutomaton::applyEvent(ScEventId eventId) {
    if (!desc_ || !desc_->alphabetMask) return false;
    // Read only the relevant flash byte, not a whole mask per component.
    const size_t index = eventId;
    const size_t count = SC_NUM_EVENTS;
    if (index >= count) return false;
    const uint8_t bits = SC_READ_BYTE(desc_->alphabetMask + (index >> 3));
    if (!(bits & (1U << (index & 7U)))) return false;

    ScStateId next;
    if (desc_->transitionFn) next = desc_->transitionFn(state_, eventId);
    else if (!lookupTransition(*desc_, state_, eventId, next)) return false;
    if (next >= desc_->numStates) return false;
    if (next != state_) {
        if (desc_->onExitState) desc_->onExitState(state_);
        state_ = next;
        if (desc_->onEnterState) desc_->onEnterState(state_);
    }
    return true;
}

void ScAutomaton::runLoop() {
    if (desc_ && desc_->onStateLoop) desc_->onStateLoop(state_);
}
