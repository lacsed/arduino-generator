#pragma once

#include "EventBitset.h"

typedef ScStateId (*ScTransitionFn)(ScStateId state, ScEventId eventId);
typedef void (*ScStateHookFn)(ScStateId state);

// Descriptors live in RAM; both byte tables live in program memory on AVR.
struct ScAutomatonDesc {
    ScStateId numStates;
    ScStateId initialState;
    const uint8_t* alphabetMask;
    const uint8_t* enabledByState;
    ScTransitionFn transitionFn;
    ScStateHookFn onEnterState;
    ScStateHookFn onExitState;
    ScStateHookFn onStateLoop;
};

class ScAutomaton {
public:
    ScAutomaton();
    explicit ScAutomaton(const ScAutomatonDesc* desc);
    void attach(const ScAutomatonDesc* desc);
    void reset(bool invokeEnterHook = true);
    ScStateId currentState() const { return state_; }
    void getAlphabet(ScEventMask& out) const;
    void getEnabledEvents(ScEventMask& out) const;
    bool applyEvent(ScEventId eventId);
    void runLoop();

private:
    const ScAutomatonDesc* desc_ = nullptr;
    ScStateId state_ = 0;
};
