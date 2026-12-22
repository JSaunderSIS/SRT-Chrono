#pragma once
#include "AccelMeter.h"

// The settings of the acceleration meter survive a reboot (flash, NVS).
AccelSettings loadAccelSettings();
void saveAccelSettings(const AccelSettings& settings);
