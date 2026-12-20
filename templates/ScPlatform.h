#pragma once

#include <stdint.h>

// The core .cpp files can be compiled before any Arduino header is included.
#if defined(ESP_PLATFORM) || defined(ESP32) || defined(SC_TARGET_ESP32) || \
    defined(SC_TARGET_ESP32_CLASSIC) || defined(SC_TARGET_ESP32_S2) || defined(SC_TARGET_ESP32_S3) || \
    defined(SC_TARGET_ESP32_C3) || defined(SC_TARGET_ESP32_C6) || defined(SC_TARGET_ESP32_H2)
#if defined(__has_include)
#if __has_include(<sdkconfig.h>)
#include <sdkconfig.h>
#define SC_HAS_SDKCONFIG 1
#endif
#elif defined(ESP_PLATFORM)
#include <sdkconfig.h>
#endif
#endif
#ifndef SC_HAS_SDKCONFIG
#if defined(ESP_PLATFORM)
#define SC_HAS_SDKCONFIG 1
#else
#define SC_HAS_SDKCONFIG 0
#endif
#endif

#if defined(__AVR__) || defined(SC_TARGET_AVR)
#define SC_PLATFORM_AVR 1
#else
#define SC_PLATFORM_AVR 0
#endif

#if defined(ESP8266) || defined(SC_TARGET_ESP8266)
#define SC_PLATFORM_ESP8266 1
#else
#define SC_PLATFORM_ESP8266 0
#endif

#if defined(CONFIG_IDF_TARGET_ESP32S2) || defined(SC_TARGET_ESP32_S2)
#define SC_PLATFORM_ESP32_S2 1
#else
#define SC_PLATFORM_ESP32_S2 0
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3) || defined(SC_TARGET_ESP32_S3)
#define SC_PLATFORM_ESP32_S3 1
#else
#define SC_PLATFORM_ESP32_S3 0
#endif
#if defined(CONFIG_IDF_TARGET_ESP32C3) || defined(SC_TARGET_ESP32_C3)
#define SC_PLATFORM_ESP32_C3 1
#else
#define SC_PLATFORM_ESP32_C3 0
#endif
#if defined(CONFIG_IDF_TARGET_ESP32C6) || defined(SC_TARGET_ESP32_C6)
#define SC_PLATFORM_ESP32_C6 1
#else
#define SC_PLATFORM_ESP32_C6 0
#endif
#if defined(CONFIG_IDF_TARGET_ESP32H2) || defined(SC_TARGET_ESP32_H2)
#define SC_PLATFORM_ESP32_H2 1
#else
#define SC_PLATFORM_ESP32_H2 0
#endif

#if defined(ESP32) || defined(ESP_PLATFORM) || defined(SC_TARGET_ESP32) || defined(SC_TARGET_ESP32_CLASSIC) || \
    SC_PLATFORM_ESP32_S2 || SC_PLATFORM_ESP32_S3 || SC_PLATFORM_ESP32_C3 || \
    SC_PLATFORM_ESP32_C6 || SC_PLATFORM_ESP32_H2
#define SC_PLATFORM_ESP32 1
#else
#define SC_PLATFORM_ESP32 0
#endif
#if SC_PLATFORM_ESP32 && !SC_PLATFORM_ESP32_S2 && !SC_PLATFORM_ESP32_S3 && \
    !SC_PLATFORM_ESP32_C3 && !SC_PLATFORM_ESP32_C6 && !SC_PLATFORM_ESP32_H2
#define SC_PLATFORM_ESP32_CLASSIC 1
#else
#define SC_PLATFORM_ESP32_CLASSIC 0
#endif

#if !SC_PLATFORM_AVR && !SC_PLATFORM_ESP8266 && !SC_PLATFORM_ESP32 && \
    (defined(ARDUINO) || defined(SC_TARGET_ARDUINO_GENERIC))
#define SC_PLATFORM_ARDUINO_GENERIC 1
#else
#define SC_PLATFORM_ARDUINO_GENERIC 0
#endif
#if !SC_PLATFORM_AVR && !SC_PLATFORM_ESP8266 && !SC_PLATFORM_ESP32 && !SC_PLATFORM_ARDUINO_GENERIC
#define SC_PLATFORM_HOST 1
#else
#define SC_PLATFORM_HOST 0
#endif

