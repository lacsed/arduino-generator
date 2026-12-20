#pragma once

#include "ScConfig.h"
#include <limits.h>
#include <stddef.h>

class IScTransport {
public:
    virtual ~IScTransport() = default;
    // Send or copy the complete payload before returning.
    virtual bool send(const uint8_t* data, size_t length) = 0;
};

#ifdef SC_ENABLE_TELEMETRY_SERIAL
template <typename SerialPort>
class ScSerialTransport : public IScTransport {
public:
    explicit ScSerialTransport(SerialPort& port) : port_(port) {}
    bool send(const uint8_t* data, size_t length) override {
        return port_.write(data, length) == length;
    }
private:
    SerialPort& port_;
};
#endif

#ifdef SC_ENABLE_TELEMETRY_MQTT
#if !SC_HAS_WIFI
#error "MQTT telemetry requires Wi-Fi support (not available on this target)"
#endif
// Accepts a connected PubSubClient-compatible client and a persistent topic.
template <typename Client>
class ScMqttTransport : public IScTransport {
public:
    ScMqttTransport(Client& client, const char* topic) : client_(client), topic_(topic) {}
    bool send(const uint8_t* data, size_t length) override {
        return client_.publish(topic_, data, length);
    }
private:
    Client& client_;
    const char* topic_;
};
#endif

#ifdef SC_ENABLE_TELEMETRY_BLE
#if !SC_HAS_BLE
#error "BLE telemetry requires Bluetooth LE support (not available on this target)"
#endif
template <typename Characteristic>
class ScBleTransport : public IScTransport {
public:
    explicit ScBleTransport(Characteristic& characteristic) : characteristic_(characteristic) {}
    bool send(const uint8_t* data, size_t length) override {
        // Older ESP32 BLE versions take a mutable pointer but copy the value.
        characteristic_.setValue(const_cast<uint8_t*>(data), length);
        characteristic_.notify();
        return true;
    }
private:
    Characteristic& characteristic_;
};
#endif

#ifdef SC_ENABLE_TELEMETRY_ESPNOW
#if !SC_HAS_ESPNOW
#error "ESP-NOW telemetry requires Wi-Fi/ESP-NOW support (not available on this target)"
#endif
// Pass esp_now_send and the address of an already registered peer.
class ScEspNowTransport : public IScTransport {
public:
#if SC_PLATFORM_ESP8266
    typedef int (*SendFn)(uint8_t*, uint8_t*, int);
#else
    typedef int (*SendFn)(const uint8_t*, const uint8_t*, size_t);
#endif
    ScEspNowTransport(SendFn sendFn, const uint8_t* peer) : sendFn_(sendFn), peer_(peer) {}
    bool send(const uint8_t* data, size_t length) override {
#if SC_PLATFORM_ESP8266
        // The legacy SDK takes mutable pointers but only reads the frame.
        return sendFn_ && length <= INT_MAX &&
               sendFn_(const_cast<uint8_t*>(peer_), const_cast<uint8_t*>(data), static_cast<int>(length)) == 0;
#else
        return sendFn_ && sendFn_(peer_, data, length) == 0;
#endif
    }
private:
    SendFn sendFn_;
    const uint8_t* peer_;
};
#endif
