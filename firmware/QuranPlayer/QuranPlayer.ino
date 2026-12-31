#include <Arduino.h>
#include <Wire.h>
#include <SD_MMC.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <driver/rtc_io.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>

#include <AudioFileSourceBuffer.h>
#include <AudioGeneratorMP3.h>

#include "arabic_epd_assets.h"
#include "epd_1in54.h"
#include "quran_ui.h"
#include "ui_screens.h"
#include "azan_parse.h"
#include "weather_parse.h"
#include "hijri.h"
#include "es8311_audio.h"
#include "wifi_config.h"

// Official Waveshare ESP32-S3-ePaper-1.54 Board Pins
static constexpr int PIN_VBAT_HOLD = 17; // ACTIVE HIGH: must stay HIGH on battery
static constexpr int PIN_BTN_BOOT  = 0;  // ACTIVE LOW
static constexpr int PIN_BTN_PWR   = 18; // ACTIVE LOW
static constexpr int PIN_BAT_ADC   = 4;  // 1:1 battery divider (Vbat = 2 * Vadc)
static constexpr int PIN_LED       = 3;  // Keep OFF
static constexpr int PIN_SD_CLK    = 39;
static constexpr int PIN_SD_CMD    = 41;
static constexpr int PIN_SD_D0     = 40;

Epd1in54 epd;
Preferences prefs;

// Shared state between Core 1 (UI / Buttons) and Core 0 (Audio / Wi-Fi)
static volatile AudioState audioState = AUDIO_IDLE;
volatile bool audioPaused = false;
volatile bool abortAudioFlag = false;
static volatile int playingSurah = -1;
static volatile bool uiDirty = false;
static volatile bool sdReady = false;
static volatile bool wifiConnected = false;
static volatile bool audioTaskIdle = true;

enum AudioCmd { CMD_NONE = 0, CMD_PLAY = 1, CMD_STOP = 2, CMD_WIFI_RECONNECT = 3, CMD_PAUSE_TASK = 4 };
static volatile AudioCmd pendingCmd = CMD_NONE;
static volatile int pendingSurahIdx = 0;
static volatile int pendingKind = 0;   // 0 = Quran Surah, 1 = Dr Israr part
static volatile int playingKind = 0;
static volatile bool volDirty = false;

// UI state (Core 1)
static int currentSurah = 0; // 0..113 (persisted in NVS)

// ---- Start-up menu, Dr Israr, Tasbih, volume ----
enum UiMode { M_WELCOME = 0, M_MENU, M_QURAN, M_ISRAR, M_TODAY, M_PRAYER };
static UiMode uiMode = M_WELCOME;
static int menuSel = 0;
static const char* MENU_ITEMS[4] = { "QURAN", "DR ISRAR", "PRAYER TIMES", "TODAY" };
static constexpr int MENU_N = 4;

// Button types (kept near the top so the Arduino IDE can see them)
struct Btn {
    int pin;
    bool prev = false;
    bool l1 = false, l2 = false;
    bool pend = false;
    uint32_t downAt = 0, tapAt = 0;
};
enum BtnEv { EV_NONE = 0, EV_TAP, EV_DOUBLE, EV_LONG1, EV_LONG2 };

// Change these 3 lines to change the welcome screen text (capital letters look best)
static const char* WELCOME_L1 = "MUHAMMAD";
static const char* WELCOME_L2 = "ZEESHAN";
static const char* WELCOME_L3 = "ASSALAMU ALAIKUM";

static int israrIdx = 0;      // 0..israrCount-1  (file /israr/NNN.mp3 with NNN = idx+1)
static int israrCount = 0;
static char israrTitle[150][44];
static int tasbihCount = 0;

static constexpr int VOL_N = 8;
static const float VOL_LEVELS[VOL_N] = { 0.50f, 0.75f, 1.00f, 1.25f, 1.50f, 1.70f, 1.85f, 2.00f };
static int volIdx = 5;
static uint32_t volOverlayUntil = 0;
static uint32_t welcomeUntil = 0;

// ---- Prayer times / Azan ----
static const char* PRAYER_NAMES[6] = { "FAJR", "SUNRISE", "DHUHR", "ASR", "MAGHRIB", "ISHA" };
static volatile bool timeValid = false;   // true once the clock was set from the internet
static volatile bool ptReady = false;     // true when today's times are loaded
static volatile int  ptDayKey = 0;        // yyyymmdd the loaded times belong to
static int ptStart[6] = { -1, -1, -1, -1, -1, -1 };   // minutes since midnight
static int ptJamaat[6] = { -1, -1, -1, -1, -1, -1 };
static int lastAzanKey = 0;               // dayKey*10 + prayer index (so each azan plays once)
static int lastDrawnMinute = -1;
// ---- Today screen: weather + Hijri date ----
static const float WX_LAT = 51.4543f;     // Reading, UK  (change for another town)
static const float WX_LON = -0.9781f;
static const int   HIJRI_ADJUST = 0;      // -1 or +1 if the Hijri date is a day off
static volatile bool wxOk = false;
static float wxTemp = 0; static int wxCode = 0, wxIsDay = 1;
static float wxHi[3], wxLo[3]; static int wxDCode[3], wxRain[3];
static volatile bool wxRefreshNow = false;
static int prayerPage = 0;                // 0 = start times, 1 = jamaat times
static int todayPage = 0;                 // 0 = clock+weather, 1 = forecast
static bool inOk = false; static float inTemp = 0, inHum = 0;   // indoor sensor (SHTC3)
static const bool KEEP_AWAKE_FOR_AZAN = true;   // false = switch off after 15 min idle on battery
static const char* TZ_UK = "GMT0BST,M3.5.0/1,M10.5.0";   // UK time incl. summer time