#ifndef SC_ARCH_32BIT
#if !SC_PLATFORM_AVR && (!SC_PLATFORM_HOST || UINTPTR_MAX > 0xFFFFU)
#define SC_ARCH_32BIT 1
#else
#define SC_ARCH_32BIT 0
#endif
#endif
#ifndef SC_HAS_PROGMEM
#if SC_PLATFORM_AVR || SC_PLATFORM_ESP8266
#define SC_HAS_PROGMEM 1
#else
#define SC_HAS_PROGMEM 0
#endif
#endif
#ifndef SC_HAS_FREERTOS
#define SC_HAS_FREERTOS SC_PLATFORM_ESP32
#endif
#ifndef SC_IS_RISCV
#if SC_PLATFORM_ESP32_C3 || SC_PLATFORM_ESP32_C6 || SC_PLATFORM_ESP32_H2 || defined(__riscv)
#define SC_IS_RISCV 1
#else
#define SC_IS_RISCV 0
#endif
#endif
#ifndef SC_CPU_CORES
#if !SC_PLATFORM_ESP32 || SC_PLATFORM_ESP32_S2 || SC_PLATFORM_ESP32_C3 || \
    SC_PLATFORM_ESP32_C6 || SC_PLATFORM_ESP32_H2 || defined(CONFIG_FREERTOS_UNICORE) || \
    (defined(portNUM_PROCESSORS) && portNUM_PROCESSORS == 1)
#define SC_CPU_CORES 1
#else
#define SC_CPU_CORES 2
#endif
#endif

#ifndef SC_HAS_WIFI
#if SC_PLATFORM_ESP8266 || (SC_PLATFORM_ESP32 && !SC_PLATFORM_ESP32_H2 && \
    ((defined(CONFIG_ESP_WIFI_ENABLED) && CONFIG_ESP_WIFI_ENABLED) || \
     (!SC_HAS_SDKCONFIG && !defined(CONFIG_ESP_WIFI_ENABLED))))
#define SC_HAS_WIFI 1
#else
#define SC_HAS_WIFI 0
#endif
#endif
#ifndef SC_HAS_BLE
#if SC_PLATFORM_ESP32 && !SC_PLATFORM_ESP32_S2 && \
    ((defined(CONFIG_BT_ENABLED) && CONFIG_BT_ENABLED) || (!SC_HAS_SDKCONFIG && !defined(CONFIG_BT_ENABLED)))
#define SC_HAS_BLE 1
#else
#define SC_HAS_BLE 0
#endif
#endif
#ifndef SC_HAS_ESPNOW
#if (SC_PLATFORM_ESP8266 || SC_PLATFORM_ESP32) && SC_HAS_WIFI
#define SC_HAS_ESPNOW 1
#else
#define SC_HAS_ESPNOW 0
#endif
#endif
#ifndef SC_HAS_USB_CDC
#if defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT
#define SC_HAS_USB_CDC 1
#else
#define SC_HAS_USB_CDC 0
#endif
#endif
#ifndef SC_HAS_PSRAM
#if defined(BOARD_HAS_PSRAM) || defined(CONFIG_SPIRAM)
#define SC_HAS_PSRAM 1
#else
#define SC_HAS_PSRAM 0
#endif
#endif

#if SC_IS_RISCV
#define SC_PORT_YIELD_FROM_ISR(woken) do { if (woken) portYIELD_FROM_ISR(woken); } while (0)
#else
#define SC_PORT_YIELD_FROM_ISR(woken) do { if (woken) portYIELD_FROM_ISR(); } while (0)
#endif

#if SC_HAS_PROGMEM
#if SC_PLATFORM_AVR
#include <avr/pgmspace.h>
#elif SC_PLATFORM_ESP8266
#include <pgmspace.h>
#endif
#define SC_PROGMEM PROGMEM
#define SC_READ_BYTE(addr) pgm_read_byte(addr)
#define SC_READ_WORD(addr) pgm_read_word(addr)
#define SC_READ_DWORD(addr) pgm_read_dword(addr)
#else
#define SC_PROGMEM
#define SC_READ_BYTE(addr) (*(const uint8_t*)(addr))
#define SC_READ_WORD(addr) (*(const uint16_t*)(addr))
#define SC_READ_DWORD(addr) (*(const uint32_t*)(addr))
#endif

namespace sc_detail {
template <typename T>
inline T readTable(const T* entry) {
    static_assert(sizeof(T) == 1 || sizeof(T) == 2, "expected a byte or word table");
    return sizeof(T) == 1 ? SC_READ_BYTE(entry) : SC_READ_WORD(entry);
}
} // namespace sc_detail

#if SC_PLATFORM_ESP32 || SC_PLATFORM_ESP8266
#define SC_IRAM_ATTR IRAM_ATTR
#else
#define SC_IRAM_ATTR
#endif
