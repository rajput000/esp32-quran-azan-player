# Screen-free Quran & Azan Player (ESP32-S3 e-paper)

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
![Platform](https://img.shields.io/badge/platform-ESP32--S3-blue)
![Framework](https://img.shields.io/badge/framework-Arduino-00979D)

A small, low-power Quran and azan player with a black-and-white e-paper screen and two buttons. It plays recitations and lectures from an SD card, shows the date, Islamic date and weather, and plays the **azan at the start of each prayer**, using the **local mosque's own published timetable** (a JSON file) instead of a generic calculation.

This is a personal self-learning project, built in my own time with my own resources. It was inspired by Ahsan Ayaz's [screen-free ESP32 Quran player](https://blog.codewithahsan.dev/screen-free-esp32-quran-player/) (Code with Ahsan), and adds a start-up menu, lectures, prayer times, a daily screen and two-button volume control. The firmware was written with the help of Claude Code. ESP32 boards are mainly used for IoT, so the project is also a way to learn Wi-Fi, clocks, SD cards, audio and e-paper screens on a real device.

![The screens of the player](docs/images/screens-overview.png)

> The images in this repository are concept images made with Gemini from photos of the real screens. The real device may look slightly different.

## Contents

- [Features](#features)
- [What you need](#what-you-need)
- [Quick start](#quick-start)
- [SD card](#sd-card)
- [Controls](#controls)
- [How the azan works](#how-the-azan-works)
- [Configuration](#configuration)
- [Power and battery](#power-and-battery)
- [Troubleshooting](#troubleshooting)
- [Project layout](#project-layout)
- [Tests and automation](#tests-and-automation)
- [Known limitations](#known-limitations)
- [Roadmap ideas](#roadmap-ideas)
- [Audio files and disclaimers](#audio-files-and-disclaimers)
- [Contributing and security](#contributing-and-security)
- [Credits](#credits)
- [License](#license)

## Features

- **Start-up screen and menu:** Quran, lectures, prayer times and a daily screen.
- **Quran player:** plays surah MP3 files from the SD card, or streams them over Wi-Fi if a file is missing.
- **Lectures:** plays numbered lecture MP3 files from the SD card, with titles read from a text file.
- **Azan at prayer time:** reads the mosque's monthly timetable JSON, caches it on the SD card, and plays one azan file at the start of each prayer. It overrides any audio that is playing.
- **Prayer times screen:** all five prayers and sunrise on one page, with the next prayer highlighted. A second page shows the jamaat times.
- **Today screen:** large clock, date, Hijri date, weather icon, temperature, high, low and rain chance. A second page shows a 3-day forecast and the indoor temperature and humidity.
- **Two-button control:** volume up and down by double-tap, menu navigation and power control with long presses. The volume is remembered after a restart.
- **Wi-Fi setup page:** a hotspot with a simple web form, so no Wi-Fi password is stored in the code.
- **Offline first:** the prayer times are saved on the SD card, so the azan still works if the mosque's website is down.

![A concept of the player on a shelf](docs/images/concept-shelf.png)

## What you need

| Part | Notes |
| --- | --- |
| Board | [Waveshare ESP32-S3-ePaper-1.54 (V2)](https://www.waveshare.com/) with a 200 x 200 black-and-white e-paper screen, ES8311 audio codec, two side buttons (BOOT and PWR), SHTC3 sensor, real-time clock and an SD slot |
| Speaker | Small speaker on the board's MX1.25 header (a larger one sounds better) |
| SD card | microSD, FAT32 |
| Power | USB-C cable and charger (recommended), or the board's battery |
| Computer | Windows, macOS or Linux with [Arduino IDE 2](https://www.arduino.cc/en/software) |
| Network | A 2.4 GHz Wi-Fi network with internet access |
| Software | **esp32 by Espressif Systems** board package (built with version 4.0.0) and the **ESP8266Audio** library |

Pin details are in [docs/hardware.md](docs/hardware.md).

## Quick start

1. Install **Arduino IDE 2**. In **Tools, Board, Boards Manager**, search for **esp32** and install **esp32 by Espressif Systems**.
2. In **Tools, Manage Libraries**, search for **ESP8266Audio** and install it.
3. Open `firmware/QuranPlayer/QuranPlayer.ino`. All the other files in that folder open as tabs.
4. Choose these settings in the **Tools** menu:

   | Setting | Value |
   | --- | --- |
   | Board | ESP32S3 Dev Module |
   | USB CDC On Boot | Enabled |
   | Flash Size | 8MB (64Mb) |
   | Partition Scheme | 8M with spiffs (3MB APP/1.5MB SPIFFS) |
   | PSRAM | OPI PSRAM |

   The Partition Scheme matters: with the default scheme the sketch is too big for the board and the compile fails with "text section exceeds available space". Arduino IDE can reset these settings when you restart it, so check them again if you see that error.
5. Connect the board with a USB cable, choose its port under **Tools, Port**, and click **Upload**. The first compile takes several minutes.
6. Set your mosque's timetable address in `PRAYER_TIMES_URL_FMT` (see [docs/configuration.md](docs/configuration.md)) **before** you upload. Without it the azan cannot work.
7. Prepare the SD card as described below.
8. Join the device to your Wi-Fi: hold **BOOT + PWR** for about one second, connect your phone to the hotspot `Quran-Paper-Setup`, and open `192.168.4.1` in the browser. Enter your Wi-Fi name and password. Use a 2.4 GHz network.

If the upload fails, hold the **BOOT** button while you plug in the USB cable, release it, and try again.

## SD card

Format a microSD card as **FAT32** and put these folders in its root. Details are in [docs/sd-card.md](docs/sd-card.md).

```text
SD card
├── azan/
│   └── azan.mp3          <- the azan sound, played at every prayer (you provide it)
├── surahs/
│   └── 001.mp3 ... 114.mp3   <- optional, you provide them
└── israr/
    ├── titles.txt        <- one title per line
    └── 001.mp3 ...       <- lecture files, numbered in the same order as the titles
```

- If a surah file is missing, the player streams it over Wi-Fi instead.
- The player also saves the mosque's monthly timetable in `/azan` as `pt-YYYY-MM.json`.
- The board can work without the lectures folder. The lectures menu item then asks you to copy the folder.

## Controls

The board has two side buttons: **BOOT** (top) and **PWR** (bottom).

| Screen | BOOT button | PWR button |
| --- | --- | --- |
| Menu | tap: next, hold: previous | tap: open |
| Quran and lectures | tap: next, hold: previous, double-tap: volume down | tap: play or pause, double-tap: volume up |
| Prayer times | tap: switch start and jamaat times, double-tap: volume down | tap: stop the azan, double-tap: volume up |
| Today | tap: switch page | tap: refresh the weather |

| Anywhere | Action |
| --- | --- |
| Hold **PWR** for 1 second | Back to the menu |
| Hold **PWR** for 3 seconds | Power off |
| Hold **BOOT + PWR** for about 0.8 seconds | Wi-Fi setup hotspot |
| Power off, then press a button | Start again with the welcome screen |

More details are in [docs/controls.md](docs/controls.md).

## How the azan works

1. After the clock is set from the internet, the player downloads the current month's timetable JSON from your mosque's website. It saves a copy on the SD card and reads today's times from it.
2. Once a day it refreshes the file. If the website cannot be reached, it uses the copy on the SD card. From day 24 of the month it also saves next month's file.
3. Every second the player compares the clock with the start time of each prayer (Fajr, Dhuhr, Asr, Maghrib and Isha). There is no azan for sunrise.
4. In the first minute of a prayer, it plays `/azan/azan.mp3` once. If a surah or lecture is playing, it stops and the azan takes over.
5. You can stop the azan with a tap on **PWR** on the prayer times screen.

The azan plays at the **start time** of each prayer, not at the jamaat time. The clock is checked with the internet every 6 hours and uses the UK time zone with summer time by default.

## Configuration

Everything you may want to change is a constant in `QuranPlayer.ino`. Search for the name in the editor. Full instructions, including the timetable JSON format, are in [docs/configuration.md](docs/configuration.md).

| Setting | What it changes |
| --- | --- |
| `PRAYER_TIMES_URL_FMT` | The mosque timetable address (**required**) |
| `WELCOME_L1`, `WELCOME_L2`, `WELCOME_L3` | The text on the start-up screen |
| `WX_LAT`, `WX_LON` | The weather location |
| `TZ_UK` | The time zone |
| `HIJRI_ADJUST` | Moves the Islamic date by one day if needed |
| `VOL_LEVELS` | The eight volume steps |
| `KEEP_AWAKE_FOR_AZAN` | Keeps the board awake so the azan always plays |
| `MENU_ITEMS` | The menu names |

## Power and battery

- The player stays awake and connected to Wi-Fi so it can play the azan on time, so the battery does not last long. In my use it ran flat overnight. **USB power is recommended.**
- If `KEEP_AWAKE_FOR_AZAN` is `false`, the board switches itself off after 15 minutes idle on battery. The azan will not play while it is off, and the e-paper screen keeps showing its last image, which can look as if the clock is frozen.
- E-paper uses power only when the picture changes. The screen is refreshed once a minute on the clock screens.
- Use a normal 5 V charger. A USB-C charger that supports fast charging still gives 5 V to this board by default.

## Troubleshooting

| Problem | What to try |
| --- | --- |
| Compile error: "text section exceeds available space" | Set **Partition Scheme** to **8M with spiffs (3MB APP/1.5MB SPIFFS)**, **Flash Size** to 8MB and **PSRAM** to OPI PSRAM, then compile again. |
| Upload fails | Hold **BOOT** while plugging in the cable, release it, and upload again. Check the port under **Tools, Port**. |
| Screen shows an old time and does not change | The board probably powered itself off on battery. Charge it and keep it on USB power. |
| No azan | Check that the file is `/azan/azan.mp3`, that the timetable address is correct and reachable, that the prayer times screen shows today's times, and that the volume is not at its lowest step. |
| No sound at all | Check the speaker connection and the volume (double-tap **PWR** to raise it). |
| "SD" is missing in the top bar | Re-insert the card, check it is FAT32, and restart. |
| Prayer times screen is empty | The clock or the timetable has not loaded. Check Wi-Fi, then check the timetable address and the JSON format in [docs/configuration.md](docs/configuration.md). |
| Indoor temperature shows `--` on the forecast page | The on-board sensor could not be read. Restart the board. |
| Weather is missing | Check the internet connection, then tap **PWR** on the Today screen to refresh. |
| Sound crackles | Lower the volume by one step. The highest steps add digital gain. |
| Wi-Fi will not connect | Use a 2.4 GHz network and set it up again with **BOOT + PWR**. |

## Project layout

```text
.
├── firmware/QuranPlayer/      Arduino sketch and headers
│   ├── QuranPlayer.ino        main program: menu, audio task, azan, power
│   ├── ui_screens.h           the screens (welcome, menu, prayer, today)
│   ├── quran_ui.h             Quran screen and the Mushaf-style frame
│   ├── arabic_epd_assets.h    Arabic title bitmaps
│   ├── epd_1in54.h            e-paper driver
│   ├── epd_canvas.h           drawing primitives and font
│   ├── es8311_audio.h         audio output through the ES8311 codec
│   ├── azan_parse.h           prayer-times JSON parser
│   ├── weather_parse.h        weather JSON parser
│   ├── hijri.h                Hijri date calculation
│   └── wifi_config.h          optional Wi-Fi defaults
├── tests/                     host tests for the parsers
├── docs/                      hardware, SD card, controls, configuration
└── .github/                   issue forms, pull request template, workflows
```

The code uses two processor cores. Core 1 runs the screen, buttons, power and the azan check. Core 0 runs Wi-Fi, downloads and MP3 decoding.

## Tests and automation

The parsers do not need the Arduino libraries, so they are tested on a normal computer:

```bash
g++ -std=c++17 -I firmware/QuranPlayer tests/test_parsers.cpp -o test_parsers
./test_parsers
```

GitHub Actions runs these tests on every pull request. A second workflow compiles the firmware with Arduino CLI. It can be started by hand from the **Actions** tab.

## Known limitations

- The battery does not last long (see [Power and battery](#power-and-battery)).
- The built-in speaker is tiny. A larger speaker on the MX1.25 header sounds much better.
- The clock needs Wi-Fi after every restart.
- The Hijri date uses a tabular calculation, so it can differ by one day from moon sighting.
- A very high volume setting can crackle.
- The firmware has only been tested on one board.
- Weather and prayer times are downloaded over HTTPS without checking the server certificate, to keep the code small.

## Roadmap ideas

- Night sleep mode that wakes for the Fajr azan.
- Resume position inside a long lecture.
- Two saved Wi-Fi networks.
- A larger speaker and a battery guide.

Ideas and pull requests are welcome.

## Audio files and disclaimers

- This repository contains **no audio**. Recitations and lectures belong to their reciters, scholars and publishers. Use only audio you are allowed to use, and put it on your own SD card. The azan file is also yours to provide.
- No mosque address is included. Set your own in `PRAYER_TIMES_URL_FMT`, and check that the mosque publishes the file for public use.
- Prayer times come from the mosque's own timetable. Always check them against your mosque, and do not rely on this device alone for religious duties.
- This is a personal learning project, provided as it is, without warranty. It is not affiliated with Waveshare, Espressif, Anthropic or any mosque or publisher.

## Contributing and security

Ideas, bug reports and pull requests are welcome. Please read [CONTRIBUTING.md](CONTRIBUTING.md) and the [Code of Conduct](CODE_OF_CONDUCT.md). Report security problems privately, as described in [SECURITY.md](SECURITY.md).

## Credits

- Inspired by Ahsan Ayaz, [Code with Ahsan](https://blog.codewithahsan.dev/).
- Board by Waveshare.
- Audio decoding with the [ESP8266Audio](https://github.com/earlephilhower/ESP8266Audio) library by Earle F. Philhower, III.
- Weather data from [Open-Meteo](https://open-meteo.com/).
- Quran streaming fallback from the [Islamic Network audio CDN](https://islamic.network/).
- Built with Claude Code and the Arduino IDE.

## License

The code in this repository is released under the [MIT License](LICENSE).

The ESP8266Audio library is licensed separately (GPL-3.0). If you distribute compiled firmware that includes it, the terms of that licence apply to the compiled firmware.