static int dayKeyOf(const struct tm& t) {
    return (t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday;
}
static int batteryPct = 100;
static uint32_t lastBatteryPoll = 0;
static uint32_t lastActivityMs = 0;
static bool idleOffChecked = false;
static uint32_t errorClearAt = 0;
static constexpr uint32_t IDLE_AUTO_OFF_MS = 15UL * 60UL * 1000UL; // 15 min idle -> battery off (stays awake on USB)

// Wi-Fi config & On-Device Setup Portal
static String wifiSsid = DEFAULT_WIFI_SSID;
static String wifiPass = DEFAULT_WIFI_PASS;
static bool wifiPortalActive = false;
static WebServer* portalServer = nullptr;
static DNSServer* portalDns = nullptr;
static String portalSavedSsid = "";
static String portalSavedPass = "";
static bool portalGotCreds = false;

// ------------------------------------------------------------
// Fast HTTP Stream Source with Instant ID3v2 Skip (Core 0)
// ------------------------------------------------------------
class AudioFileSourceFastHTTP : public AudioFileSource {
public:
    AudioFileSourceFastHTTP() = default;
    ~AudioFileSourceFastHTTP() override { close(); }

    bool open(const char* url) override {
        close();
        if (abortAudioFlag) return false;
        savedUrl = url;

        uint32_t startOffset = 0;
        {
            WiFiClient probeClient;
            HTTPClient probeHttp;
            probeHttp.setConnectTimeout(4000);
            probeHttp.setTimeout(4000);
            if (probeHttp.begin(probeClient, savedUrl)) {
                probeHttp.addHeader("Range", "bytes=0-9");
                int code = probeHttp.GET();
                if (code == HTTP_CODE_PARTIAL_CONTENT || code == HTTP_CODE_OK) {
                    WiFiClient* st = probeHttp.getStreamPtr();
                    uint8_t hdr[10] = {};
                    int got = 0;
                    uint32_t t0 = millis();
                    while (got < 10 && !abortAudioFlag && (millis() - t0) < 2500) {
                        int av = st->available();
                        if (av > 0) {
                            int n = st->read(hdr + got, min(av, 10 - got));
                            if (n > 0) got += n;
                        } else {
                            vTaskDelay(pdMS_TO_TICKS(5));
                        }
                    }
                    if (got == 10 && hdr[0] == 'I' && hdr[1] == 'D' && hdr[2] == '3') {
                        uint32_t id3Len = ((uint32_t)(hdr[6] & 0x7F) << 21) |
                                          ((uint32_t)(hdr[7] & 0x7F) << 14) |
                                          ((uint32_t)(hdr[8] & 0x7F) << 7)  |
                                           (uint32_t)(hdr[9] & 0x7F);
                        startOffset = 10 + id3Len;
                    }
                }
                probeHttp.end();
            }
        }
        if (abortAudioFlag) return false;
        return openFromOffset(startOffset);
    }

    uint32_t read(void* data, uint32_t len) override { return readImpl(data, len, false); }
    uint32_t readNonBlock(void* data, uint32_t len) override { return readImpl(data, len, true); }
    bool seek(int32_t, int) override { return false; }
    bool close() override { http.end(); opened = false; return true; }
    bool isOpen() override { return opened && http.connected(); }
    uint32_t getSize() override { return totalLen; }
    uint32_t getPos() override { return pos; }

private:
    WiFiClient client;
    HTTPClient http;
    String savedUrl;
    bool opened = false;
    uint32_t baseOffset = 0, totalLen = 0, pos = 0;

    bool openFromOffset(uint32_t offset) {
        http.end();
        http.setConnectTimeout(5000);
        http.setTimeout(5000);
        if (!http.begin(client, savedUrl)) return false;
        if (offset > 0) {
            char rng[40];
            snprintf(rng, sizeof(rng), "bytes=%u-", offset);
            http.addHeader("Range", rng);
        }
        int code = http.GET();
        if (code != HTTP_CODE_OK && code != HTTP_CODE_PARTIAL_CONTENT) {
            http.end();
            return false;
        }
        baseOffset = offset;
        pos = 0;
        int sz = http.getSize();
        totalLen = (sz > 0) ? (uint32_t)sz : 0;
        opened = true;
        return true;
    }

    uint32_t readImpl(void* data, uint32_t len, bool nonBlock) {
        if (!opened || abortAudioFlag) return 0;
        if (totalLen > 0 && pos >= totalLen) return 0;
        if (totalLen > 0 && len > (totalLen - pos)) len = totalLen - pos;

        WiFiClient* st = http.getStreamPtr();
        if (!st) return 0;
        if (!nonBlock) {
            uint32_t t0 = millis();
            while (st->available() == 0 && !abortAudioFlag) {
                if (!http.connected() || (millis() - t0) > 4000) {
                    if (!abortAudioFlag && openFromOffset(baseOffset + pos)) {
                        st = http.getStreamPtr();
                        t0 = millis();
                        continue;
                    }
                    return 0;
                }
                vTaskDelay(pdMS_TO_TICKS(5));
            }
        }
        if (abortAudioFlag) return 0;
        int av = st->available();
        if (av <= 0) return 0;
        int toRead = (av < (int)len) ? av : (int)len;
        int got = st->read(reinterpret_cast<uint8_t*>(data), toRead);
        if (got > 0) { pos += got; return (uint32_t)got; }
        return 0;
    }
};

// Simple SD_MMC file source for 1-bit microSD playback (/surahs/001.mp3 .. 114.mp3)
class AudioFileSourceSDMMC : public AudioFileSource {
public:
    explicit AudioFileSourceSDMMC(const char* path) { open(path); }
    ~AudioFileSourceSDMMC() override { close(); }
    bool open(const char* path) override { close(); f = SD_MMC.open(path, FILE_READ); return (bool)f; }
    uint32_t read(void* data, uint32_t len) override {
        if (!f || abortAudioFlag) return 0;
        return f.read(reinterpret_cast<uint8_t*>(data), len);
    }
    bool seek(int32_t pos, int dir) override {
        if (!f) return false;
        if (dir == SEEK_SET) return f.seek(pos);
        if (dir == SEEK_CUR) return f.seek(f.position() + pos);
        if (dir == SEEK_END) return f.seek(f.size() + pos);
        return false;
    }
    bool close() override { if (f) f.close(); return true; }
    bool isOpen() override { return (bool)f; }
    uint32_t getSize() override { return f ? f.size() : 0; }
    uint32_t getPos() override { return f ? f.position() : 0; }
private:
    File f;
};

// ------------------------------------------------------------
// Helpers: Battery, NVS, Wi-Fi
// ------------------------------------------------------------
static int readBatteryPercent() {
    uint32_t sumMv = 0;
    for (int i = 0; i < 8; i++) sumMv += analogReadMilliVolts(PIN_BAT_ADC);
    int vbatMv = (int)((sumMv / 8) * 2); // 1:1 voltage divider on GPIO 4
    int pct = (vbatMv - 3300) * 100 / (4120 - 3300);
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    return pct;
}

static void saveStateToNvs() {
    prefs.begin("qpaper", false);
    prefs.putInt("surah", currentSurah);
    prefs.putInt("israr", israrIdx);
    prefs.putInt("vol", volIdx);
    prefs.putInt("tasbih", tasbihCount);
    prefs.end();
}

static void loadStateAndWifi() {
    prefs.begin("qpaper", true);
    int savedSurah = prefs.getInt("surah", 0);
    if (savedSurah >= 0 && savedSurah < 114) currentSurah = savedSurah;
    israrIdx = prefs.getInt("israr", 0);
    int v = prefs.getInt("vol", 5);
    if (v >= 0 && v < VOL_N) volIdx = v;
    tasbihCount = prefs.getInt("tasbih", 0);
    String s = prefs.getString("ssid", "");
    String p = prefs.getString("pass", "");
    prefs.end();
    if (s.length() > 0) { wifiSsid = s; wifiPass = p; }

    if (sdReady && SD_MMC.exists("/wifi.txt")) {
        File f = SD_MMC.open("/wifi.txt", FILE_READ);
        if (f) {
            String s1 = f.readStringUntil('\n');
            String s2 = f.readStringUntil('\n');
            f.close();
            s1.trim(); s2.trim();
            if (s1.length() > 0) { wifiSsid = s1; wifiPass = s2; }
        }
    }
}

static void loadIsrarTitles() {
    israrCount = 0;
    if (!sdReady || !SD_MMC.exists("/israr/titles.txt")) return;
    File f = SD_MMC.open("/israr/titles.txt", FILE_READ);
    if (!f) return;
    while (f.available() && israrCount < 148) {
        String line = f.readStringUntil('\n');
        line.trim();
        if (line.length() < 5) continue;
        int bar = line.indexOf('|');
        String t = (bar >= 0) ? line.substring(bar + 1) : line;
        strncpy(israrTitle[israrCount], t.c_str(), 43);
        israrTitle[israrCount][43] = 0;
        israrCount++;
    }
    f.close();
    if (israrIdx < 0 || israrIdx >= israrCount) israrIdx = 0;
}

static void saveWifiToNvs(const String& ssid, const String& pass) {
    wifiSsid = ssid;
    wifiPass = pass;
    prefs.begin("qpaper", false);
    prefs.putString("ssid", ssid);
    prefs.putString("pass", pass);
    prefs.end();
}

static String htmlEscape(const String& in) {
    String out;
    for (size_t i = 0; i < in.length(); i++) {
        char c = in[i];
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else out += c;
    }
    return out;
}

static void configureWifiCountrySE() {
    wifi_country_t se = {};
    memcpy(se.cc, "SE", 2);
    se.schan = 1;
    se.nchan = 13;
    se.policy = WIFI_COUNTRY_POLICY_MANUAL;
    esp_wifi_set_country(&se);
}

static String resolveTargetSsid() {
    auto norm = [](String s) {
        s.replace("\xE2\x80\x99", "");
        s.replace("\xE2\x80\x98", "");
        s.replace("'", "");
        s.replace(" ", "");
        s.toLowerCase();
        return s;
    };
    String want = norm(wifiSsid);
    configureWifiCountrySE();
    int n = WiFi.scanNetworks();
    String matched = wifiSsid;
    for (int i = 0; i < n; i++) {
        String ssid = WiFi.SSID(i);
        if (norm(ssid) == want) { matched = ssid; break; }
    }
    WiFi.scanDelete();
    return matched;
}

static bool ensureWifiConnected() {
    if (WiFi.status() == WL_CONNECTED) { wifiConnected = true; return true; }
    if (wifiSsid.length() == 0) return false;
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    String target = resolveTargetSsid();
    if (abortAudioFlag) return false;
    WiFi.begin(target.c_str(), wifiPass.c_str());
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - t0) < 10000 && !abortAudioFlag) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    bool ok = (WiFi.status() == WL_CONNECTED);
    wifiConnected = ok;
    uiDirty = true;
    return ok;
}

