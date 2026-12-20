#include "ScCore.h"
#include "EdgeDetector.h"
#include <chrono>
#include <cstdio>

static const uint8_t alpha0[SC_EVENT_BYTES] SC_PROGMEM = {0x07, 0x00, 0x00, 0x00};
static const uint8_t en0[2 * SC_EVENT_BYTES] SC_PROGMEM = {0x03,0,0,0, 0x06,0,0,0};
// Event 1 is an uncontrollable self-loop in both rows.
static const ScTransitionOffset off0[3] SC_PROGMEM = {0, 2, 4};
static const ScEventId ev0[4] SC_PROGMEM = {0, 1, 1, 2};
static const ScStateId tgt0[4] SC_PROGMEM = {1, 0, 1, 0};

int main() {
    printf("FOOTPRINT (SC_NUM_EVENTS=%u, SC_ARCH_32BIT=%u):\n",
           (unsigned)SC_NUM_EVENTS, (unsigned)SC_ARCH_32BIT);
    printf("  sizeof(ScEventMask)    = %zu\n", sizeof(ScEventMask));
    printf("  sizeof(ScEventQueue)   = %zu\n", sizeof(ScEventQueue));
    printf("  sizeof(ScInputChannel) = %zu\n", sizeof(ScInputChannel));
    printf("  sizeof(ScAutomatonDesc)= %zu\n", sizeof(ScAutomatonDesc));
    printf("  sizeof(ScAutomaton)    = %zu\n", sizeof(ScAutomaton));
    printf("  sizeof(ScEngineConfig) = %zu\n", sizeof(ScEngineConfig));
    printf("  sizeof(ScEngine)       = %zu\n", sizeof(ScEngine));

    ScAutomatonDesc d0{2, 0, alpha0, en0, nullptr, nullptr, nullptr, nullptr, off0, ev0, tgt0};
    ScAutomaton plants[4] = {ScAutomaton(&d0), ScAutomaton(&d0), ScAutomaton(&d0), ScAutomaton(&d0)};
    ScAutomaton sups[4]   = {ScAutomaton(&d0), ScAutomaton(&d0), ScAutomaton(&d0), ScAutomaton(&d0)};
    ScEventMask ctrl{}, unctrl{};
    scMaskSetBit(ctrl, 0); scMaskSetBit(ctrl, 2);
    scMaskSetBit(unctrl, 1);
    ScEngineConfig cfg{ScPriorityPolicy::RoundRobin, 1, nullptr, 0, nullptr};
    ScEngine engine(plants, 4, sups, 4, ctrl, unctrl, cfg);
    engine.reset(false);

    const int N = 200000;
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < N; ++i) {
        engine.requestControllable((i & 1) ? 2 : 0);
        engine.step((uint32_t)i);
    }
    auto t1 = std::chrono::steady_clock::now();
    double nsActive = std::chrono::duration<double, std::nano>(t1 - t0).count() / N;

    auto t2 = std::chrono::steady_clock::now();
    for (int i = 0; i < N; ++i) {
        engine.step((uint32_t)i);
    }
    auto t3 = std::chrono::steady_clock::now();
    double nsIdle = std::chrono::duration<double, std::nano>(t3 - t2).count() / N;

    printf("  step() active (4P+4S, 32ev, CSR): %.1f ns/step\n", nsActive);
    printf("  step() idle   (4P+4S, 32ev, CSR): %.1f ns/step\n", nsIdle);
    return 0;
}
