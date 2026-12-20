#include "Automaton.h"

ScAutomaton::ScAutomaton() = default;

ScAutomaton::ScAutomaton(const ScAutomatonDesc* desc) {
    attach(desc);
}

void ScAutomaton::attach(const ScAutomatonDesc* desc) {
    desc_ = desc && desc->initialState < desc->numStates ? desc : nullptr;
    reset(false);
}

void ScAutomaton::reset(bool callEnter) {
    state_ = desc_ ? desc_->initialState : 0;
    if (callEnter) invokeEnterHook(state_);
}

void ScAutomaton::getAlphabet(ScEventMask& out) const {
    if (desc_ && desc_->alphabetMask) scMaskFromProgmem(out, desc_->alphabetMask);
    else scMaskZero(out);
}

namespace {
template <typename T>
inline T readTable(const T* entry) {
    return sizeof(T) == 1 ? SC_READ_BYTE(entry) : SC_READ_WORD(entry);
}

inline const uint8_t* enabledRow(const ScAutomatonDesc& desc, ScStateId state) {
    const ScStateId row = desc.enabledRowIndex ? readTable(desc.enabledRowIndex + state) : state;
    return desc.enabledByState + static_cast<uint32_t>(row) * SC_EVENT_BYTES;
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

void ScAutomaton::getEnabledEvents(ScEventMask& out) const {
    if (desc_ && desc_->enabledByState) {
        scMaskFromProgmem(out, enabledRow(*desc_, state_));
        return;
    }

    scMaskZero(out);
    if (desc_ && desc_->csrOffsets && desc_->csrEvents) {
        ScTransitionOffset start = readTable(desc_->csrOffsets + state_);
        const ScTransitionOffset end = readTable(desc_->csrOffsets + state_ + 1);
        for (; start < end; ++start) scMaskSetBit(out, readTable(desc_->csrEvents + start));
    }
}

ScApplyResult ScAutomaton::tryResolveEvent(ScEventId eventId, ScStateId& nextState) const {
    nextState = state_;
    if (!desc_ || !desc_->alphabetMask) return ScApplyResult::NotInAlphabet;
    // Read only the relevant flash byte, not a whole mask per component.
    const size_t index = eventId;
    const size_t count = SC_NUM_EVENTS;
    if (index >= count) return ScApplyResult::NotInAlphabet;
    const uint8_t bits = SC_READ_BYTE(desc_->alphabetMask + (index >> 3));
    const uint8_t bit = 1U << (index & 7U);
    if (!(bits & bit)) return ScApplyResult::NotInAlphabet;

    ScStateId next;
    if (desc_->transitionFn) {
        // Legacy transition functions may return the current state for disabled events.
        if (desc_->enabledByState && !(SC_READ_BYTE(enabledRow(*desc_, state_) + (index >> 3)) & bit))
            return ScApplyResult::MissingTransition;
        next = desc_->transitionFn(state_, eventId);
    } else if (!lookupTransition(*desc_, state_, eventId, next)) {
        return ScApplyResult::MissingTransition;
    }
    if (next >= desc_->numStates) return ScApplyResult::MissingTransition;
    nextState = next;
    return ScApplyResult::Applied;
}

void ScAutomaton::commitState(ScStateId nextState) {
    if (desc_ && nextState < desc_->numStates) state_ = nextState;
}

void ScAutomaton::commitState(ScStateId nextState, bool& changed, ScStateId& previous) {
    previous = state_;
    commitState(nextState);
    changed = state_ != previous;
}

void ScAutomaton::invokeExitHook(ScStateId previous) {
    if (desc_ && desc_->onExitState) desc_->onExitState(previous);
}

void ScAutomaton::invokeEnterHook(ScStateId current) {
    if (desc_ && desc_->onEnterState) desc_->onEnterState(current);
}

bool ScAutomaton::applyEvent(ScEventId eventId) {
    ScStateId next, previous;
    if (tryResolveEvent(eventId, next) != ScApplyResult::Applied) return false;
    bool changed;
    commitState(next, changed, previous);
    if (changed) {
        invokeExitHook(previous);
        invokeEnterHook(next);
    }
    return true;
}

void ScAutomaton::runLoop() {
    if (desc_ && desc_->onStateLoop) desc_->onStateLoop(state_);
}