// ------------------------------------------------------------
// Prayer times: download (HTTPS) -> SD cache -> parse -> today's times
// ------------------------------------------------------------
// SET THIS to your own mosque's monthly timetable file. %04d is the year and %02d the month.
// The file must follow the format described in docs/configuration.md.
static const char* PRAYER_TIMES_URL_FMT = "https://YOUR-MOSQUE-WEBSITE.example/prayer-times-%04d-%02d.json";

static bool downloadMonth(int y, int m, String& out) {
    if (WiFi.status() != WL_CONNECTED) return false;
    char url[110];
    snprintf(url, sizeof(url), PRAYER_TIMES_URL_FMT, y, m);
    WiFiClientSecure cl;
    cl.setInsecure();                 // personal project: no certificate pinning
    HTTPClient http;
    http.setTimeout(12000);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    if (!http.begin(cl, url)) return false;
    int code = http.GET();
    bool ok = false;
    if (code == 200) {
        out = http.getString();
        ok = out.indexOf("prayer_times") >= 0;
    }
    Serial.printf("[azan] GET %s -> %d ok=%d\n", url, code, ok);
    http.end();
    return ok;
}

// preferFresh: try the website first (new day), fall back to the SD copy
static bool getMonthJson(int y, int m, String& js, bool preferFresh) {
    char path[32];
    snprintf(path, sizeof(path), "/azan/pt-%04d-%02d.json", y, m);
    if (preferFresh && downloadMonth(y, m, js)) {
        if (sdReady) { File f = SD_MMC.open(path, FILE_WRITE); if (f) { f.print(js); f.close(); } }
        return true;
    }
    if (sdReady && SD_MMC.exists(path)) {
        File f = SD_MMC.open(path, FILE_READ);
        if (f) { js = f.readString(); f.close(); if (js.indexOf("prayer_times") >= 0) return true; }
    }
    if (!preferFresh && downloadMonth(y, m, js)) {
        if (sdReady) { File f = SD_MMC.open(path, FILE_WRITE); if (f) { f.print(js); f.close(); } }
        return true;
    }
    return false;
}

// Runs on Core 0 when nothing is playing: sets the clock and loads today's times.
static void azanMaintain() {
    static uint32_t nextTry = 0, lastNtp = 0, lastPrefetchKey = 0;
    if (wifiSsid.length() == 0) return;
    uint32_t ms = millis();
    if ((int32_t)(ms - nextTry) < 0) return;

    struct tm tmv;
    bool needNtp = !timeValid || (ms - lastNtp) > 6UL * 3600UL * 1000UL;
    bool needDay = false;
    if (timeValid) {
        time_t t = time(nullptr); localtime_r(&t, &tmv);
        needDay = (dayKeyOf(tmv) != ptDayKey);
    }
    if (!needNtp && !needDay) {
        // Near month end: quietly save next month's file on the SD card
        if (timeValid && tmv.tm_mday >= 24 && sdReady && lastPrefetchKey != (uint32_t)ptDayKey) {
            lastPrefetchKey = ptDayKey;
            int ny = tmv.tm_year + 1900, nm = tmv.tm_mon + 2;
            if (nm > 12) { nm = 1; ny++; }
            char path[32];
            snprintf(path, sizeof(path), "/azan/pt-%04d-%02d.json", ny, nm);
            if (!SD_MMC.exists(path) && ensureWifiConnected()) { String js; getMonthJson(ny, nm, js, true); }
        }
        return;
    }
    if (!ensureWifiConnected()) { nextTry = ms + 300000; return; }

    if (needNtp) {
        configTzTime(TZ_UK, "pool.ntp.org", "time.google.com");
        uint32_t t0 = millis();
        while (time(nullptr) < 1700000000 && (millis() - t0) < 8000 && pendingCmd == CMD_NONE)
            vTaskDelay(pdMS_TO_TICKS(100));
        if (time(nullptr) < 1700000000) { nextTry = ms + 60000; return; }
        timeValid = true;
        lastNtp = millis();
        Serial.println("[azan] clock set from internet");
    }
    if (pendingCmd != CMD_NONE) return;

    time_t t = time(nullptr); localtime_r(&t, &tmv);
    int key = dayKeyOf(tmv);
    if (key != ptDayKey) {
        String js;
        int st[6], ja[6];
        bool ok = getMonthJson(tmv.tm_year + 1900, tmv.tm_mon + 1, js, true) &&
                  AzanParse::parseDay(js.c_str(), tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday, st, ja);
        if (ok) {
            for (int i = 0; i < 6; i++) { ptStart[i] = st[i]; ptJamaat[i] = ja[i]; }
            ptDayKey = key;
            ptReady = true;
            uiDirty = true;
            Serial.printf("[azan] loaded %d: fajr %02d:%02d dhuhr %02d:%02d asr %02d:%02d maghrib %02d:%02d isha %02d:%02d\n",
                key, st[0]/60, st[0]%60, st[2]/60, st[2]%60, st[3]/60, st[3]%60, st[4]/60, st[4]%60, st[5]/60, st[5]%60);
        } else {
            Serial.println("[azan] could not load today's times");
            ptReady = false;
            nextTry = ms + 120000;
        }
    }
}

