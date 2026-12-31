# Security policy

## Supported versions

Only the latest release and the `main` branch are supported.

## Reporting a problem

Please **do not** open a public issue for a security problem.

Use GitHub's private reporting: open the **Security** tab of this repository and choose **Report a vulnerability**. Include what you found, how to reproduce it, and which version you used.

This is a personal project, so please be patient. I will answer as soon as I can.

## Things to keep in mind when you use this project

- Never commit Wi-Fi passwords. Use `wifi_secrets.h` (it is ignored by git) or the on-device setup page.
- The firmware downloads the prayer times and the weather over HTTPS without checking the server certificate, to keep the code small. This is fine for public timetable and weather data, but do not reuse that code for anything private.
- The Wi-Fi setup hotspot has no password and is only active while you hold the setup buttons.
