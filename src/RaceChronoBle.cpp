#include "RaceChronoBle.h"
#include <NimBLEDevice.h>
#include <math.h>
#include <algorithm>

namespace {

constexpr uint16_t UUID_SERVICE  = 0x1FF8;
constexpr uint16_t UUID_GPS_MAIN = 0x0003;
constexpr uint16_t UUID_GPS_TIME = 0x0004;

// ---- big endian funcs ----
void putU16(uint8_t* p, uint16_t v) {
    p[0] = v >> 8;
    p[1] = v;
}
void putU24(uint8_t* p, uint32_t v) {
    p[0] = v >> 16;
    p[1] = v >> 8;
    p[2] = v;
}
void putU32(uint8_t* p, uint32_t v) {
    p[0] = v >> 24;
    p[1] = v >> 16;
    p[2] = v >> 8;
    p[3] = v;
}

// 15 bits of value + bit 15 = coarse resolution. 0xFFFF - no data.
uint16_t encodeAltitude(double alt) {
    if (alt >= -500.0 && alt <= 2776.7) return (uint16_t)((alt + 500.0) * 10.0);  // 0.1 m
    if (alt >= -500.0 && alt <= 32267.0) return 0x8000 | (uint16_t)(alt + 500.0); // 1 m
    return 0xFFFF;
}

uint16_t encodeSpeed(double v) {
    if (v >= 0.0 && v <= 327.67) return (uint16_t)(v * 100.0);         // 0.01
    if (v >= 0.0 && v <= 3276.7) return 0x8000 | (uint16_t)(v * 10.0); // 0.1
    return 0xFFFF;
}

// Hour number elapsed since 2000 (31 days in each month — that's how the protocol defines it)
uint32_t hourKey(const GpsFix& f) {
    return (uint32_t)(f.year - 2000) * 8928UL + (uint32_t)(f.month - 1) * 744UL + (uint32_t)(f.day - 1) * 24UL + f.hour;
}

void encodeTime(uint8_t* p, uint32_t key, uint8_t sync) { putU24(p, ((uint32_t)sync << 21) | (key & 0x1FFFFF)); }

void encodeGps(uint8_t* p, const GpsFix& f, uint8_t sync) {
    // Time from the start of the hour, 2 ms step (21 bits)
    const uint32_t t = (uint32_t)f.minute * 30000UL + (uint32_t)f.second * 500UL + (uint32_t)f.centisecond * 5UL;
    putU24(p, ((uint32_t)sync << 21) | (t & 0x1FFFFF));

    // 2 bits fix quality (1 = GPS) + 6 bits satellites
    p[3] = (uint8_t)((1 << 6) | std::min<uint8_t>(f.satellites, 63));

    putU32(p + 4, (uint32_t)(int32_t)lround(f.latitude * 1e7));
    putU32(p + 8, (uint32_t)(int32_t)lround(f.longitude * 1e7));
    putU16(p + 12, encodeAltitude(f.altitude));
    putU16(p + 14, encodeSpeed(f.speedKmh));
    putU16(p + 16, f.courseValid ? (uint16_t)(f.courseDeg * 100.0) : 0xFFFF);

    p[18] = f.hdopValid ? (uint8_t)std::min<uint32_t>((uint32_t)(f.hdop * 10.0 + 0.5), 254) : 0xFF;
    p[19] = 0xFF; // VDOP unknown.
}

class ServerCallbacks : public NimBLEServerCallbacks {
    public:
        explicit ServerCallbacks(RaceChronoBle& owner) : owner_(owner) {}

        void onConnect(NimBLEServer* server, NimBLEConnInfo& info) override {
            owner_.setConnected(true);
            Serial.println("BLE connected");
            server->updateConnParams(info.getConnHandle(), 12, 24, 0, 400);
        }

        void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) override {
            owner_.setConnected(false);
            Serial.println("BLE disconnected");
            // Advertising restarts automatically: advertiseOnDisconnect(true).
        }

    private:
        RaceChronoBle& owner_;
};

} // namespace

bool RaceChronoBle::begin(const char* deviceName) {
    NimBLEDevice::init(deviceName);

    server_ = NimBLEDevice::createServer();
    server_->setCallbacks(new ServerCallbacks(*this), true);
    server_->advertiseOnDisconnect(true);

    NimBLEService* service = server_->createService(NimBLEUUID(UUID_SERVICE));

    gpsChar_ =
        service->createCharacteristic(NimBLEUUID(UUID_GPS_MAIN), NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
    timeChar_ =
        service->createCharacteristic(NimBLEUUID(UUID_GPS_TIME), NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);

    const uint8_t emptyGps[20] = {};
    const uint8_t emptyTime[3] = {};
    gpsChar_->setValue(emptyGps, sizeof(emptyGps));
    timeChar_->setValue(emptyTime, sizeof(emptyTime));

    server_->start(); // Services and characteristics must be created before starting the server

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->addServiceUUID(NimBLEUUID(UUID_SERVICE));
    adv->setName(deviceName);
    adv->enableScanResponse(true);
    adv->start();

    Serial.printf("BLE advertising: %s, service 0x%04X\n", deviceName, UUID_SERVICE);
    return true;
}

void RaceChronoBle::stop() {
    NimBLEDevice::deinit(true);
    server_  = nullptr;
    gpsChar_ = timeChar_ = nullptr;
    connected_           = false;
}

void RaceChronoBle::publish(const GpsFix& fix) {
    if (!fix.valid || !gpsChar_ || !timeChar_) return;

    // time: always update the value (for READ), notify only when the hour changes
    // (and once every BLE_TIME_REFRESH_MS), otherwise we double the BLE traffic at 10 Hz.
    const uint32_t key         = hourKey(fix);
    const bool     hourChanged = (key != lastHourKey_);
    if (hourChanged) {
        lastHourKey_ = key;
        syncBits_    = (syncBits_ + 1) & 0x07;
    }

    uint8_t timePacket[3];
    encodeTime(timePacket, key, syncBits_);
    timeChar_->setValue(timePacket, sizeof(timePacket));

    const uint32_t now = millis();
    if (connected_ && (hourChanged || now - lastTimeNotifyMs_ >= cfg::BLE_TIME_REFRESH_MS)) {
        timeChar_->notify();
        lastTimeNotifyMs_ = now;
    }

    // --- GPS main
    uint8_t gpsPacket[20];
    encodeGps(gpsPacket, fix, syncBits_);
    gpsChar_->setValue(gpsPacket, sizeof(gpsPacket));

    if (connected_) {
        if (gpsChar_->notify())
            ++sent_;
        else
            ++failed_;
    }
}