// Weather from Open-Meteo (free, no key). Runs on Core 0 when nothing is playing.
static void weatherMaintain() {
    static uint32_t nextTry = 0;
    if (!timeValid || wifiSsid.length() == 0) return;
    uint32_t ms = millis();
    if (!wxRefreshNow && (int32_t)(ms - nextTry) < 0) return;
    wxRefreshNow = false;
    if (!ensureWifiConnected()) { nextTry = ms + 300000; return; }
    char url[300];
    snprintf(url, sizeof(url),
        "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
        "&current=temperature_2m,weather_code,is_day"
        "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"
        "&timezone=Europe%%2FLondon&forecast_days=3", WX_LAT, WX_LON);
    WiFiClientSecure cl;
    cl.setInsecure();
    HTTPClient http;
    http.setTimeout(12000);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    bool ok = false;
    if (http.begin(cl, url)) {
        int code = http.GET();
        if (code == 200) {
            String body = http.getString();
            WeatherParse::Wx w;
            if (WeatherParse::parse(body.c_str(), w)) {
                wxTemp = w.temp; wxCode = w.code; wxIsDay = w.isDay;
                for (int i = 0; i < 3; i++) { wxHi[i] = w.hi[i]; wxLo[i] = w.lo[i]; wxDCode[i] = w.dcode[i]; wxRain[i] = w.rain[i]; }
                wxOk = true;
                ok = true;
                uiDirty = true;
            }
        }
        Serial.printf("[weather] GET -> %d ok=%d\n", code, ok);
        http.end();
    }
    nextTry = ms + (ok ? 1800000UL : 300000UL);
}

// ------------------------------------------------------------
// Dedicated Core 0 Audio & Wi-Fi Task
// ------------------------------------------------------------
static void audioTaskLoop(void*) {
    if (wifiSsid.length() > 0 && ensureWifiConnected()) {
        WiFi.setSleep(true);
    }

    AudioFileSource* src = nullptr;
    AudioFileSourceBuffer* buf = nullptr;
    void* bufMem = nullptr;
    AudioGeneratorMP3* mp3 = nullptr;
    AudioOutputES8311* out = nullptr;

    auto cleanup = [&]() {
        if (mp3) { if (mp3->isRunning()) mp3->stop(); delete mp3; mp3 = nullptr; }
        if (buf) { delete buf; buf = nullptr; }
        if (bufMem) { free(bufMem); bufMem = nullptr; }
        if (src) { delete src; src = nullptr; }
        if (out) { out->stop(); delete out; out = nullptr; }
        if (WiFi.status() == WL_CONNECTED) WiFi.setSleep(true);
        playingSurah = -1;
    };

    for (;;) {
        AudioCmd cmd = pendingCmd;
        if (cmd != CMD_NONE) {
            pendingCmd = CMD_NONE;
            if (cmd == CMD_STOP || cmd == CMD_PAUSE_TASK) {
                cleanup();
                abortAudioFlag = false;
                audioPaused = false;
                if (audioState != AUDIO_IDLE) { audioState = AUDIO_IDLE; uiDirty = true; }
                audioTaskIdle = true;
                if (cmd == CMD_PAUSE_TASK) {
                    while (wifiPortalActive) vTaskDelay(pdMS_TO_TICKS(50));
                }
                continue;
            }
            if (cmd == CMD_WIFI_RECONNECT) {
                cleanup();
                abortAudioFlag = false;
                audioTaskIdle = false;
                WiFi.disconnect(false);
                if (ensureWifiConnected()) WiFi.setSleep(true);
                audioTaskIdle = true;
                continue;
            }
            if (cmd == CMD_PLAY) {
                int idx = pendingSurahIdx;
                int kind = pendingKind;
                cleanup();
                abortAudioFlag = false;
                audioPaused = false;
                audioTaskIdle = false;

                audioState = AUDIO_CONNECTING;
                playingSurah = idx;
                playingKind = kind;
                uiDirty = true;

                char sdPath[40] = "";
                bool ok = false;
                if (kind == 1) {
                    // Dr Israr: /israr/001.mp3 .. (SD card only)
                    if (sdReady && idx >= 0) {
                        snprintf(sdPath, sizeof(sdPath), "/israr/%03d.mp3", idx + 1);
                        if (!SD_MMC.exists(sdPath)) sdPath[0] = '\0';
                    }
                    if (sdPath[0] != '\0') {
                        auto* sdSrc = new AudioFileSourceSDMMC(sdPath);
                        src = sdSrc;
                        ok = sdSrc->isOpen();
                    }
                } else if (kind == 2) {
                    // Azan: /azan/azan.mp3 (same file for every prayer)
                    if (sdReady && SD_MMC.exists("/azan/azan.mp3")) {
                        auto* sdSrc = new AudioFileSourceSDMMC("/azan/azan.mp3");
                        src = sdSrc;
                        ok = sdSrc->isOpen();
                    }
                } else {
                    const SurahMeta& s = SURAHS[idx];
                    // 1. Offline 1-bit SD_MMC first
                    if (sdReady) {
                        snprintf(sdPath, sizeof(sdPath), "/surahs/%03d.mp3", s.number);
                        if (!SD_MMC.exists(sdPath)) {
                            snprintf(sdPath, sizeof(sdPath), "/%03d.mp3", s.number);
                            if (!SD_MMC.exists(sdPath)) sdPath[0] = '\0';
                        }
                    }
                    if (sdPath[0] != '\0') {
                        auto* sdSrc = new AudioFileSourceSDMMC(sdPath);
                        src = sdSrc;
                        ok = sdSrc->isOpen();
                    } else if (ensureWifiConnected() && !abortAudioFlag) {
                        WiFi.setSleep(false);
                        char url[128];
                        snprintf(url, sizeof(url), ALAFASY_URL_FMT, s.number);
                        auto* httpSrc = new AudioFileSourceFastHTTP();
                        src = httpSrc;
                        ok = httpSrc->open(url);
                        if (ok && !abortAudioFlag) {
                            uint32_t bsz = 16384;
                            bufMem = ps_malloc(bsz);
                            if (!bufMem) bufMem = malloc(bsz);
                            if (bufMem) buf = new AudioFileSourceBuffer(src, bufMem, bsz);
                        }
                    }
                }

                if (!ok || abortAudioFlag) {
                    bool ab = abortAudioFlag;
                    cleanup();
                    abortAudioFlag = false;
                    audioState = ab ? AUDIO_IDLE : AUDIO_ERROR;
                    uiDirty = true;
                    audioTaskIdle = true;
                    continue;
                }

                out = new AudioOutputES8311();
                out->SetGain(VOL_LEVELS[volIdx]);
                mp3 = new AudioGeneratorMP3();
                AudioFileSource* feed = buf ? static_cast<AudioFileSource*>(buf) : src;
                if (mp3->begin(feed, out) && !abortAudioFlag) {
                    audioState = AUDIO_PLAYING;
                    uiDirty = true;
                } else {
                    bool ab = abortAudioFlag;
                    cleanup();
                    abortAudioFlag = false;
                    audioState = ab ? AUDIO_IDLE : AUDIO_ERROR;
                    uiDirty = true;
                    audioTaskIdle = true;
                }
                continue;
            }
        }

        if ((audioState == AUDIO_PLAYING || audioState == AUDIO_PAUSED) && mp3) {
            if (volDirty && out) { volDirty = false; out->SetGain(VOL_LEVELS[volIdx]); }
            if (abortAudioFlag) {
                cleanup();
                abortAudioFlag = false;
                audioPaused = false;
                audioState = AUDIO_IDLE;
                uiDirty = true;
                audioTaskIdle = true;
            } else if (audioPaused) {
                if (out) out->setPaused(true);
                if (WiFi.status() == WL_CONNECTED) WiFi.setSleep(true);
                vTaskDelay(pdMS_TO_TICKS(25));
            } else {
                if (WiFi.status() == WL_CONNECTED) WiFi.setSleep(false);
                if (out) out->setPaused(false);
                if (!mp3->isRunning() || !mp3->loop()) {
                    cleanup();
                    abortAudioFlag = false;
                    audioPaused = false;
                    audioState = AUDIO_IDLE;
                    uiDirty = true;
                    audioTaskIdle = true;
                } else {
                    if (buf) buf->loop();
                    taskYIELD();
                }
            }
        } else {
            bool w = (WiFi.status() == WL_CONNECTED);
            if (w != wifiConnected) { wifiConnected = w; uiDirty = true; }
            audioTaskIdle = true;
            if (audioState == AUDIO_IDLE && pendingCmd == CMD_NONE && !wifiPortalActive) { azanMaintain(); if (pendingCmd == CMD_NONE) weatherMaintain(); }
            vTaskDelay(pdMS_TO_TICKS(30));
        }
    }
}

