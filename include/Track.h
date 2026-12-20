#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>

struct GeoPoint {
        double lat = 0;
        double lon = 0;
};

// Track definition loaded from a *.srtt file (SD card, folder /SRT_Tracks).
//
// A track is a start line and, optionally, a finish line. A line is given by its two edge points
// (the two sides of the track), each point is latitude + longitude.
//
// File format (little-endian, no padding):
//   uint8   version    file format version
//   uint8   lines      number of lines: 1 = only the start line (circuit: the finish line is the same line, laps)
//                                       2 = start line and finish line (point-to-point: runs/segments)
//   double  lat, lon   start0   - first edge of the start line
//   double  lat, lon   start1   - second edge of the start line
//   double  lat, lon   finish0  - first edge of the finish line (only when lines == 2)
//   double  lat, lon   finish1  - second edge of the finish line (only when lines == 2)
//   char[]  name       track name up to the end of the file (a trailing '\0' / CR / LF is ignored;
//                      a Pascal-style length byte in front of the name is also accepted)
struct Track {
        std::string name;
        std::string file; // file name on the card
        uint8_t     version   = 0;
        bool        hasFinish = false; // false - circuit (finish line = start line)
        GeoPoint    start[2];          // edges of the start line
        GeoPoint    finish[2];         // edges of the finish line (= start line for a circuit)
};

// Parses the file contents. Returns false and sets *error (a static string) if the data is not a valid track.
bool parseTrack(const uint8_t* data, size_t size, Track& out, const char** error = nullptr);

// Serializes a track into the file format (used by the tools/tests).
std::string serializeTrack(const Track& track);
