#!/usr/bin/env python3
"""Creates and inspects SRT-Chrono track files (*.srtt).

Put the files into the folder /SRT_Tracks on the SD card.

A track is a start line and, optionally, a finish line. A line is given by its two edge points
(the two sides of the track), a point is latitude + longitude in degrees.

Format (little-endian):
    uint8   version (1)
    uint8   lines:  1 = only the start line (circuit, laps; the finish line is the same line)
                    2 = start line and finish line (point-to-point, runs)
    double  lat, lon  start0   - first edge of the start line
    double  lat, lon  start1   - second edge of the start line
    double  lat, lon  finish0  - first edge of the finish line   (only when lines == 2)
    double  lat, lon  finish1  - second edge of the finish line  (only when lines == 2)
    bytes   name (UTF-8) up to the end of the file

Examples:
    make_srtt.py create kart.srtt --name "Kart Arena" \\
        --start 52.387900 4.540100 52.387950 4.540200
    make_srtt.py create hill.srtt --name "Hill climb" \\
        --start 47.123400 8.567800 47.123450 8.567900 \\
        --finish 47.130100 8.571200 47.130150 8.571300
    make_srtt.py show kart.srtt
"""
import argparse
import math
import struct
import sys


def distance_m(a, b):
    ky = 110540.0
    kx = 111320.0 * math.cos(math.radians((a[0] + b[0]) / 2))
    return math.hypot((b[1] - a[1]) * kx, (b[0] - a[0]) * ky)


def pairs(values):
    return [(values[i], values[i + 1]) for i in range(0, len(values), 2)]


def create(args):
    points = pairs(args.start)
    if args.finish:
        points += pairs(args.finish)
    for i in range(0, len(points), 2):
        length = distance_m(points[i], points[i + 1])
        print("%s line: %.1f m" % ("start" if i == 0 else "finish", length))
        if length < 1.0:
            sys.exit("the line is shorter than 1 m: check the coordinates")

    data = struct.pack("<BB", 1, len(points) // 2)  # the number of lines
    for lat, lon in points:
        data += struct.pack("<2d", lat, lon)
    data += args.name.encode("utf-8")
    with open(args.file, "wb") as f:
        f.write(data)
    print("%s: %d bytes, %s" % (args.file, len(data), "start -> finish" if args.finish else "circuit"))


def show(args):
    with open(args.file, "rb") as f:
        data = f.read()
    if len(data) < 2:
        sys.exit("file too short")
    version, lines = struct.unpack_from("<BB", data, 0)
    count = lines * 2
    if lines not in (1, 2) or len(data) < 2 + 16 * count:
        sys.exit("not a valid track file (lines = %d)" % lines)
    pts = [struct.unpack_from("<2d", data, 2 + 16 * i) for i in range(count)]
    name = data[2 + 16 * count:].split(b"\0")[0].decode("utf-8", "replace").strip()

    print("version : %d" % version)
    print("type    : %s" % ("point-to-point (runs)" if lines == 2 else "circuit (laps)"))
    print("start 0 : %.7f %.7f" % pts[0])
    print("start 1 : %.7f %.7f   (line: %.1f m)" % (pts[1][0], pts[1][1], distance_m(pts[0], pts[1])))
    if lines == 2:
        print("finish 0: %.7f %.7f" % pts[2])
        print("finish 1: %.7f %.7f   (line: %.1f m)" % (pts[3][0], pts[3][1], distance_m(pts[2], pts[3])))
    print("name    : %s" % name)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)

    c = sub.add_parser("create", help="create a track file")
    c.add_argument("file")
    c.add_argument("--name", required=True)
    c.add_argument("--start", required=True, nargs=4, type=float, metavar=("LAT0", "LON0", "LAT1", "LON1"),
                   help="the two edge points of the start line")
    c.add_argument("--finish", nargs=4, type=float, metavar=("LAT0", "LON0", "LAT1", "LON1"),
                   help="the two edge points of the finish line (omit for a circuit)")
    c.set_defaults(func=create)

    s = sub.add_parser("show", help="print a track file")
    s.add_argument("file")
    s.set_defaults(func=show)

    args = p.parse_args()
    args.func(args)


if __name__ == "__main__":
    main()