// ------------------------------------------------------------
// 200x200 E-Paper UI Wrappers (shared renderer in include/quran_ui.h)
// ------------------------------------------------------------
static void renderPowerOffCover() {
    QuranUI::drawPowerOffCover(epd);
    epd.flush(true);
}

static void drawSurahCardOnly() {
    QuranUiState ui;
    ui.currentSurah  = currentSurah;
    ui.playingSurah  = (playingKind == 0) ? playingSurah : -1;
    ui.audioState    = audioState;
    ui.sdReady       = sdReady;
    ui.wifiConnected = wifiConnected;
    ui.batteryPct    = batteryPct;
    QuranUI::drawSurahCard(epd, ui);
}

static void renderSurahCard(bool forceFull = false) {
    drawSurahCardOnly();
    epd.flush(forceFull);
}

static void drawPrayerScreen() {
    static char vb[6][8], label[32];
    const char* vp[6];
    for (int i = 0; i < 6; i++) {
        int v = -1;
        if (ptReady) {
            v = (prayerPage == 1 && ptJamaat[i] >= 0) ? ptJamaat[i] : ptStart[i];
        }
        if (v >= 0) snprintf(vb[i], 8, "%02d:%02d", v / 60, v % 60);
        else        snprintf(vb[i], 8, "--:--");
        vp[i] = vb[i];
    }
    int next = -1;
    snprintf(label, sizeof(label), "WAITING FOR TIME");
    if (timeValid) {
        time_t t = time(nullptr); struct tm tmv; localtime_r(&t, &tmv);
        char hm[8];
        strftime(hm, sizeof(hm), "%H:%M", &tmv);
        lastDrawnMinute = tmv.tm_min;
        if (!ptReady || ptDayKey != dayKeyOf(tmv)) {
            snprintf(label, sizeof(label), "%s LOADING", hm);
        } else {
            int nm = tmv.tm_hour * 60 + tmv.tm_min;
            static const int idxs[5] = { 0, 2, 3, 4, 5 };
            for (int k = 0; k < 5; k++) if (ptStart[idxs[k]] > nm) { next = idxs[k]; break; }
            const char* kind = (prayerPage == 1) ? "JAMAAT" : "START";
            if (next >= 0) {
                int d = ptStart[next] - nm;
                if (prayerPage == 1) snprintf(label, sizeof(label), "%s JAMAAT TIMES", hm);
                else                 snprintf(label, sizeof(label), "%s IN %dH%02dM", hm, d / 60, d % 60);
                (void)kind;
            } else {
                snprintf(label, sizeof(label), "%s DONE TODAY", hm);
            }
        }
    }
    if (audioState != AUDIO_IDLE && playingKind == 2 && playingSurah >= 0 && playingSurah < 6) {
        snprintf(label, sizeof(label), "AZAN NOW");
        next = playingSurah;
    }
    Screens::drawPrayerList(epd, PRAYER_NAMES, vp, next, label, sdReady, wifiConnected, batteryPct);
}




// Indoor temperature/humidity: the board's SHTC3 sensor (I2C address 0x70)
static void readIndoor() {
    if (audioState != AUDIO_IDLE) return;
    Wire.beginTransmission(0x70); Wire.write(0x35); Wire.write(0x17);        // wake
    if (Wire.endTransmission() != 0) { inOk = false; return; }
    delay(2);
    Wire.beginTransmission(0x70); Wire.write(0x78); Wire.write(0x66);        // measure (T first)
    if (Wire.endTransmission() != 0) { inOk = false; return; }
    delay(20);
    if (Wire.requestFrom((uint8_t)0x70, (uint8_t)6) != 6) { inOk = false; return; }
    uint8_t b[6];
    for (int i = 0; i < 6; i++) b[i] = Wire.read();
    uint16_t rt = (b[0] << 8) | b[1], rh = (b[3] << 8) | b[4];
    inTemp = -45.0f + 175.0f * rt / 65535.0f;
    inHum = 100.0f * rh / 65535.0f;
    inOk = true;
    Wire.beginTransmission(0x70); Wire.write(0xB0); Wire.write(0x98);        // sleep
    Wire.endTransmission();
}

static void upperStr(char* q) { for (; *q; q++) *q = toupper((unsigned char)*q); }

static void drawTodayScreen() {
    char tm[8] = "--:--", date[24] = "WAITING FOR WI-FI", hij[28] = "";
    struct tm now;
    bool have = timeValid;
    if (have) {
        time_t t = time(nullptr); localtime_r(&t, &now);
        strftime(tm, sizeof(tm), "%H:%M", &now);
        strftime(date, sizeof(date), "%a %d %b", &now);
        upperStr(date);
        int hy, hm, hd;
        Hijri::fromGregorian(now.tm_year + 1900, now.tm_mon + 1, now.tm_mday, HIJRI_ADJUST, hy, hm, hd);
        snprintf(hij, sizeof(hij), "%d %s %d", hd, Hijri::MONTHS[(hm >= 1 && hm <= 12) ? hm - 1 : 0], hy);
        lastDrawnMinute = now.tm_min;
    }
    if (todayPage == 0) {
        Screens::drawToday(epd, tm, date, hij, wxOk, (int)lroundf(wxTemp), wxCode, wxIsDay != 0,
                           (int)lroundf(wxHi[0]), (int)lroundf(wxLo[0]), wxRain[0], sdReady, wifiConnected, batteryPct);
    } else {
        static char dn[3][6];
        const char* np[3]; int hi[3], lo[3];
        for (int i = 0; i < 3; i++) {
            if (i == 0) snprintf(dn[i], 6, "TODAY");
            else if (have) { time_t t = time(nullptr) + i * 86400L; struct tm d; localtime_r(&t, &d); strftime(dn[i], 6, "%a", &d); upperStr(dn[i]); }
            else snprintf(dn[i], 6, "--");
            np[i] = dn[i]; hi[i] = (int)lroundf(wxHi[i]); lo[i] = (int)lroundf(wxLo[i]);
        }
        Screens::drawForecast(epd, np, wxDCode, hi, lo, wxRain, wxOk, inOk, inTemp, inHum, sdReady, wifiConnected, batteryPct);
    }
}

