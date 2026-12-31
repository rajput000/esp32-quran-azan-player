# Changelog

All notable changes to this project are written here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

## [1.0.0] - 2026-12-31

First public version.

### Added

- Start-up welcome screen and a menu (Quran, lectures, prayer times, today).
- Quran player from the SD card, with Wi-Fi streaming as a fallback.
- Lecture player from the SD card, with titles from a text file.
- Azan at the start of each prayer, from the local mosque's monthly JSON timetable, cached on the SD card.
- Prayer times screen with all five prayers and sunrise, and a page for jamaat times.
- Today screen with a large clock, Gregorian and Hijri dates, weather, and a 3-day forecast with indoor temperature and humidity.
- Two-button volume control (double-tap), menu navigation and power control.
- Wi-Fi setup page through a hotspot.
- Host tests for the prayer-times parser, the weather parser and the Hijri date.
