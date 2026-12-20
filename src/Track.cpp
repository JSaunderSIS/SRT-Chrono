#include "Track.h"
#include <string.h>
#include <cmath>

namespace {

double readDouble(const uint8_t* p) {
    double v;
    memcpy(&v, p, sizeof(v)); // the file is little-endian, so is the ESP32
    return v;
}

bool validPoint(const GeoPoint& p) {
    return std::isfinite(p.lat) && std::isfinite(p.lon) && p.lat >= -90.0 && p.lat <= 90.0 && p.lon >= -180.0 &&
           p.lon <= 180.0;
}

// Approximate distance in meters (enough for "is the line long enough").
double distanceM(const GeoPoint& a, const GeoPoint& b) {
    const double ky = 110540.0;
    const double kx = 111320.0 * std::cos(0.5 * (a.lat + b.lat) * 0.017453292519943295);
    return std::hypot((b.lon - a.lon) * kx, (b.lat - a.lat) * ky);
}

bool samePoint(const GeoPoint& a, const GeoPoint& b) {
    return std::fabs(a.lat - b.lat) < 1e-6 && std::fabs(a.lon - b.lon) < 1e-6;
}

bool fail(const char** error, const char* text) {
    if (error) *error = text;
    return false;
}

} // namespace

bool parseTrack(const uint8_t* data, size_t size, Track& out, const char** error) {
    constexpr size_t HEADER = 2;  // version + number of lines
    constexpr size_t POINT  = 16; // lat + lon

    if (!data || size < HEADER) return fail(error, "file too short");

    const uint8_t version = data[0];
    const uint8_t lines   = data[1];
    if (lines != 1 && lines != 2) return fail(error, "lines must be 1 or 2");
    const int points = lines * 2; // every line has two edge points
    if (size < HEADER + (size_t)points * POINT) return fail(error, "file too short");

    Track t;
    t.version = version;

    GeoPoint p[4];
    size_t   off = HEADER;
    for (int i = 0; i < points; ++i, off += POINT) {
        p[i].lat = readDouble(data + off);
        p[i].lon = readDouble(data + off + 8);
        if (!validPoint(p[i])) return fail(error, "bad coordinates");
    }

    t.start[0] = p[0];
    t.start[1] = p[1];
    if (distanceM(p[0], p[1]) < 1.0) return fail(error, "start line too short");

    if (lines == 2) {
        t.finish[0] = p[2];
        t.finish[1] = p[3];
        if (distanceM(p[2], p[3]) < 1.0) return fail(error, "finish line too short");
        t.hasFinish = true;
        // A finish line equal to the start line is a circuit.
        const bool same =
            (samePoint(p[0], p[2]) && samePoint(p[1], p[3])) || (samePoint(p[0], p[3]) && samePoint(p[1], p[2]));
        if (same) t.hasFinish = false;
    } else {
        t.finish[0] = p[0];
        t.finish[1] = p[1];
        // Tolerate writers that always store the finish line (= a copy of the start line) after the start line.
        if (size >= off + 2 * POINT && memcmp(data + off, data + HEADER, 2 * POINT) == 0) off += 2 * POINT;
    }

    // Name: to the end of the file; optionally prefixed with a length byte.
    const uint8_t* s = data + off;
    size_t         n = size - off;
    if (n >= 1 && s[0] == n - 1) {
        ++s;
        --n;
    }
    size_t len = 0;
    while (len < n && s[len] != 0) ++len;
    while (len > 0 && (s[len - 1] == '\r' || s[len - 1] == '\n' || s[len - 1] == ' ')) --len;
    t.name.assign(reinterpret_cast<const char*>(s), len);

    out = t;
    return true;
}

std::string serializeTrack(const Track& t) {
    std::string out;
    out.push_back((char)(t.version ? t.version : 1));
    out.push_back((char)(t.hasFinish ? 2 : 1));
    auto put = [&out](const GeoPoint& p) {
        out.append(reinterpret_cast<const char*>(&p.lat), sizeof(double));
        out.append(reinterpret_cast<const char*>(&p.lon), sizeof(double));
    };
    put(t.start[0]);
    put(t.start[1]);
    if (t.hasFinish) {
        put(t.finish[0]);
        put(t.finish[1]);
    }
    out += t.name;
    return out;
}