// Draw whichever screen belongs to the current mode (no flush)
static void drawScreenToCanvas() {
    switch (uiMode) {
        case M_WELCOME:
            Screens::drawWelcome(epd, WELCOME_L1, WELCOME_L2, WELCOME_L3);
            break;
        case M_MENU:
            Screens::drawMenu(epd, MENU_ITEMS, MENU_N, menuSel, sdReady, wifiConnected, batteryPct);
            break;
        case M_ISRAR:
            Screens::drawIsrarCard(epd, israrIdx, israrCount,
                                   (israrCount > 0) ? israrTitle[israrIdx] : "",
                                   audioState, (playingKind == 1 && playingSurah == israrIdx),
                                   sdReady, wifiConnected, batteryPct);
            break;
        case M_TODAY:
            drawTodayScreen();
            break;
        case M_PRAYER:
            drawPrayerScreen();
            break;
        case M_QURAN:
        default:
            drawSurahCardOnly();
            break;
    }
}

static void renderCurrent(bool forceFull = false) {
    drawScreenToCanvas();
    epd.flush(forceFull);
}

static void renderVolumeOverlay() {
    drawScreenToCanvas();
    Screens::drawVolumeOverlay(epd, volIdx, VOL_N);
    epd.flush(false);
}

static void renderPortalCard(const char* line) {
    QuranUI::drawPortalCard(epd, line);
    epd.flush(true);
}

// ------------------------------------------------------------
// On-Device Wi-Fi Portal ("Quran-Paper-Setup")
// ------------------------------------------------------------
static void stopWifiPortal() {
    if (portalDns)    { portalDns->stop(); delete portalDns; portalDns = nullptr; }
    if (portalServer) { portalServer->stop(); delete portalServer; portalServer = nullptr; }
    WiFi.softAPdisconnect(true);
    wifiPortalActive = false;
}

static void startWifiPortal() {
    wifiPortalActive = true;
    abortAudioFlag = true;
    pendingCmd = CMD_PAUSE_TASK;
    uint32_t t0 = millis();
    while (!audioTaskIdle && (millis() - t0) < 2000) delay(10);

    WiFi.mode(WIFI_AP_STA);
    configureWifiCountrySE();
    WiFi.disconnect(false);
    int n = WiFi.scanNetworks();
    String opts;
    for (int i = 0; i < n && i < 18; i++) {
        String s = WiFi.SSID(i);
        if (s.length() == 0) continue;
        String esc = htmlEscape(s);
        opts += "<option value=\"" + esc + "\">" + esc + " (" + String(WiFi.RSSI(i)) + " dBm)</option>";
    }
    WiFi.scanDelete();

    WiFi.softAP("Quran-Paper-Setup");
    delay(150);
    portalDns = new DNSServer();
    portalDns->start(53, "*", WiFi.softAPIP());
    portalServer = new WebServer(80);
    portalGotCreds = false;

    String page =
        "<!doctype html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>Quran Paper Wi-Fi</title>"
        "<style>body{font-family:sans-serif;background:#f7f6f2;color:#111;max-width:420px;margin:24px auto;padding:0 16px}"
        "select,input,button{width:100%;padding:12px;margin-top:8px;border-radius:8px;border:1px solid #bbb;font-size:16px;box-sizing:border-box}"
        "button{background:#111;color:#fff;border:none;font-weight:bold;margin-top:18px}</style></head>"
        "<body><h2>Quran e-Paper Wi-Fi</h2><form method='POST' action='/save'>"
        "<label>2.4 GHz Network</label><select onchange=\"document.getElementById('s').value=this.value\">"
        "<option value=''>-- Choose network --</option>" + opts + "</select>"
        "<label>Wi-Fi Name (SSID)</label><input id='s' name='ssid' value='" + htmlEscape(wifiSsid) + "' required>"
        "<label>Password</label><input name='pass' type='password' placeholder='Password'>"
        "<button type='submit'>Save &amp; Connect</button></form></body></html>";

    portalServer->on("/", HTTP_GET, [page]() { portalServer->send(200, "text/html; charset=utf-8", page); });
    portalServer->on("/save", HTTP_POST, []() {
        portalSavedSsid = portalServer->arg("ssid");
        portalSavedPass = portalServer->arg("pass");
        portalSavedSsid.trim();
        portalGotCreds = (portalSavedSsid.length() > 0);
        portalServer->send(200, "text/html; charset=utf-8",
            "<!doctype html><html><body style='font-family:sans-serif;padding:30px;text-align:center'>"
            "<h2>Saved!</h2><p>Connecting e-Paper to Wi-Fi now.</p></body></html>");
    });
    portalServer->onNotFound([page]() { portalServer->send(200, "text/html; charset=utf-8", page); });
    portalServer->begin();

    renderPortalCard("Join from your phone");
}

static void cleanPowerOff(bool manual, bool blankWhite = false) {
    abortAudioFlag = true;
    pendingCmd = CMD_STOP;
    delay(120);
    saveStateToNvs();
    audioState = AUDIO_IDLE;
    if (blankWhite)  { epd.clearWhite(); epd.flush(true); }
    else if (manual) renderPowerOffCover(); // Mushaf cover (القرآن الكريم) on manual power-off!
    else             renderCurrent(true);   // Crisp full-refresh card on idle
    epd.powerDownForOff();
    digitalWrite(PIN_AUDIO_PA, LOW);
    digitalWrite(PIN_AUDIO_PWR, HIGH);
    delay(50);

    // Cut battery power latch -> 0 mA when running on battery!
    digitalWrite(PIN_VBAT_HOLD, LOW);
    delay(150);

    // Still running after 150 ms => USB-C power is connected!
    if (!manual) {
        // On USB-C idle timeout: stay awake & responsive (Wi-Fi stays in modem sleep)
        digitalWrite(PIN_VBAT_HOLD, HIGH);
        epd.wakeWithoutFlash();
        idleOffChecked = true;
        lastActivityMs = millis();
        return;
    }

    // Manual power-off while on USB-C: wait for button release, then deep sleep waking on EITHER button
    while (digitalRead(PIN_BTN_PWR) == LOW || digitalRead(PIN_BTN_BOOT) == LOW) delay(20);
    rtc_gpio_pullup_en((gpio_num_t)PIN_BTN_BOOT);
    rtc_gpio_pulldown_dis((gpio_num_t)PIN_BTN_BOOT);
    rtc_gpio_pullup_en((gpio_num_t)PIN_BTN_PWR);
    rtc_gpio_pulldown_dis((gpio_num_t)PIN_BTN_PWR);
    esp_sleep_enable_ext1_wakeup((1ULL << PIN_BTN_BOOT) | (1ULL << PIN_BTN_PWR), ESP_EXT1_WAKEUP_ANY_LOW);
    esp_deep_sleep_start();
}

