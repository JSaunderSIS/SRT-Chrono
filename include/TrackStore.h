#pragma once
#include <string>
#include <vector>
#include "Track.h"

class Ui;

// Track files from the SD card (/SRT_Tracks/*.srtt) and the remembered choice of the track.
//
// The card is read only in scan() (at start and on "Rescan SD card"), the tracks are kept in RAM: nothing
// touches the SD card while driving, so the SPI bus stays with the display and GPS parsing isn't delayed.
class TrackStore {
    public:
        enum class Status : uint8_t { NotScanned, NoCard, NoFolder, Empty, Ok };

        // Reads all track files. Takes ~1 s: the display hands its SPI bus to the card for that time.
        void scan(Ui& ui);

        const std::vector<Track>& tracks() const { return tracks_; }
        Status status() const { return status_; }
        const char* statusText() const;
        int find(const std::string& file) const; // index by file name, -1 if absent

        // The selected track survives a reboot (flash, NVS). An empty name - no track.
        std::string savedSelection() const;
        void saveSelection(const std::string& file) const;

    private:
        void readFolder();

        std::vector<Track> tracks_;
        Status             status_ = Status::NotScanned;
};
