# Configuration

All settings are constants in the sketch. Open `firmware/QuranPlayer/QuranPlayer.ino` and use the editor's search (Ctrl+F) to find them.

## Welcome screen name

Search for `WELCOME_L1`. The three lines `WELCOME_L1`, `WELCOME_L2` and `WELCOME_L3` are shown on the start-up screen. Use capital letters and keep each line short.

## Mosque prayer times

The player downloads one JSON file per month from the mosque's website and saves a copy on the SD card.

**You must set this before the azan can work.** Search for `PRAYER_TIMES_URL_FMT` and replace the placeholder address with your mosque's file. Keep the `%04d` (year) and `%02d` (month) parts. Check that the mosque publishes the file for public use.

The parser expects one object per day with these fields (times as `HH:MM`):

```json
{
  "date": "2026-12-20",
  "day": "Sun",
  "fajr":    { "start": "06:25", "jamaat": "06:45" },
  "sunrise": "08:06",
  "dhuhr":   { "start": "12:06", "jamaat": "12:30" },
  "asr":     { "start": "14:10", "jamaat": "14:30" },
  "maghrib": { "start": "16:00", "jamaat": "16:00" },
  "isha":    { "start": "17:35", "jamaat": "18:00" }
}
```

If your mosque publishes a different format, change `azan_parse.h`.

## Weather location

Search for `WX_LAT` and `WX_LON` and set your latitude and longitude. Weather comes from Open-Meteo and needs no account or key.

## Time zone

The clock is set from the internet (NTP) with the UK time zone. To use another zone, change the `TZ_UK` text. The default is `GMT0BST,M3.5.0/1,M10.5.0`.

## Hijri date

Search for `HIJRI_ADJUST`. Set it to `1` or `-1` if the Islamic date on the screen differs from your local moon sighting.

## Volume and power

- `VOL_LEVELS` lists the volume steps and `volIdx` is the default step.
- `KEEP_AWAKE_FOR_AZAN` keeps the board awake so the azan always plays. Set it to `false` to let the board switch itself off after 15 minutes idle on battery. The azan will not play while it is off.

## Wi-Fi

Normally you set Wi-Fi from your phone (see [controls.md](controls.md)). For development you can also create a file `firmware/QuranPlayer/wifi_secrets.h`:

```cpp
#define DEFAULT_WIFI_SSID_VALUE "your-network"
#define DEFAULT_WIFI_PASS_VALUE "your-password"
```

This file is listed in `.gitignore`, so it is never committed.