// ------------------------------------------------------------
// Button handling: tap, double-tap, and two hold lengths
// ------------------------------------------------------------
static Btn btnBoot{PIN_BTN_BOOT};
static Btn btnPwr{PIN_BTN_PWR};

static BtnEv pollBtn(Btn& b, uint32_t now, uint32_t long1, uint32_t long2) {
    bool down = (digitalRead(b.pin) == LOW);
    BtnEv ev = EV_NONE;
    if (down && !b.prev) {
        b.downAt = now;
        b.l1 = b.l2 = false;
    } else if (down) {
        if (!b.l1 && (now - b.downAt) > long1) {
            b.l1 = true; b.pend = false; ev = EV_LONG1;
        } else if (b.l1 && long2 && !b.l2 && (now - b.downAt) > long2) {
            b.l2 = true; ev = EV_LONG2;
        }
    } else if (b.prev) {
        if (!b.l1 && (now - b.downAt) > 40) {
            if (b.pend && (now - b.tapAt) < 400) { b.pend = false; ev = EV_DOUBLE; }
            else { b.pend = true; b.tapAt = now; }
        }
    }
    if (ev == EV_NONE && !down && b.pend && (now - b.tapAt) > 350) { b.pend = false; ev = EV_TAP; }
    b.prev = down;
    return ev;
}

static void suppressBtn(Btn& b) { b.prev = true; b.l1 = true; b.l2 = true; b.pend = false; }

// ------------------------------------------------------------
// Mode helpers
// ------------------------------------------------------------
static void stopAudioNow() {
    if (audioState != AUDIO_IDLE || playingSurah >= 0) {
        audioPaused = false;
        abortAudioFlag = true;
        pendingCmd = CMD_STOP;
        audioState = AUDIO_IDLE;
    }
}

static void goToMenu() {
    stopAudioNow();
    saveStateToNvs();
    uiMode = M_MENU;
    renderCurrent(true);
}

static void enterFromMenu(int item) {
    if (item == 0)      uiMode = M_QURAN;
    else if (item == 1) uiMode = M_ISRAR;
    else if (item == 2) { uiMode = M_PRAYER; prayerPage = 0; }
    else { uiMode = M_TODAY; todayPage = 0; wxRefreshNow = true; readIndoor(); }
    renderCurrent(true);
}

static void stepIndex(int dir) {
    if (uiMode == M_QURAN) {
        currentSurah = (currentSurah + dir + 114) % 114;
    } else if (uiMode == M_ISRAR && israrCount > 0) {
        israrIdx = (israrIdx + dir + israrCount) % israrCount;
    } else {
        return;
    }
    saveStateToNvs();
    renderCurrent(false);
}

static void togglePlay() {
    int kind = (uiMode == M_ISRAR) ? 1 : 0;
    int cur  = (kind == 1) ? israrIdx : currentSurah;
    if (kind == 1 && israrCount == 0) return;
    AudioState st = audioState;
    bool same = (playingSurah == cur && playingKind == kind);
    if (st == AUDIO_PLAYING && same) {
        audioPaused = true;
        audioState = AUDIO_PAUSED;
    } else if (st == AUDIO_PAUSED && same) {
        audioPaused = false;
        audioState = AUDIO_PLAYING;
    } else if (st == AUDIO_CONNECTING && same) {
        abortAudioFlag = true;
        pendingCmd = CMD_STOP;
        audioState = AUDIO_IDLE;
    } else {
        audioPaused = false;
        abortAudioFlag = true;
        pendingSurahIdx = cur;
        pendingKind = kind;
        pendingCmd = CMD_PLAY;
        audioState = AUDIO_CONNECTING;
        playingSurah = cur;
        playingKind = kind;
    }
    renderCurrent(false);
}

static void startAzan(int prayerIdx, uint32_t now) {
    saveStateToNvs();
    audioPaused = false;
    abortAudioFlag = true;          // stops whatever is playing
    pendingSurahIdx = prayerIdx;
    pendingKind = 2;
    pendingCmd = CMD_PLAY;
    audioState = AUDIO_CONNECTING;
    playingSurah = prayerIdx;
    playingKind = 2;
    uiMode = M_PRAYER;
    prayerPage = 0;
    lastActivityMs = now;
    idleOffChecked = false;
    renderCurrent(true);
}

static void checkAzan(uint32_t now) {
    if (!timeValid || !ptReady) return;
    time_t t = time(nullptr); struct tm tmv; localtime_r(&t, &tmv);
    int key = dayKeyOf(tmv);
    if (key != ptDayKey) return;
    int nm = tmv.tm_hour * 60 + tmv.tm_min;
    static const int idxs[5] = { 0, 2, 3, 4, 5 };   // not sunrise
    for (int k = 0; k < 5; k++) {
        int i = idxs[k];
        if (ptStart[i] >= 0 && nm >= ptStart[i] && nm <= ptStart[i] + 1 && lastAzanKey != key * 10 + i) {
            lastAzanKey = key * 10 + i;
            startAzan(i, now);
            return;
        }
    }
}

static void changeVolume(int d, uint32_t now) {
    int v = volIdx + d;
    if (v < 0) v = 0;
    if (v >= VOL_N) v = VOL_N - 1;
    volIdx = v;
    volDirty = true;
    saveStateToNvs();
    volOverlayUntil = now + 1500;
    renderVolumeOverlay();
}

// ------------------------------------------------------------
// Setup & Core 1 Main Loop
// ------------------------------------------------------------
void setup() {
    // 1. Latch battery power ON immediately!
    pinMode(PIN_VBAT_HOLD, OUTPUT);
    digitalWrite(PIN_VBAT_HOLD, HIGH);

    // Keep LED and audio rails OFF until needed
    pinMode(PIN_LED, OUTPUT);
    digitalWrite(PIN_LED, LOW);
    pinMode(PIN_AUDIO_PA, OUTPUT);
    digitalWrite(PIN_AUDIO_PA, LOW);
    pinMode(PIN_AUDIO_PWR, OUTPUT);
    digitalWrite(PIN_AUDIO_PWR, HIGH);

    pinMode(PIN_BTN_BOOT, INPUT_PULLUP);
    pinMode(PIN_BTN_PWR,  INPUT_PULLUP);

    Serial.begin(115200);
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);

    // Optional 1-bit SD_MMC microSD init
    SD_MMC.setPins(PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0);
    sdReady = SD_MMC.begin("/sdcard", true);

    loadStateAndWifi();
    loadIsrarTitles();

    analogSetPinAttenuation(PIN_BAT_ADC, ADC_11db);
    batteryPct = readBatteryPercent();
    lastBatteryPoll = millis();
    lastActivityMs = millis();

    // Init e-paper and show the welcome screen
    epd.begin();
    uiMode = M_WELCOME;
    renderCurrent(true);
    welcomeUntil = millis() + 2500;

    // Wait for PWR button release if user held it to power on
    uint32_t t0 = millis();
    while (digitalRead(PIN_BTN_PWR) == LOW && (millis() - t0) < 1500) delay(20);

    // Start Core 0 audio & Wi-Fi task
    xTaskCreatePinnedToCore(audioTaskLoop, "audio_task", 20480, nullptr, 2, nullptr, 0);
}

