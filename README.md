# SRT-Chrono

**English** · [Русский](README.ru.md)

Racing firmware for LilyGo T-Embed! Designed to connect an external GPS receiver and broadcast navigation data to RaceChrono via BLE using the RaceChrono API.

<img src="./images/assembly.jpg" height="400px">

The Beitian BN-220 GPS module is used during development, but it should work with other modules supporting a 10 Hz rate.

## Firmware Features

Broadcasting navigation data to RaceChrono via BLE.

Displaying current speed and fix quality on the screen.

Entering deep sleep and powering off.

Multiple screens: **Main** (speed, satellites, HDOP), **Lap Timer** (lap/run time, live delta, last and best lap, tracks from the SD card), **Statistics** (GPS epochs, fix ratio, max speed, BLE counters, uptime) and **About**.

## Controls

| Control | Action |
| --- | --- |
| Rotate the encoder | Switch screen (cyclic) |
| Hold "USER" | Power management menu (on any screen) |
| "USER" short press | Depends on the screen |
| Encoder press | Depends on the screen |

## Lap Timer

The **Lap Timer** screen shows the time of the current lap (or run) and its number, the live **delta** against the last or the best lap, the predicted lap time and the last and best lap times. Timing is fed with every GPS epoch and works on any screen.

- **Circuit** (a track with a start line): every crossing of the line ends a lap and starts the next one.
- **Sprint** (a track with start and finish lines): crossing the start line starts the timer (RUN 1, 2, ...), crossing the finish line stops it and the run is recorded; then the timer waits for the next start. Runs as short as 2 s are timed (`SPRINT_MIN_MS`); crossing the start line again during a run restarts it.
- **No track file (manual mode)**: the lines are made by pressing USER, no SD card needed.
  1. **First press**: the timer starts and a start line is made through this place, across your direction of travel (30 m wide). Pressing while standing is fine: the line is turned along the way as soon as you move away.
  2. **Second press**: near the start line (within 50 m) it closes a lap: the track is a circuit and the start line is the finish line too. Anywhere else it makes the finish line there and stops the timer: the track is a sprint.
  3. From then on the lines time everything by themselves. The lines are not saved; **Forget lines** in the menu removes them.

Press the encoder on this screen for the menu: **Laps / Runs** (all times, the best one is highlighted), **Track** (choose a track from the SD card, rescan the card; the choice is remembered after a reboot), **Delta vs** (LAST / BEST), **Reset session**, **Pause timing** / **Resume timing** and, in manual mode, **Forget lines**.

**Pause.** With lines (a track file or lines made by the presses) USER pauses and resumes them, so that driving back to the start of a sprint does not trigger it by accident. While paused the screen shows PAUSED and the lines are switched off. A lap or a run in progress is never paused by the button (it would be lost by a stray press); pausing from the menu drops it.

A line is crossed when the segment between two consecutive GPS positions intersects it (the line is extended by 5 m beyond its edges) at 8 km/h or faster. The crossing moment is interpolated along that segment, so the time is much more precise than the 10 Hz GPS rate. The direction of the first crossing is remembered and crossings in the opposite direction are ignored, laps shorter than 10 s (sprint runs shorter than 2 s) are not counted. See `GATE_MARGIN_M`, `GATE_MIN_SPEED_KMH`, `LAP_MIN_MS`, `SPRINT_MIN_MS` in `Config.h`.

### How the delta works

While you drive, every lap is recorded in RAM as a polyline: a vertex every 8 m with its position (meters from the start line) and the time since the start of the lap. The last and the best lap are kept (a lap is at most ~24 km / 3000 vertices, about 12 bytes each). Nothing is written to the SD card, and the laps are lost on reset or reboot.

The delta is the difference between your elapsed time and the time the reference lap had at the same place: your current position is projected onto the nearest segment of the reference polyline (searched in a window ahead of the previous match, so a path that passes the same spot twice is not confused) and the reference time is interpolated there. Negative (green) - you are faster, positive (red) - slower. The predicted lap time is the reference lap time plus the current delta. On a circuit the finish line is the start line, so near it the beginning and the end of the reference lap are neighbours; only places the reference passed at a similar moment of the lap are considered, which keeps the match from jumping to the other end. There is no delta during the first lap and while you are more than 60 m away from the reference line.

### Track Files (.srtt)

Put the files into the folder `/SRT_Tracks` on the SD card (FAT32). The card is read at start-up and on "Rescan SD card" in the track menu, never while driving. A track is a start line and, optionally, a finish line; a line is given by its two edge points (the two sides of the track). Create a file with the helper script (coordinates: lat0 lon0 lat1 lon1):

```
python3 tools/make_srtt.py create kart.srtt --name "Kart Arena" --start 52.387900 4.540100 52.387950 4.540200
python3 tools/make_srtt.py create hill.srtt --name "Hill climb" --start 47.123400 8.567800 47.123450 8.567900 --finish 47.130100 8.571200 47.130150 8.571300
python3 tools/make_srtt.py show hill.srtt
```

File format (little-endian):

| Field | Type | Description |
| --- | --- | --- |
| version | uint8 | 1 |
| lines | uint8 | number of lines: 1 - only the start line (circuit, the finish line is the same line); 2 - start and finish lines |
| start0 | double, double | first edge of the start line: latitude, longitude |
| start1 | double, double | second edge of the start line: latitude, longitude |
| finish0 | double, double | first edge of the finish line (only when lines = 2) |
| finish1 | double, double | second edge of the finish line (only when lines = 2) |
| name | bytes | track name (UTF-8) up to the end of the file |

## GPS Receiver Settings

Most navigation receivers will be configured automatically by the firmware, but if for some reason this did not happen, you can configure them manually.

### Manual Configuration

You need to configure the receiver for a higher fix rate, depending on your task. Be careful: at high rates, cheap receivers lose accuracy. For most tasks, 10 Hz is sufficient.

Set the baud rate to 115200, no parity, 8 data bits, 1 stop bit. Usually, changing only the baud rate is enough.

Disable output of all messages except RMC and GGA.

Don't forget to save the settings.

You can configure it using U-Center by connecting the navigation module to a PC via [ESP32-Bit-Pirate](https://github.com/geo-tp/ESP32-Bit-Pirate). You can do without a UART-USB adapter! To do this, use the [USB-UART Bridge](https://geo-tp.github.io/ESP32-Bit-Pirate/recipes/use-usb-uart-adapter/) mode.

## Connecting the GPS Receiver

The receiver connects to the Qwiic UART connector.

<img src="./images/gnss_connect.jpg" height="200px">

## Self-Building

If [this](https://github.com/Xinyuan-LilyGO/LilyGo-display-library/pull/3) Pull Request has not been accepted, you will need to perform the actions below, otherwise the display will render incorrectly.

In the file LilyGo_T_Embed_CC1101.h of the LilyGo-display-library, replace the following lines.

```
cfg.memory_width = 170;
```

Replace 170 with 240.

```
cfg.offset_x = 0;
```

Replace 0 with 35.

## Planned

Reading battery percentage from BQ27220.

Power-off warning when USB is connected.

Full-screen speedometer mode.