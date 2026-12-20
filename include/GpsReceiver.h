#pragma once
#include <TinyGPSPlus.h>
#include <functional>
#include "Config.h"
#include "GpsFix.h"

// Receiving NMEA from u-blox: auto-detecting the baud rate, configuring the module via UBX,
// assembling a single GpsFix per epoch (based on the last sentence of the epoch - GGA).
class GpsReceiver {
    public:
        using EpochCallback = std::function<void(const GpsFix&)>;

        GpsReceiver(HardwareSerial& serial, int rxPin, int txPin);

        // Detects module's baud rate, switches to GPS_WORK_BAUD, configures the rate/messages
        // Returns false if the module did not respond (receiving is started anyway)
        bool begin();
        void stop();

        // Call it as often as possible (including when the menu is open).
        void update();

        // Called once per epoch (including when there is no fix — fix.valid == false)
        void onEpoch(EpochCallback cb) { callback_ = std::move(cb); }

        const GpsFix& fix() const { return fix_; }
        float rateHz() const { return rateHz_; }
        uint32_t validCount() const { return validCount_; }
        uint32_t invalidCount() const { return invalidCount_; }
        float maxSpeedKmh() const { return maxSpeedKmh_; }
        void resetStats() {
            validCount_ = invalidCount_ = 0;
            maxSpeedKmh_                = 0;
        }

    private:
        void openSerial(uint32_t baud);
        bool probe(uint32_t baud);
        void configureModule(bool saveToFlash);
        void handleEpoch();

        // UBX
        void sendUBX(uint8_t cls, uint8_t id, const uint8_t* payload, uint16_t len);
        void setPortBaud(uint32_t baud);
        void setNmeaRate(uint8_t nmeaId, uint8_t rate);
        void setMeasurementRate(uint16_t periodMs);
        void setAutomotiveModel();
        void saveConfig();

        HardwareSerial& serial_;
        int             rxPin_;
        int             txPin_;
        TinyGPSPlus     parser_;
        EpochCallback   callback_;

        GpsFix          fix_;
        uint32_t        lastEpochMs_     = 0;

        uint32_t        validCount_      = 0;
        uint32_t        invalidCount_    = 0;
        float           maxSpeedKmh_     = 0;

        float           rateHz_          = 0;
        uint32_t        rateCount_       = 0;
        uint32_t        rateWindowStart_ = 0;
};