void loop() {
    // Optional USB serial commands: 'W' = blank white + power off, 'C' = Mushaf cover + power off
    if (Serial.available()) {
        int ch = Serial.read();
        if (ch == 'W') { Serial.println("OFF_WHITE"); Serial.flush(); cleanPowerOff(true, true); }
        else if (ch == 'C') { Serial.println("OFF_COVER"); Serial.flush(); cleanPowerOff(true, false); }
    }

    // Handle Wi-Fi Setup Portal if open
    if (wifiPortalActive) {
        if (portalDns) portalDns->processNextRequest();
        if (portalServer) portalServer->handleClient();
        if (portalGotCreds) {
            delay(350);
            stopWifiPortal();
            saveWifiToNvs(portalSavedSsid, portalSavedPass);
            pendingCmd = CMD_WIFI_RECONNECT;
            renderCurrent(true);
            lastActivityMs = millis();
            return;
        }
        if (digitalRead(PIN_BTN_BOOT) == LOW) {
            while (digitalRead(PIN_BTN_BOOT) == LOW) delay(20);
            stopWifiPortal();
            renderCurrent(true);
            lastActivityMs = millis();
            return;
        }
        delay(5);
        return;
    }

    uint32_t now = millis();

    // Welcome screen: show for a few seconds, then the main menu
    if (uiMode == M_WELCOME) {
        if ((int32_t)(now - welcomeUntil) > 0) {
            uiMode = M_MENU;
            renderCurrent(true);
            suppressBtn(btnBoot);
            suppressBtn(btnPwr);
        }
        delay(20);
        return;
    }

    // Once a second: is it azan time? (also keeps the clock screens fresh)
    static uint32_t lastClockCheck = 0;
    static int ticks = 0;
    if ((now - lastClockCheck) > 1000) {
        lastClockCheck = now;
        checkAzan(now);
        if ((uiMode == M_PRAYER || uiMode == M_TODAY) && timeValid && audioState == AUDIO_IDLE) {
            time_t tt = time(nullptr); struct tm tn; localtime_r(&tt, &tn);
            if (tn.tm_min != lastDrawnMinute) {
                if (uiMode == M_TODAY && todayPage == 1) readIndoor();
                ticks++;
                renderCurrent((ticks % 30) == 0);   // a full refresh every 30 min clears ghosting
            }
        }
    }

    // Apply e-paper redraws requested by Core 0 (WiFi status / audio state)
    if (uiDirty) {
        uiDirty = false;
        if (audioState == AUDIO_ERROR) errorClearAt = millis() + 2500;
        renderCurrent(false);
    }
    if (audioState == AUDIO_ERROR && errorClearAt > 0 && millis() >= errorClearAt) {
        errorClearAt = 0;
        audioState = AUDIO_IDLE;
        renderCurrent(false);
    }

    // Remove the volume pop-up after 1.5 s
    if (volOverlayUntil != 0 && (int32_t)(now - volOverlayUntil) > 0) {
        volOverlayUntil = 0;
        renderCurrent(false);
    }

    // Poll battery every 30s when not actively streaming
    if (audioState != AUDIO_PLAYING && (now - lastBatteryPoll) > 30000) {
        lastBatteryPoll = now;
        int pct = readBatteryPercent();
        if (abs(pct - batteryPct) >= 5) {
            batteryPct = pct;
            renderCurrent(false);
        }
    }

    // Keep idle timer fresh while playing/paused/connecting
    if (audioState != AUDIO_IDLE) {
        lastActivityMs = now;
        idleOffChecked = false;
    }

    // Auto power-off after 15 min idle on battery (stays awake & instant on USB-C)
    // Stay awake when prayer times are loaded, so the azan can play (uses more battery; best on USB power)
    if (!(KEEP_AWAKE_FOR_AZAN && ptReady) && audioState == AUDIO_IDLE && !idleOffChecked && (now - lastActivityMs) > IDLE_AUTO_OFF_MS) {
        cleanPowerOff(false);
    }

    // Hold BOTH BOOT + PWR (~0.8s) -> Open Wi-Fi Setup Portal
    static uint32_t bothSince = 0;
    static bool bothActive = false;
    bool bootDown = (digitalRead(PIN_BTN_BOOT) == LOW);
    bool pwrDown  = (digitalRead(PIN_BTN_PWR)  == LOW);
    if (bootDown && pwrDown) {
        if (!bothActive) { bothActive = true; bothSince = now; }
        suppressBtn(btnBoot);
        suppressBtn(btnPwr);
        if ((now - bothSince) > 800) {
            bothSince = now;
            startWifiPortal();
            return;
        }
        delay(20);
        return;
    }
    if (bothActive) {
        suppressBtn(btnBoot);
        suppressBtn(btnPwr);
        if (bootDown || pwrDown) { delay(20); return; }
        bothActive = false;   // both released
    }

    // Read buttons: BOOT = GPIO 0, PWR = GPIO 18
    BtnEv eb = pollBtn(btnBoot, now, 600, 0);
    BtnEv ep = pollBtn(btnPwr,  now, 1000, 3000);
    if (eb != EV_NONE || ep != EV_NONE) {
        lastActivityMs = now;
        idleOffChecked = false;
    }

    // PWR held ~3 s anywhere -> power off
    if (ep == EV_LONG2) { cleanPowerOff(true); return; }

    // PWR held ~1 s inside a mode -> back to the menu
    if (ep == EV_LONG1 && uiMode != M_MENU) { goToMenu(); return; }

    switch (uiMode) {
        case M_MENU:
            if (eb == EV_TAP)        { menuSel = (menuSel + 1) % MENU_N; renderCurrent(false); }
            else if (eb == EV_LONG1 || eb == EV_DOUBLE) { menuSel = (menuSel + MENU_N - 1) % MENU_N; renderCurrent(false); }
            if (ep == EV_TAP || ep == EV_DOUBLE) enterFromMenu(menuSel);
            break;

        case M_QURAN:
        case M_ISRAR:
            // BOOT: tap = next, hold = previous, double-tap = volume down
            if (eb == EV_TAP)         stepIndex(+1);
            else if (eb == EV_LONG1)  stepIndex(-1);
            else if (eb == EV_DOUBLE) changeVolume(-1, now);
            // PWR: tap = play / pause, double-tap = volume up
            if (ep == EV_TAP)         togglePlay();
            else if (ep == EV_DOUBLE) changeVolume(+1, now);
            break;

        case M_TODAY:
            if (eb == EV_TAP) { todayPage = 1 - todayPage; if (todayPage == 1) readIndoor(); renderCurrent(false); }
            if (ep == EV_TAP) { wxRefreshNow = true; readIndoor(); renderCurrent(false); }   // refresh weather
            break;

        case M_PRAYER:
            if (ep == EV_TAP && audioState != AUDIO_IDLE) { stopAudioNow(); renderCurrent(false); }  // stop azan
            else if (ep == EV_DOUBLE) changeVolume(+1, now);
            if (eb == EV_TAP) { prayerPage = 1 - prayerPage; renderCurrent(false); }   // start / jamaat times
            else if (eb == EV_DOUBLE) changeVolume(-1, now);
            break;

        default:
            break;
    }

    delay(15);
}
