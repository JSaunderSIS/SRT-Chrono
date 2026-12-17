#include "GpsReceiver.h"
#include <algorithm>

GpsReceiver::GpsReceiver(HardwareSerial& serial, int rxPin, int txPin)
    : serial_(serial), rxPin_(rxPin), txPin_(txPin) {}

void GpsReceiver::openSerial(uint32_t baud) {
    serial_.end();
    serial_.begin(baud, SERIAL_8N1, rxPin_, txPin_);
}

// waiting for valid NMEA sentences (checksum verified) at the specified baud rate
bool GpsReceiver::probe(uint32_t baud) {
    openSerial(baud);
    const uint32_t before = parser_.passedChecksum();
    const uint32_t t0 = millis();
    while (millis() - t0 < 1500) {
        while (serial_.available()) parser_.encode((char)serial_.read());
        if (parser_.passedChecksum() - before >= 3) return true; // if at least 3 messages with a valid checksum have been received since the start of the check, we consider the GPS found
        delay(5);
    }
    return false;
}

bool GpsReceiver::begin() {
    Serial.println("GPS: searching module baud rate");

    serial_.setRxBufferSize(cfg::GPS_RX_BUFFER); // buffer must be set BEFORE the first begin()

    static const uint32_t candidates[] = {cfg::GPS_WORK_BAUD, 9600, 38400, 57600, 19200};
    uint32_t found = 0;
    for (uint32_t baud : candidates) {
        if (probe(baud)) { found = baud; break; }
    }

    if (!found) { // if not found, simply wait for NMEA at the work baud rate
        Serial.println("GPS: no NMEA data, module not found!");
        openSerial(cfg::GPS_WORK_BAUD);
        return false;
    }
    Serial.printf("GPS: module found at %lu baud\n", (unsigned long)found);

    const bool firstSetup = (found != cfg::GPS_WORK_BAUD);
    if (firstSetup) {
        setPortBaud(cfg::GPS_WORK_BAUD);
        delay(200);
        openSerial(cfg::GPS_WORK_BAUD);
        delay(200);
    }

    // only write to the module's flash on initial configuration (flash wear) or if the corresponding setting
    configureModule(firstSetup || cfg::GPS_ALWAYS_SAVE);

    // reset the "updated" flags accumulated during configuration
    parser_.satellites.value();
    parser_.hdop.value();
    rateWindowStart_ = millis();

    Serial.println("GPS: configured");
    return true;
}

void GpsReceiver::stop() {
    serial_.end();
}

// ---------------------------------------------------------------- UBX

void GpsReceiver::sendUBX(uint8_t cls, uint8_t id, const uint8_t* payload, uint16_t len) {
    uint8_t header[6] = {0xB5, 0x62, cls, id, (uint8_t)(len & 0xFF), (uint8_t)(len >> 8)};

    uint8_t ckA = 0, ckB = 0;

    for (size_t i = 2; i < sizeof(header); ++i) {
        ckA += header[i];
        ckB += ckA;
    }

    for (uint16_t i = 0; i < len; ++i) {
        ckA += payload[i];
        ckB += ckA;
    }

    serial_.write(header, sizeof(header));
    if (len) serial_.write(payload, len);
    serial_.write(ckA);
    serial_.write(ckB);
    serial_.flush();
    delay(60);
}

// UBX-CFG-PRT, UART1: 8N1, UBX+NMEA, заданная скорость.
void GpsReceiver::setPortBaud(uint32_t baud) {
    const uint8_t p[20] = {
        0x01, 0x00,                                   // portID = UART1
        0x00, 0x00,                                   // txReady
        0xD0, 0x08, 0x00, 0x00,                       // mode = 0x08D0 (8N1)
        (uint8_t)(baud),(uint8_t)(baud >> 8),
        (uint8_t)(baud >> 16), (uint8_t)(baud >> 24), // baudRate
        0x03, 0x00,                                   // inProtoMask:  UBX + NMEA
        0x03, 0x00,                                   // outProtoMask: UBX + NMEA
        0x00, 0x00,                                   // flags
        0x00, 0x00                                    // reserved
    };
    sendUBX(0x06, 0x00, p, sizeof(p));
}

// UBX-CFG-MSG for NMEA (class 0xF0): rate on UART1.
void GpsReceiver::setNmeaRate(uint8_t nmeaId, uint8_t rate) {
    // rate[6]: I2C, UART1, UART2, USB, SPI, reserved
    const uint8_t p[8] = {0xF0, nmeaId, 0x00, rate, 0x00, 0x00, 0x00, 0x00};
    sendUBX(0x06, 0x01, p, sizeof(p));
}

