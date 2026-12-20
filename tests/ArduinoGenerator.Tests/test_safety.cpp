#include "UserHooks.h"
#include "ScHal.h"
#include <cassert>

static_assert(EXPECT_PLATFORM, "wrong sketch platform");

void setup();
void loop();

static ScSafeReason safeReason = SC_SAFE_NONE;
static unsigned safeCalls = 0;
static unsigned choices = 0;
static constexpr uint8_t sensorPin = 2;

void scUserSetup(ScEngine&) { scHalWriteDigital(sensorPin, true); }
bool userRead_SENSOR() { return scHalReadDigital(sensorPin); }
void scPollInputs(ScEngine&, uint32_t) {}
void userOnEnter_plant_0(ScStateId) {}
void userOnExit_plant_0(ScStateId) {}
void userOnLoop_plant_0(ScStateId) {}

void scUserOnSafeOutputs(ScSafeReason reason) {
    safeReason = reason;
    ++safeCalls;
}

ScEventId scUserChooseControllable(const ScEventMask& candidates, const ScEngine& engine, uint32_t nowMs) {
    assert(&engine == &scEngine);
    assert(scMaskGetBit(candidates, EVENT_DRIVE));
    assert(!scMaskGetBit(candidates, EVENT_SENSOR));
    ++choices;
    if (nowMs == 10) {
        assert(scMaskGetBit(candidates, EVENT_TURN));
        return EVENT_TURN;
    }
    assert(!scMaskGetBit(candidates, EVENT_TURN));
    if (nowMs == 20) return SC_INVALID_EVENT;
    assert(nowMs == 100);
    return EVENT_TURN; // Enabled, but not requested: must fall back to DRIVE.
}

static void checkActiveSensorAtBoot() {
    setup(); // scUserSetup raises the sensor before scModelInit samples it.
#if TEST_BOOT_FAULT
    assert(!scEngine.isArmed());
    assert(scEngine.lastSafeReason() == SC_SAFE_BOOT_UNSAFE);
    assert(safeCalls == 1 && safeReason == SC_SAFE_BOOT_UNSAFE);
    assert(scEngine.requestControllable(EVENT_DRIVE));
    assert(scEngine.step(0) == 0);
#else
    assert(scEngine.isArmed() && safeCalls == 0);
    const ScStateId initial = scEngine.plantState(0);
    scModelPollInputs(0); // No debounce delay or new edge needed.
    assert(scEngine.queueSize() == 1);
    assert(scEngine.step(0) == 1);
    assert(scEngine.plantState(0) != initial);
    loop();
    assert(scEngine.plantState(0) != initial && scEngine.queueSize() == 0);
#endif
}

int main() {
    checkActiveSensorAtBoot();
    scHalWriteDigital(sensorPin, false);
    scEngine.arm();
    safeCalls = 0;
    safeReason = SC_SAFE_NONE;
    scModelInit();
    assert(scEngine.isArmed() && safeCalls == 0);
    const ScStateId idle = scEngine.plantState(0);

    // TURN is a self-loop: DRIVE remains enabled, but its request must expire.
    assert(scEngine.requestControllable(EVENT_DRIVE));
    assert(scEngine.requestControllable(EVENT_TURN));
    assert(scEngine.step(10) == 1 && scEngine.plantState(0) == idle);
    assert(scEngine.step(11) == 0 && choices == 1);

    assert(scEngine.requestControllable(EVENT_DRIVE));
    assert(scEngine.step(20) == 0 && choices == 2);
    assert(scEngine.invalidPolicyPickCount() == 0);
    assert(scEngine.step(21) == 0 && choices == 2);

    assert(scEngine.requestControllable(EVENT_DRIVE));
    assert(scEngine.step(100) == 1 && choices == 3);
    assert(scEngine.invalidPolicyPickCount() == 1);
    assert(scEngine.plantState(0) != idle);

    // Measure from entering Moving, not from boot. The deadline exceeds 16 bits.
    const uint32_t deadline = 100 + (EXPECT_TIMEOUT_MS ? EXPECT_TIMEOUT_MS : 70000UL);
    assert(scEngine.step(deadline - 1) == 0);
    assert(!scEngine.isSupervisorFaulted() && safeCalls == 0);
    assert(scEngine.step(deadline) == 0);
#if EXPECT_TIMEOUT_MS
    assert(scEngine.isSupervisorFaulted());
    assert(scEngine.lastSafeReason() == SC_SAFE_STATE_TIMEOUT);
    assert(safeCalls == 1 && safeReason == SC_SAFE_STATE_TIMEOUT);
#else
    assert(!scEngine.isSupervisorFaulted() && safeCalls == 0);
#endif
}
