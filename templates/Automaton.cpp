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

bool ScAutomaton::applyEvent(ScEventId eventId) {
    if (!desc_ || !desc_->transitionFn || !desc_->alphabetMask) return false;
    // Read only the relevant flash byte, not a whole mask per component.
    const size_t index = eventId;
    const size_t count = SC_NUM_EVENTS;
    if (index >= count) return false;
    const uint8_t bits = SC_READ_BYTE(desc_->alphabetMask + (index >> 3));
    if (!(bits & (1U << (index & 7U)))) return false;

    const ScStateId next = desc_->transitionFn(state_, eventId);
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
