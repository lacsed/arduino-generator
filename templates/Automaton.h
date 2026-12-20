#pragma once

#include "EventBitset.h"

typedef ScStateId (*ScTransitionFn)(ScStateId state, ScEventId eventId);
typedef void (*ScStateHookFn)(ScStateId state);

enum class ScApplyResult : uint8_t { NotInAlphabet = 0, Applied = 1, MissingTransition = 2 };

#if defined(SC_MAX_TRANSITIONS) && SC_MAX_TRANSITIONS <= 255U
typedef uint8_t ScTransitionOffset;
#else
typedef uint16_t ScTransitionOffset;
#endif

// Keep the original eight arguments in order. All tables may live in flash.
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
    const ScTransitionOffset* csrOffsets;
    const ScEventId* csrEvents;
    const ScStateId* csrTargets;
    // Optional state-to-row mapping for deduplicated enabledByState masks.
    const ScStateId* enabledRowIndex;

    constexpr ScAutomatonDesc(ScStateId count, ScStateId initial, const uint8_t* alphabet,
                              const uint8_t* enabled, ScTransitionFn transition,
                              ScStateHookFn enter, ScStateHookFn exit, ScStateHookFn loop,
                              const ScTransitionOffset* offsets = nullptr,
                              const ScEventId* events = nullptr, const ScStateId* targets = nullptr,
                              const ScStateId* rowIndex = nullptr)
        : numStates(count), initialState(initial), alphabetMask(alphabet), enabledByState(enabled),
          transitionFn(transition), onEnterState(enter), onExitState(exit), onStateLoop(loop),
          csrOffsets(offsets), csrEvents(events), csrTargets(targets), enabledRowIndex(rowIndex) {}
};

class ScAutomaton {
public:
    ScAutomaton();
    explicit ScAutomaton(const ScAutomatonDesc* desc);
    void attach(const ScAutomatonDesc* desc);
    void reset(bool callEnter = true, uint32_t nowMs = 0);
    ScStateId currentState() const { return state_; }
    uint32_t stateEnteredAtMs() const { return stateEnteredAtMs_; }
    void getAlphabet(ScEventMask& out) const;
    void getEnabledEvents(ScEventMask& out) const;
    ScApplyResult tryResolveEvent(ScEventId eventId, ScStateId& nextState) const;
    ScApplyResult resolveEvent(ScEventId eventId, ScStateId& nextState) const {
        return tryResolveEvent(eventId, nextState);
    }
    void commitState(ScStateId nextState, uint32_t nowMs = 0);
    void commitState(ScStateId nextState, bool& changed, ScStateId& previous, uint32_t nowMs = 0);
    void invokeExitHook(ScStateId previous);
    void invokeEnterHook(ScStateId current);
    bool applyEvent(ScEventId eventId, uint32_t nowMs = 0);
    void runLoop();

private:
    friend class ScEngine;
    const ScAutomatonDesc* desc_ = nullptr;
    uint32_t stateEnteredAtMs_ = 0;
    ScStateId state_ = 0;
    // Holds the target during resolution, then the old state during notification.
    ScStateId pendingState_ = 0;
    bool pendingTransition_ = false;
};
