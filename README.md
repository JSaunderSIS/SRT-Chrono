# SRT-Chrono

**English** · [Русский](README.ru.md)

Racing firmware for LilyGo T-Embed! Designed to connect an external GPS receiver and broadcast navigation data to RaceChrono via BLE using the RaceChrono API.

<img src="./images/assembly.jpg" height="400px">

The Beitian BN-220 GPS module is used during development, but it should work with other modules supporting a 10 Hz rate.

## Firmware Features

Broadcasting navigation data to RaceChrono via BLE.

Displaying current speed and fix quality on the screen.

Entering deep sleep and powering off.

Multiple screens: **Main** (speed, satellites, HDOP), **Statistics** (GPS epochs, fix ratio, max speed, BLE counters, uptime) and **About**.

## Controls

| Control | Action |
| --- | --- |
| Rotate the encoder | Switch screen (cyclic) |
| Hold "USER" | Power management menu (on any screen) |
| "USER" short press | Depends on the screen |
| Encoder press | Depends on the screen |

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

Selecting a track from a file on the SD card to calculate lap time and delta directly on the device.

Full-screen speedometer mode.