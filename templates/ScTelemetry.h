#pragma once

#include "ScConfig.h"

struct ScTelemetryEvent {
    ScEventId eventId;
    uint32_t timestampMs;
    const char* eventName;
};

#if defined(SC_ENABLE_TELEMETRY) || defined(SC_ENABLE_TELEMETRY_SERIAL) || \
    defined(SC_ENABLE_TELEMETRY_MQTT) || defined(SC_ENABLE_TELEMETRY_BLE) || \
    defined(SC_ENABLE_TELEMETRY_ESPNOW)
// Validate the selected transports against the target's radio capabilities.
#include "ScTransport.h"
#include <stdio.h>

class ScTelemetry {
public:
    typedef const char* (*NameFn)(ScEventId);

    // Configure once before starting the engine. The transport is caller-owned.
    static void begin(IScTransport& transport, NameFn lookup = nullptr) {
        instance().transport_ = &transport;
        instance().lookup_ = lookup;
    }

    // Compatible with ScEngineConfig::onEventExecuted.
    static void onEvent(ScEventId eventId, uint32_t timestampMs) {
        NameFn lookup = instance().lookup_;
        publish({eventId, timestampMs, lookup ? lookup(eventId) : nullptr});
    }

    static bool publish(const ScTelemetryEvent& event) {
        IScTransport* transport = instance().transport_;
        if (!transport) return false;
        // One tab-separated record per event. Names must be single-line RAM strings.
        char line[96];
        const int length = snprintf(line, sizeof(line), "%lu\t%u\t%s\n",
                                    static_cast<unsigned long>(event.timestampMs),
                                    static_cast<unsigned>(event.eventId),
                                    event.eventName ? event.eventName : "");
        if (length < 0 || static_cast<size_t>(length) >= sizeof(line)) return false;
        return transport->send(reinterpret_cast<const uint8_t*>(line), static_cast<size_t>(length));
    }

private:
    static ScTelemetry& instance() {
        static ScTelemetry telemetry;
        return telemetry;
    }
    IScTransport* transport_ = nullptr;
    NameFn lookup_ = nullptr;
};
#endif
