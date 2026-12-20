#include "TrackStore.h"
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <ctype.h>
#include <algorithm>
#include "Config.h"
#include "Ui.h"

namespace {

bool endsWithIgnoreCase(const std::string& s, const char* ext) {
    const size_t n = strlen(ext);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; ++i) {
        if (tolower((unsigned char)s[s.size() - n + i]) != tolower((unsigned char)ext[i])) return false;
    }
    return true;
}

std::string lower(std::string s) {
    for (auto& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

} // namespace

const char* TrackStore::statusText() const {
    switch (status_) {
        case Status::NotScanned:
            return "not read";
        case Status::NoCard:
            return "no SD card";
        case Status::NoFolder:
            return "no SRT_Tracks folder";
        case Status::Empty:
            return "no tracks";
        case Status::Ok:
            return "ok";
    }
    return "";
}

int TrackStore::find(const std::string& file) const {
    if (file.empty()) return -1;
    for (size_t i = 0; i < tracks_.size(); ++i) {
        if (tracks_[i].file == file) return (int)i;
    }
    return -1;
}

void TrackStore::scan(Ui& ui) {
    tracks_.clear();
    status_ = Status::NoCard;

    ui.releaseBus();

    // Keep the other devices of the shared bus deselected (the display library does this too).
    pinMode(cfg::PIN_CC1101_CS, OUTPUT);
    digitalWrite(cfg::PIN_CC1101_CS, HIGH);
    pinMode(cfg::PIN_SD_CS, OUTPUT);
    digitalWrite(cfg::PIN_SD_CS, HIGH);

    // The card goes on the second SPI host (the display uses the first one); only the pins are shared.
    static SPIClass sdSpi(HSPI);
    sdSpi.begin(cfg::PIN_SPI_SCK, cfg::PIN_SPI_MISO, cfg::PIN_SPI_MOSI, cfg::PIN_SD_CS);
    if (SD.begin(cfg::PIN_SD_CS, sdSpi, 10000000)) {
        readFolder();
        SD.end();
    }
    sdSpi.end();

    ui.initBus();
    Serial.printf("Tracks: %u (%s)\n", (unsigned)tracks_.size(), statusText());
}

void TrackStore::readFolder() {
    File dir = SD.open(cfg::TRACKS_DIR);
    if (!dir || !dir.isDirectory()) {
        status_ = Status::NoFolder;
        return;
    }

    for (File f = dir.openNextFile(); f && tracks_.size() < cfg::TRACKS_MAX; f = dir.openNextFile()) {
        if (f.isDirectory()) continue;

        std::string  name  = f.name();
        const size_t slash = name.find_last_of('/');
        if (slash != std::string::npos) name = name.substr(slash + 1);
        if (name.empty() || name[0] == '.' || !endsWithIgnoreCase(name, cfg::TRACK_EXT)) continue;

        const size_t size = f.size();
        if (size == 0 || size > cfg::TRACK_FILE_MAX_BYTES) continue;

        uint8_t      buf[cfg::TRACK_FILE_MAX_BYTES];
        const size_t n = f.read(buf, size);

        Track        t;
        const char*  err = nullptr;
        if (!parseTrack(buf, n, t, &err)) {
            Serial.printf("Track %s skipped: %s\n", name.c_str(), err ? err : "?");
            continue;
        }
        t.file = name;
        if (t.name.empty()) t.name = name.substr(0, name.size() - strlen(cfg::TRACK_EXT));
        tracks_.push_back(std::move(t));
    }
    dir.close();

    std::sort(tracks_.begin(), tracks_.end(),
              [](const Track& a, const Track& b) { return lower(a.name) < lower(b.name); });
    status_ = tracks_.empty() ? Status::Empty : Status::Ok;
}

std::string TrackStore::savedSelection() const {
    Preferences prefs;
    prefs.begin("srt", false);
    const String s = prefs.getString("track", "");
    prefs.end();
    return std::string(s.c_str());
}

void TrackStore::saveSelection(const std::string& file) const {
    Preferences prefs;
    prefs.begin("srt", false);
    if (file.empty())
        prefs.remove("track");
    else
        prefs.putString("track", file.c_str());
    prefs.end();
}
