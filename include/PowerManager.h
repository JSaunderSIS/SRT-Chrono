#pragma once
#include "Config.h"

struct BatteryStatus {
        uint16_t voltageMv = 0;
        bool     charging  = false;
        // bool usbConnected = false;
};

// Power: peripheral rail (PIN_POWER_EN), PMIC BQ25896, deep sleep and full shutdown.
class PowerManager {
    public:
        bool begin();
        bool pmuAvailable() const { return pmu_; }

        bool getBatteryStatus(BatteryStatus& status);

        // Deep sleep, wake-up via the USER button.
        [[noreturn]] void deepSleep();

        // Battery shutdown via PMIC. When powered from USB (or if the PMIC is not found),
        // the device simply enters deep sleep.
        [[noreturn]] void powerOff();

    private:
        bool pmu_ = false;
};
