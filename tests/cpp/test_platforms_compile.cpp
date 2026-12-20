#include "ScConfig.h"
#include "ScHal.h"
#include "ScCore.h"
#include "ScTelemetry.h"
#if SC_PLATFORM_ESP32 && defined(SC_ENABLE_ESP32_FREERTOS)
#include "ScEsp32Runner.h"
#endif
#include <cassert>

#if defined(TEST_EXPECT_AVR)
static_assert(SC_PLATFORM_AVR == 1);
static_assert(SC_PLATFORM_HOST == 0);
static_assert(SC_ARCH_32BIT == 0);
static_assert(SC_HAS_PROGMEM == 1);
static_assert(SC_HAS_FREERTOS == 0);
static_assert(SC_CPU_CORES == 1);
static_assert(SC_HAS_WIFI == 0);
static_assert(SC_HAS_BLE == 0);
static_assert(SC_HAS_ESPNOW == 0);
#elif defined(TEST_EXPECT_ESP8266)
static_assert(SC_PLATFORM_ESP8266 == 1);
static_assert(SC_PLATFORM_HOST == 0);
static_assert(SC_ARCH_32BIT == 1);
static_assert(SC_HAS_PROGMEM == 1);
static_assert(SC_HAS_FREERTOS == 0);
static_assert(SC_CPU_CORES == 1);
static_assert(SC_HAS_WIFI == 1);
static_assert(SC_HAS_BLE == 0);
static_assert(SC_HAS_ESPNOW == 1);
#elif defined(TEST_EXPECT_ESP32_CLASSIC)
static_assert(SC_PLATFORM_ESP32 == 1 && SC_PLATFORM_ESP32_CLASSIC == 1);
static_assert(SC_ARCH_32BIT == 1);
static_assert(SC_HAS_PROGMEM == 0);
static_assert(SC_HAS_FREERTOS == 1);
static_assert(SC_IS_RISCV == 0);
static_assert(SC_CPU_CORES == 2);
static_assert(SC_HAS_WIFI == 1);
static_assert(SC_HAS_BLE == 1);
static_assert(SC_HAS_ESPNOW == 1);
#elif defined(TEST_EXPECT_ESP32_S2)
static_assert(SC_PLATFORM_ESP32 == 1 && SC_PLATFORM_ESP32_S2 == 1);
static_assert(SC_CPU_CORES == 1);
static_assert(SC_IS_RISCV == 0);
static_assert(SC_HAS_WIFI == 1);
static_assert(SC_HAS_BLE == 0);
static_assert(SC_HAS_ESPNOW == 1);
#elif defined(TEST_EXPECT_ESP32_S3)
static_assert(SC_PLATFORM_ESP32 == 1 && SC_PLATFORM_ESP32_S3 == 1);
static_assert(SC_CPU_CORES == 2);
static_assert(SC_IS_RISCV == 0);
static_assert(SC_HAS_WIFI == 1);
static_assert(SC_HAS_BLE == 1);
static_assert(SC_HAS_ESPNOW == 1);
#elif defined(TEST_EXPECT_ESP32_C3)
static_assert(SC_PLATFORM_ESP32 == 1 && SC_PLATFORM_ESP32_C3 == 1);
static_assert(SC_CPU_CORES == 1);
static_assert(SC_IS_RISCV == 1);
static_assert(SC_HAS_WIFI == 1);
static_assert(SC_HAS_BLE == 1);
static_assert(SC_HAS_ESPNOW == 1);
#elif defined(TEST_EXPECT_ESP32_C6)
static_assert(SC_PLATFORM_ESP32 == 1 && SC_PLATFORM_ESP32_C6 == 1);
static_assert(SC_CPU_CORES == 1);
static_assert(SC_IS_RISCV == 1);
static_assert(SC_HAS_WIFI == 1);
static_assert(SC_HAS_BLE == 1);
static_assert(SC_HAS_ESPNOW == 1);
#elif defined(TEST_EXPECT_ESP32_H2)
static_assert(SC_PLATFORM_ESP32 == 1 && SC_PLATFORM_ESP32_H2 == 1);
static_assert(SC_CPU_CORES == 1);
static_assert(SC_IS_RISCV == 1);
static_assert(SC_HAS_WIFI == 0);
static_assert(SC_HAS_BLE == 1);
static_assert(SC_HAS_ESPNOW == 0);
#elif defined(TEST_EXPECT_GENERIC)
static_assert(SC_PLATFORM_ARDUINO_GENERIC == 1);
static_assert(SC_PLATFORM_HOST == 0);
static_assert(SC_ARCH_32BIT == 1);
static_assert(SC_HAS_PROGMEM == 0);
static_assert(SC_HAS_FREERTOS == 0);
static_assert(SC_CPU_CORES == 1);
#endif

static const uint8_t alpha[SC_EVENT_BYTES] SC_PROGMEM = {0x03};
static const uint8_t enabled[2 * SC_EVENT_BYTES] SC_PROGMEM = {0x01, 0x02};
static const ScTransitionOffset offsets[3] SC_PROGMEM = {0, 1, 2};
static const ScEventId events[2] SC_PROGMEM = {0, 1};
static const ScStateId targets[2] SC_PROGMEM = {1, 0};

int main() {
    scHalInit();
    scHalCriticalEnter();
    scHalCriticalExit();
    scHalWatchdogReset();
    scHalDelayMs(1);

    ScAutomatonDesc desc{2, 0, alpha, enabled, nullptr, nullptr, nullptr, nullptr, offsets, events, targets};
    ScAutomaton plant(&desc);
    ScEventMask ctrl{}, unctrl{};
    scMaskSetBit(ctrl, 0);
    scMaskSetBit(unctrl, 1);
    ScEngineConfig cfg{ScPriorityPolicy::RoundRobin, 1, nullptr, 0, nullptr};
    ScEngine engine(&plant, 1, nullptr, 0, ctrl, unctrl, cfg);
    engine.reset(false);
    assert(engine.requestControllable(0));
    assert(engine.step(scHalMillis()) == 1);
    assert(plant.currentState() == 1);
    assert(engine.enqueueUncontrollable(1));
    assert(engine.step(scHalMillis()) == 1);
    assert(plant.currentState() == 0);
#if SC_PLATFORM_ESP32 && defined(SC_ENABLE_ESP32_FREERTOS)
    ScEsp32RunnerConfig rcfg;
    rcfg.coreId = 1; // Must clamp safely to 0 on single-core S2/C3/C6/H2
    assert(ScEsp32Runner::start(&engine, nullptr, rcfg));
    assert(scPushEventFromIsr(1));
#endif
    return 0;
}