// UBX-CFG-RATE
void GpsReceiver::setMeasurementRate(uint16_t periodMs) {
    const uint8_t p[6] = {
        (uint8_t)(periodMs & 0xFF), (uint8_t)(periodMs >> 8),  // measRate
        0x01, 0x00,                                            // navRate = 1
        0x01, 0x00                                             // timeRef = GPS
    };
    sendUBX(0x06, 0x08, p, sizeof(p));
}

// UBX-CFG-NAV5: only changing dynModel (mask 0x0001), 4 = automotive
void GpsReceiver::setAutomotiveModel() {
    uint8_t p[36] = {0};
    p[0] = 0x01;
    p[2] = 0x04;
    sendUBX(0x06, 0x24, p, sizeof(p));
}

// UBX-CFG-CFG: save the current configuration to BBR/Flash
void GpsReceiver::saveConfig() {
    const uint8_t p[13] = {
        0x00, 0x00, 0x00, 0x00,   // clearMask
        0x1F, 0x1F, 0x00, 0x00,   // saveMask (ioPort, msgConf, infMsg, navConf, rxmConf, ...)
        0x00, 0x00, 0x00, 0x00,   // loadMask
        0x17                      // deviceMask: BBR | Flash | EEPROM | SPI flash
    };
    sendUBX(0x06, 0x09, p, sizeof(p));
}

void GpsReceiver::configureModule(bool saveToFlash) {
    // Keep only GGA + RMC: at 115200 baud and 10 Hz, everything else just clogs the channel
    setNmeaRate(0x01, 0);  // GLL
    setNmeaRate(0x02, 0);  // GSA
    setNmeaRate(0x03, 0);  // GSV
    setNmeaRate(0x05, 0);  // VTG
    setNmeaRate(0x04, 1);  // RMC (comes first in the epoch)
    setNmeaRate(0x00, 1);  // GGA (comes last - we use it to close the epoch)

    setMeasurementRate(1000 / cfg::GPS_RATE_HZ);

    if (cfg::GPS_AUTOMOTIVE_MODEL) setAutomotiveModel();
    if (saveToFlash) {
        saveConfig();
        Serial.println("GPS: configuration saved to module");
    }
}

// ---------------------------------------------------------------- Parsing

void GpsReceiver::update() {
    while (serial_.available()) {
        // satellites is only updated by a GGA sentence — meaning the epoch is complete
        // (u-blox sends RMC earlier, so speed/course/date are already up to date)
        if (parser_.encode((char)serial_.read()) && parser_.satellites.isUpdated()) {
            handleEpoch();
        }
    }

    const uint32_t now = millis();

    if (now - rateWindowStart_ >= 1000) {
        rateHz_ = rateCount_ * 1000.0f / (now - rateWindowStart_);
        rateCount_ = 0;
        rateWindowStart_ = now;
    }

    // TinyGPS++ does not reset isValid() when the fix is lost - we track it ourselves
    if (fix_.valid && now - lastEpochMs_ > cfg::GPS_TIMEOUT_MS) {
        fix_.valid = false;
    }
}

void GpsReceiver::handleEpoch() {
    const uint32_t now = millis();
    lastEpochMs_ = now;
    ++rateCount_;

    GpsFix f;

    // value() also resets the isUpdated() flag
    f.satellites = (uint8_t)std::min<uint32_t>(parser_.satellites.value(), 63);
    parser_.hdop.value();
    if (parser_.hdop.isValid()) {
        f.hdop = parser_.hdop.hdop();
        f.hdopValid = true;
    }

    const uint32_t maxAge = cfg::GPS_FIX_MAX_AGE_MS;
    const bool fresh = parser_.location.isValid() && parser_.location.age() < maxAge &&
                        parser_.time.isValid() && parser_.time.age() < maxAge &&
                        parser_.date.isValid();

    if (fresh) {
        f.valid     = true;
        f.latitude  = parser_.location.lat();
        f.longitude = parser_.location.lng();
        f.altitude  = parser_.altitude.isValid() ? parser_.altitude.meters() : 0;
        f.speedKmh  = parser_.speed.isValid() ? parser_.speed.kmph() : 0;
        if (f.speedKmh > maxSpeedKmh_) maxSpeedKmh_ = (float)f.speedKmh; // update max speed

        if (parser_.course.isValid()) {
            f.courseDeg   = parser_.course.deg();
            f.courseValid = true;
        }

        f.year        = parser_.date.year();
        f.month       = parser_.date.month();
        f.day         = parser_.date.day();
        f.hour        = parser_.time.hour();
        f.minute      = parser_.time.minute();
        f.second      = parser_.time.second();
        f.centisecond = parser_.time.centisecond();

        ++validCount_;
    } else {
        ++invalidCount_;
    }

    fix_ = f;
    if (callback_) callback_(fix_);
}
