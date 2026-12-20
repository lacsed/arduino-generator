#pragma once

#include "EventBitset.h"

typedef ScStateId (*ScTransitionFn)(ScStateId state, ScEventId eventId);
typedef void (*ScStateHookFn)(ScStateId state);

#if defined(SC_MAX_TRANSITIONS) && SC_MAX_TRANSITIONS <= 255U
typedef uint8_t ScTransitionOffset;
#else
typedef uint16_t ScTransitionOffset;
#endif

// Keep the original eight aggregate fields in order. All tables may live in flash.
struct ScAutomatonDesc {
    ScStateId numStates;
    ScStateId initialState;
    const uint8_t* alphabetMask;
    const uint8_t* enabledByState;
    ScTransitionFn transitionFn;
    ScStateHookFn onEnterState;
    ScStateHookFn onExitState;
    ScStateHookFn onStateLoop;
    // numStates + 1 row offsets. Event IDs are sorted within each row.
    const ScTransitionOffset* csrOffsets = nullptr;
    const ScEventId* csrEvents = nullptr;
    const ScStateId* csrTargets = nullptr;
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
