#include "AccelSettingsStore.h"
#include <Preferences.h>

AccelSettings loadAccelSettings() {
    AccelSettings s;
    Preferences   prefs;
    prefs.begin("srt", false);
    s.mode = prefs.getUChar("ac_mode", s.mode) == AccelSettings::Brake ? AccelSettings::Brake : AccelSettings::Accel;
    s.imperial    = prefs.getBool("ac_imp", s.imperial);
    s.rollout     = prefs.getBool("ac_roll", s.rollout);
    s.brakeFrom   = prefs.getUShort("ac_brake", s.imperial ? 60 : 100);
    s.customFrom  = prefs.getUShort("ac_cfrom", 0);
    s.customTo    = prefs.getUShort("ac_cto", 0);
    s.customDistM = prefs.getUShort("ac_cdist", 0);
    prefs.end();

    // keep the values sane even if the flash holds garbage
    if (s.brakeFrom < 20 || s.brakeFrom > 400) s.brakeFrom = s.imperial ? 60 : 100;
    if (s.customTo > 400 || s.customFrom >= s.customTo) s.customFrom = s.customTo = 0;
    if (s.customDistM > 5000) s.customDistM = 0;
    return s;
}

void saveAccelSettings(const AccelSettings& s) {
    Preferences prefs;
    prefs.begin("srt", false);
    prefs.putUChar("ac_mode", s.mode);
    prefs.putBool("ac_imp", s.imperial);
    prefs.putBool("ac_roll", s.rollout);
    prefs.putUShort("ac_brake", s.brakeFrom);
    prefs.putUShort("ac_cfrom", s.customFrom);
    prefs.putUShort("ac_cto", s.customTo);
    prefs.putUShort("ac_cdist", s.customDistM);
    prefs.end();
}
