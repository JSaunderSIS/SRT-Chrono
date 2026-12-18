#pragma once
#include "Config.h"
#include "GpsFix.h"

class NimBLEServer;
class NimBLECharacteristic;

// BLE server using the RaceChrono DIY protocol (service 0x1FF8)
// 0x0003 - GPS main (20 bytes), 0x0004 - GPS time (3 bytes)
class RaceChronoBle {
    public:
        bool begin(const char* deviceName);
        void stop();

        // Send an epoch to the client (invalid epochs are ignored)
        void publish(const GpsFix& fix);

        bool connected() const { return connected_; }
        uint32_t sentCount() const { return sent_; }
        uint32_t failedCount() const { return failed_; }
        void resetStats() { sent_ = failed_ = 0; }
        uint32_t connectedForMs() const {
            return connected_ ? millis() - connectedSinceMs_ : 0;
        } // How long the current connection has lasted (0 if there is none)

        // Called from BLE callbacks
        void setConnected(bool c) {
            if (c && !connected_) connectedSinceMs_ = millis();
            connected_ = c;
        }

    private:
        NimBLEServer*         server_           = nullptr;
        NimBLECharacteristic* gpsChar_          = nullptr;
        NimBLECharacteristic* timeChar_         = nullptr;

        volatile bool         connected_        = false;
        volatile uint32_t     connectedSinceMs_ = 0;

        uint8_t               syncBits_         = 0;
        uint32_t              lastHourKey_      = 0xFFFFFFFF;
        uint32_t              lastTimeNotifyMs_ = 0;

        uint32_t              sent_ = 0, failed_ = 0;
};
