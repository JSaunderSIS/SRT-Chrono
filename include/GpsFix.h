#pragma once
#include <stdint.h>

// Snapshot of a single navigation solution epoch (RMC + GGA pair)
struct GpsFix {
        bool     valid       = false;

        double   latitude    = 0; // degrees
        double   longitude   = 0; // degrees
        double   altitude    = 0; // meters
        double   speedKmh    = 0;
        double   courseDeg   = 0;
        double   hdop        = 0;
        bool     courseValid = false;
        bool     hdopValid   = false;
        uint8_t  satellites  = 0;

        // UTC
        uint16_t year        = 2000;
        uint8_t  month       = 1;
        uint8_t  day         = 1;
        uint8_t  hour        = 0;
        uint8_t  minute      = 0;
        uint8_t  second      = 0;
        uint8_t  centisecond = 0;
};
