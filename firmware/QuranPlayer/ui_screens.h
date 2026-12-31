#pragma once
#include <string.h>
#include <stdio.h>
#include "quran_ui.h"

// New screens: Welcome, Main Menu, Dr Israr, Tasbih, Prayer placeholder, Volume overlay.
// Uses only EpdCanvas drawing calls so it also compiles in the PC simulator.

namespace Screens {

static inline int textW(const char* s, int scale) {
    int n = (int)strlen(s);
    return n > 0 ? n * 6 * scale - scale : 0;
}

static inline void textCentered(EpdCanvas& c, const char* s, int cx, int y, int scale, bool black = true) {
    c.drawAscii(s, cx - textW(s, scale) / 2, y, scale, black);
}

static inline void drawTopBar(EpdCanvas& c, const char* label, bool sd, bool wifi, int batteryPct) {
    c.drawAscii(label, 18, 18, 1, true);
    if (sd)        c.drawAscii("SD", 132, 19, 1, true);
    else if (wifi) QuranUI::drawWifiIcon(c, 139, 23);
    QuranUI::drawBatteryIcon(c, 154, 17, batteryPct);
}

// Same play / pause / loading / error control as the Quran card (cx=100, cy=169)
static inline void drawPlayControl(EpdCanvas& c, AudioState st, bool isThis) {
    const int cx = 100, cy = 169, r = 18;
    if (st == AUDIO_PLAYING && isThis) {
        c.fillCircle(cx, cy, r, true);
        c.fillRect(cx - 5, cy - 6, 4, 13, false);
        c.fillRect(cx + 2, cy - 6, 4, 13, false);
        QuranUI::drawEqBars(c, 46, cy);
        QuranUI::drawEqBars(c, 136, cy);
    } else if (st == AUDIO_PAUSED && isThis) {
        c.drawCircle(cx, cy, r, true);
        c.drawCircle(cx, cy, r - 1, true);
        c.drawCircle(cx, cy, r - 4, true);
        c.drawPlayTriangle(cx - 4, cy, 12, true);
    } else if (st == AUDIO_CONNECTING && isThis) {
        c.drawCircle(cx, cy, r, true);
        c.drawCircle(cx, cy, r - 1, true);
        c.fillCircle(cx - 7, cy, 2, true);
        c.fillCircle(cx,     cy, 2, true);
        c.fillCircle(cx + 7, cy, 2, true);
    } else if (st == AUDIO_ERROR) {
        c.drawCircle(cx, cy, r, true);
        c.drawCircle(cx, cy, r - 1, true);
        for (int o = -1; o <= 1; o++) {
            c.drawLine(cx - 6 + o, cy - 6, cx + 6 + o, cy + 6, true);
            c.drawLine(cx + 6 + o, cy - 6, cx - 6 + o, cy + 6, true);
        }
    } else {
        c.drawCircle(cx, cy, r, true);
        c.drawCircle(cx, cy, r - 1, true);
        c.drawPlayTriangle(cx - 4, cy, 14, true);
    }
}

static inline void drawWelcome(EpdCanvas& c, const char* l1, const char* l2, const char* l3) {
    c.clearWhite();
    QuranUI::drawMushafFrame(c);
    c.drawOctagon(100, 44, 19, true);
    c.drawOctagon(100, 44, 15, true);
    c.drawHLine(22, 44, 53, true);
    c.drawHLine(125, 44, 53, true);
    c.drawLine(96, 44, 100, 40, true);
    c.drawLine(100, 40, 104, 44, true);
    c.drawLine(104, 44, 100, 48, true);
    c.drawLine(100, 48, 96, 44, true);
    textCentered(c, l1, 100, 80, 2);
    textCentered(c, l2, 100, 102, 2);
    c.drawHLine(36, 130, 128, true);
    textCentered(c, l3, 100, 142, 1);
    // bottom line: speaker icon + title + crescent moon
    {
        const int y = 164;
        // speaker (left)
        c.fillRect(22, y + 2, 3, 5, true);
        c.drawLine(25, y + 2, 29, y - 1, true);
        c.drawLine(25, y + 6, 29, y + 9, true);
        c.drawVLine(29, y - 1, 11, true);
        c.drawVLine(30, y - 1, 11, true);
        c.drawLine(33, y + 1, 33, y + 7, true);
        c.drawLine(35, y - 1, 35, y + 9, true);
        // text
        textCentered(c, "QURAN & AZAN PLAYER", 100, y + 1, 1);
        // crescent moon (right): big black disc minus an offset white disc
        c.fillCircle(171, y + 4, 6, true);
        c.fillCircle(174, y + 2, 5, false);
    }
}

static inline void drawMenu(EpdCanvas& c, const char* const* items, int n, int sel,
                            bool sd, bool wifi, int batteryPct) {
    c.clearWhite();
    QuranUI::drawMushafFrame(c);
    drawTopBar(c, "MENU", sd, wifi, batteryPct);
    const int x = 18, w = 164, h = 28, gap = 4;
    int y = 36;
    for (int i = 0; i < n; i++, y += h + gap) {
        if (i == sel) {
            c.fillRect(x, y, w, h, true);
            c.drawAscii(items[i], x + 10, y + 7, 2, false);
            c.drawPlayTriangle(x + w - 16, y + h / 2, 10, false);
        } else {
            c.drawRect(x, y, w, h, true);
            c.drawAscii(items[i], x + 10, y + 7, 2, true);
        }
    }
    textCentered(c, "BOOT:NEXT  PWR:OPEN", 100, 176, 1);
}

// title looks like "002-AL-BAQARAH [047 TO 074]"  ->  name line + range line
static inline void splitIsrarTitle(const char* title, char* name, size_t nameSz, char* range, size_t rangeSz) {
    const char* p = title;
    while (*p >= '0' && *p <= '9') p++;
    if (*p == '-' || *p == ' ') p++;
    const char* br = p;
    while (*br && *br != '[' && *br != '(') br++;
    size_t nlen = (size_t)(br - p);
    while (nlen > 0 && p[nlen - 1] == ' ') nlen--;
    if (nlen >= nameSz) nlen = nameSz - 1;
    memcpy(name, p, nlen);
    name[nlen] = 0;
    range[0] = 0;
    if (*br) {
        strncpy(range, br, rangeSz - 1);
        range[rangeSz - 1] = 0;
        for (char* q = range; *q; q++) { if (*q == '(') *q = '['; else if (*q == ')') *q = ']'; }
    }
}

static inline void drawIsrarCard(EpdCanvas& c, int idx, int n, const char* title,
                                 AudioState st, bool isThis, bool sd, bool wifi, int batteryPct) {
    c.clearWhite();
    QuranUI::drawMushafFrame(c);
    drawTopBar(c, "DR ISRAR", sd, wifi, batteryPct);

    if (n <= 0) {
        textCentered(c, "NO FILES FOUND", 100, 82, 1);
        textCentered(c, "COPY THE ISRAR FOLDER", 100, 100, 1);
        textCentered(c, "TO THE SD CARD", 100, 112, 1);
        textCentered(c, "PWR HOLD: MENU", 100, 150, 1);
        return;
    }

    char num[12], of[16];
    snprintf(num, sizeof(num), "%d", idx + 1);
    snprintf(of, sizeof(of), "OF %d", n);
    textCentered(c, num, 100, 34, 5);
    textCentered(c, of, 100, 74, 1);
    c.drawHLine(30, 90, 140, true);

    char name[44], range[44];
    splitIsrarTitle(title, name, sizeof(name), range, sizeof(range));
    int scale = (textW(name, 2) <= 168) ? 2 : 1;
    if (strlen(name) > 28) name[28] = 0;
    textCentered(c, name, 100, 100, scale);
    if (range[0]) textCentered(c, range, 100, 100 + (scale == 2 ? 20 : 14), 1);

    c.drawHLine(30, 136, 140, true);
    drawPlayControl(c, st, isThis);
}

static inline void drawTasbih(EpdCanvas& c, int count, bool sd, bool wifi, int batteryPct) {
    c.clearWhite();
    QuranUI::drawMushafFrame(c);
    drawTopBar(c, "TASBIH", sd, wifi, batteryPct);
    char buf[12];
    snprintf(buf, sizeof(buf), "%d", count);
    int scale = (strlen(buf) <= 3) ? 7 : 5;
    textCentered(c, buf, 100, 66, scale);
    c.drawHLine(30, 128, 140, true);
    textCentered(c, "PWR: +1", 100, 140, 1);
    textCentered(c, "BOOT: -1  HOLD: RESET", 100, 154, 1);
    textCentered(c, "PWR HOLD: MENU", 100, 170, 1);
}

static inline void drawPrayerSoon(EpdCanvas& c, bool sd, bool wifi, int batteryPct) {
    c.clearWhite();
    QuranUI::drawMushafFrame(c);
    drawTopBar(c, "PRAYER TIMES", sd, wifi, batteryPct);
    textCentered(c, "COMING", 100, 76, 2);
    textCentered(c, "SOON", 100, 98, 2);
    c.drawHLine(30, 130, 140, true);
    textCentered(c, "PWR HOLD: MENU", 100, 150, 1);
}

// Prayer times table. st[i] / ja[i] are "HH:MM" strings (or "--"); next = row to highlight (-1 none)
static inline void drawPrayerTimes(EpdCanvas& c, const char* const* names, const char* const* st,
                                   const char* const* ja, int next, const char* clockLine,
                                   const char* status, bool sd, bool wifi, int batteryPct) {
    c.clearWhite();
    QuranUI::drawMushafFrame(c);
    drawTopBar(c, "PRAYER TIMES", sd, wifi, batteryPct);
    c.drawAscii("START", 92, 29, 1, true);
    c.drawAscii("JAMAAT", 142, 29, 1, true);
    for (int i = 0; i < 6; i++) {
        int y = 40 + i * 18;
        bool hl = (i == next);
        if (hl) c.fillRect(16, y, 168, 17, true);
        c.drawAscii(names[i], 20, y + 5, 1, !hl);
        c.drawAscii(st[i], 78, y + 2, 2, !hl);
        c.drawAscii(ja[i], 144, y + 5, 1, !hl);
    }
    // clockLine is "HH:MM  DAY DD MON": big time on the left, date on the right
    if (strlen(clockLine) >= 5) {
        char tm[6];
        memcpy(tm, clockLine, 5); tm[5] = 0;
        const char* date = clockLine + 5;
        while (*date == ' ') date++;
        int tw = textW(tm, 3), dw = textW(date, 1);
        int total = tw + 8 + dw;
        int x0 = 100 - total / 2;
        c.drawAscii(tm, x0, 152, 3, true);
        c.drawAscii(date, x0 + tw + 8, 160, 1, true);
    }
    textCentered(c, status, 100, 176, 1);
}

// Prayer times, "hero" layout: the next prayer in very large letters, all five below in a strip.
// next = 0..5 index of the highlighted prayer (-1 none). st[i] = "HH:MM".
static inline void drawPrayerHero(EpdCanvas& c, const char* const* st, int next, const char* heroName,
                                  const char* heroTime, const char* sub, const char* jamaatLine,
                                  const char* sunriseLine, const char* clockLine,
                                  bool sd, bool wifi, int batteryPct) {
    static const int IDX[5] = { 0, 2, 3, 4, 5 };
    static const char* SHORT[5] = { "FAJR", "DHUHR", "ASR", "MAGH", "ISHA" };
    c.clearWhite();
    QuranUI::drawMushafFrame(c);
    drawTopBar(c, "PRAYER TIMES", sd, wifi, batteryPct);
    textCentered(c, heroName, 100, 28, 3);
    int ts = (textW(heroTime, 5) <= 160) ? 5 : 3;
    textCentered(c, heroTime, 100, ts == 5 ? 54 : 62, ts);
    int ss = (textW(sub, 2) <= 160) ? 2 : 1;
    textCentered(c, sub, 100, ss == 2 ? 94 : 98, ss);
    if (jamaatLine && jamaatLine[0]) textCentered(c, jamaatLine, 100, 112, 1);
    c.drawHLine(20, 124, 160, true);
    for (int i = 0; i < 5; i++) {
        int x0 = 18 + i * 33;
        bool hl = (IDX[i] == next);
        if (hl) c.fillRect(x0, 127, 32, 25, true);
        textCentered(c, SHORT[i], x0 + 16, 130, 1, !hl);
        textCentered(c, st[IDX[i]], x0 + 16, 141, 1, !hl);
    }
    if (sunriseLine && sunriseLine[0]) textCentered(c, sunriseLine, 100, 158, 1);
    if (clockLine && clockLine[0])     textCentered(c, clockLine, 100, 172, 1);
}

// Prayer times, all six on one page with big times. vals[i] = "HH:MM". label shown in the top bar.
static inline void drawPrayerList(EpdCanvas& c, const char* const* names, const char* const* vals,
                                  int next, const char* label, bool sd, bool wifi, int batteryPct) {
    c.clearWhite();
    QuranUI::drawMushafFrame(c);
    drawTopBar(c, label, sd, wifi, batteryPct);
    for (int i = 0; i < 6; i++) {
        int y = 29 + i * 24;
        bool hl = (i == next);
        if (hl) c.fillRect(15, y - 1, 170, 23, true);
        c.drawAscii(names[i], 20, y + 7, 1, !hl);
        c.drawAscii(vals[i], 90, y + 1, 3, !hl);
    }
}

// ---------------- Weather icons (drawn with shapes, sz = box size in pixels) ----------------
enum WxKind { WX_CLEAR, WX_PARTLY, WX_CLOUD, WX_FOG, WX_RAIN, WX_SNOW, WX_STORM };

static inline WxKind wxKind(int code) {
    if (code == 0 || code == 1) return WX_CLEAR;
    if (code == 2) return WX_PARTLY;
    if (code == 3) return WX_CLOUD;
    if (code == 45 || code == 48) return WX_FOG;
    if (code >= 71 && code <= 77) return WX_SNOW;
    if (code == 85 || code == 86) return WX_SNOW;
    if (code >= 95) return WX_STORM;
    if (code >= 51) return WX_RAIN;      // drizzle, rain, showers
    return WX_CLOUD;
}

static inline const char* wxText(int code) {
    if (code == 0) return "CLEAR";
    if (code == 1) return "MOSTLY CLEAR";
    if (code == 2) return "PARTLY CLOUDY";
    if (code == 3) return "OVERCAST";
    if (code == 45 || code == 48) return "FOG";
    if (code >= 51 && code <= 57) return "DRIZZLE";
    if (code == 66 || code == 67) return "FREEZING RAIN";
    if (code >= 61 && code <= 65) return "RAIN";
    if (code >= 71 && code <= 77) return "SNOW";
    if (code >= 80 && code <= 82) return "SHOWERS";
    if (code == 85 || code == 86) return "SNOW SHOWERS";
    if (code >= 95) return "THUNDERSTORM";
    return "CLOUDY";
}

// outline cloud inside the box (x,y,sz); shift lets the cloud sit lower in the box
static inline void drawCloud(EpdCanvas& c, int x, int y, int sz, bool filled = false) {
    auto shape = [&](int inset, bool col) {
        c.fillCircle(x + sz * 30 / 100, y + sz * 58 / 100, sz * 18 / 100 - inset, col);
        c.fillCircle(x + sz * 52 / 100, y + sz * 44 / 100, sz * 24 / 100 - inset, col);
        c.fillCircle(x + sz * 76 / 100, y + sz * 60 / 100, sz * 16 / 100 - inset, col);
        c.fillRect(x + sz * 30 / 100, y + sz * 58 / 100, sz * 46 / 100, sz * 18 / 100 - inset, col);
    };
    shape(0, true);
    if (!filled) shape(2, false);
}

static inline void drawSunShape(EpdCanvas& c, int cx, int cy, int r, bool rays) {
    c.fillCircle(cx, cy, r, true);
    if (!rays) return;
    for (int a = 0; a < 8; a++) {
        static const int dx[8] = {1, 1, 0, -1, -1, -1, 0, 1};
        static const int dy[8] = {0, 1, 1, 1, 0, -1, -1, -1};
        int x0 = cx + dx[a] * (r + 3) * (dx[a] && dy[a] ? 7 : 10) / 10;
        int y0 = cy + dy[a] * (r + 3) * (dx[a] && dy[a] ? 7 : 10) / 10;
        int x1 = cx + dx[a] * (r + 3 + r / 2) * (dx[a] && dy[a] ? 7 : 10) / 10;
        int y1 = cy + dy[a] * (r + 3 + r / 2) * (dx[a] && dy[a] ? 7 : 10) / 10;
        c.drawLine(x0, y0, x1, y1, true);
        c.drawLine(x0 + 1, y0, x1 + 1, y1, true);
    }
}

static inline void drawWxIcon(EpdCanvas& c, int code, bool isDay, int x, int y, int sz) {
    WxKind k = wxKind(code);
    int cx = x + sz / 2, cy = y + sz / 2;
    switch (k) {
        case WX_CLEAR:
            if (isDay) {
                drawSunShape(c, cx, cy, sz * 22 / 100, true);
            } else {   // moon
                c.fillCircle(cx, cy, sz * 30 / 100, true);
                c.fillCircle(cx + sz * 14 / 100, cy - sz * 8 / 100, sz * 26 / 100, false);
            }
            break;
        case WX_PARTLY:
            if (isDay) drawSunShape(c, x + sz * 32 / 100, y + sz * 32 / 100, sz * 16 / 100, true);
            else {
                c.fillCircle(x + sz * 32 / 100, y + sz * 32 / 100, sz * 20 / 100, true);
                c.fillCircle(x + sz * 42 / 100, y + sz * 26 / 100, sz * 17 / 100, false);
            }
            // white halo so the cloud sits in front
            c.fillRect(x + sz * 22 / 100, y + sz * 38 / 100, sz * 76 / 100, sz * 44 / 100, false);
            drawCloud(c, x + sz * 6 / 100, y + sz * 10 / 100, sz * 94 / 100);
            break;
        case WX_CLOUD:
            drawCloud(c, x, y, sz);
            break;
        case WX_FOG:
            drawCloud(c, x, y - sz * 8 / 100, sz * 90 / 100);
            for (int i = 0; i < 3; i++) {
                int yy = y + sz * (66 + i * 12) / 100;
                c.fillRect(x + sz * 14 / 100, yy, sz * 72 / 100, 2, true);
            }
            break;
        case WX_RAIN:
        case WX_STORM:
        case WX_SNOW: {
            drawCloud(c, x, y - sz * 10 / 100, sz);
            int by = y + sz * 66 / 100;
            if (k == WX_RAIN) {
                for (int i = 0; i < 3; i++) {
                    int xx = x + sz * (30 + i * 18) / 100;
                    c.drawLine(xx + 3, by, xx - 2, by + sz * 20 / 100, true);
                    c.drawLine(xx + 4, by, xx - 1, by + sz * 20 / 100, true);
                }
            } else if (k == WX_SNOW) {
                for (int i = 0; i < 3; i++) {
                    int xx = x + sz * (30 + i * 18) / 100;
                    c.fillCircle(xx, by + 3 + (i % 2) * 6, 2, true);
                }
            } else {   // lightning bolt
                int bx = x + sz * 46 / 100;
                c.drawLine(bx + 4, by - 2, bx - 3, by + 8, true);
                c.drawLine(bx - 3, by + 8, bx + 3, by + 8, true);
                c.drawLine(bx + 3, by + 8, bx - 4, by + 20, true);
                c.drawLine(bx + 5, by - 2, bx - 2, by + 8, true);
                c.drawLine(bx + 4, by + 8, bx - 3, by + 20, true);
            }
            break;
        }
    }
}

static inline void drawDegreeC(EpdCanvas& c, int x, int y, int scale) {
    c.drawCircle(x + 2, y + 2, 2, true);
    c.drawCircle(x + 2, y + 2, 3, true);
    c.drawAscii("C", x + 8, y, scale, true);
}

// TODAY page 1: big clock, date, Hijri date, weather now
static inline void drawToday(EpdCanvas& c, const char* tm, const char* date, const char* hijri,
                             bool wxValid, int temp, int code, bool isDay, int hi, int lo, int rain,
                             bool sd, bool wifi, int batteryPct) {
    c.clearWhite();
    QuranUI::drawMushafFrame(c);
    drawTopBar(c, "TODAY", sd, wifi, batteryPct);
    textCentered(c, tm, 100, 30, 5);
    textCentered(c, date, 100, 72, 2);
    int hs = (textW(hijri, 2) <= 158) ? 2 : 1;
    textCentered(c, hijri, 100, hs == 2 ? 91 : 94, hs);
    c.drawHLine(24, 110, 152, true);
    if (wxValid) {
        drawWxIcon(c, code, isDay, 20, 116, 50);
        char t[8];
        snprintf(t, sizeof(t), "%d", temp);
        int tw = textW(t, 4);
        c.drawAscii(t, 80, 118, 4, true);
        drawDegreeC(c, 80 + tw + 4, 118, 2);
        textCentered(c, wxText(code), 128, 152, 1);
        char l[40];
        snprintf(l, sizeof(l), "HIGH %d  LOW %d  RAIN %d%%", hi, lo, rain);
        textCentered(c, l, 100, 171, 1);
    } else {
        textCentered(c, "WEATHER: WAITING", 100, 132, 1);
        textCentered(c, "FOR WI-FI", 100, 146, 1);
    }
}

// TODAY page 2: 3-day forecast + indoor sensor
static inline void drawForecast(EpdCanvas& c, const char* const* names, const int* codes, const int* hi,
                                const int* lo, const int* rain, bool valid, bool inOk, float inT, float inH,
                                bool sd, bool wifi, int batteryPct) {
    c.clearWhite();
    QuranUI::drawMushafFrame(c);
    drawTopBar(c, "FORECAST", sd, wifi, batteryPct);
    if (!valid) {
        textCentered(c, "WEATHER: WAITING", 100, 90, 1);
        textCentered(c, "FOR WI-FI", 100, 104, 1);
    } else {
        for (int i = 0; i < 3; i++) {
            int y = 32 + i * 38;
            c.drawAscii(names[i], 20, y + 11, 2, true);
            drawWxIcon(c, codes[i], true, 82, y + 3, 30);
            char hl[16], r[12];
            snprintf(hl, sizeof(hl), "%d/%d", hi[i], lo[i]);
            snprintf(r, sizeof(r), "RAIN %d%%", rain[i]);
            c.drawAscii(hl, 116, y + 4, 2, true);
            c.drawAscii(r, 116, y + 23, 1, true);
            if (i < 2) c.drawHLine(20, y + 36, 160, true);
        }
    }
    c.drawHLine(20, 146, 160, true);
    textCentered(c, "INDOOR", 100, 150, 1);
    char b[24];
    if (inOk) snprintf(b, sizeof(b), "%.1fC  %d%%", inT, (int)(inH + 0.5f));
    else      snprintf(b, sizeof(b), "--");
    textCentered(c, b, 100, 162, 2);
}

static inline void drawVolumeOverlay(EpdCanvas& c, int level, int levels) {
    const int x = 26, y = 70, w = 148, h = 62;
    c.fillRect(x, y, w, h, false);
    c.drawRect(x, y, w, h, true);
    c.drawRect(x + 1, y + 1, w - 2, h - 2, true);
    textCentered(c, "VOLUME", 100, y + 11, 2);
    const int segW = 12, gap = 3;
    int total = levels * segW + (levels - 1) * gap;
    int sx = 100 - total / 2;
    for (int i = 0; i < levels; i++) {
        int bx = sx + i * (segW + gap);
        if (i <= level) c.fillRect(bx, y + 36, segW, 14, true);
        else            c.drawRect(bx, y + 36, segW, 14, true);
    }
}

} // namespace Screens
