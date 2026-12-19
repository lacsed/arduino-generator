#pragma once

#include "../ArduinoCommon.h"
#include <esp_attr.h>
#include <string>

struct MockSerial {
    std::string output;
    void begin(unsigned long) { output.clear(); }
    size_t write(const uint8_t* data, size_t length) {
        output.append(reinterpret_cast<const char*>(data), length);
        return length;
    }
};

inline MockSerial Serial;
