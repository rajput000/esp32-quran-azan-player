// Host-side tests for the pure C++ helpers (no Arduino needed).
// Build and run:  g++ -std=c++17 -I firmware/QuranPlayer tests/test_parsers.cpp -o test_parsers && ./test_parsers
#include <cstdio>
#include <cmath>
#include "azan_parse.h"
#include "weather_parse.h"
#include "hijri.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

static int hm(int h, int m) { return h * 60 + m; }

static void testAzanParser() {
    const char* month =
        "{\"meta\":{\"masjid\":\"Example\",\"month\":12},\"prayer_times\":["
        "{\"date\":\"2026-12-01\",\"day\":\"Tue\",\"fajr\":{\"start\":\"06:07\",\"jamaat\":\"06:45\"},\"sunrise\":\"07:47\","
        "\"dhuhr\":{\"start\":\"11:58\",\"jamaat\":\"13:00\"},\"asr\":{\"start\":\"14:12\",\"jamaat\":\"14:30\"},"
        "\"maghrib\":{\"start\":\"16:01\",\"jamaat\":\"16:01\"},\"isha\":{\"start\":\"17:32\",\"jamaat\":\"19:30\"}},\n"
        " {\"date\":\"2026-12-02\",\"fajr\": { \"start\": \"06:08\", \"jamaat\": \"06:45\" },\"sunrise\":\"07:48\","
        "\"dhuhr\":{\"start\":\"11:58\",\"jamaat\":\"13:00\"},\"asr\":{\"start\":\"14:11\",\"jamaat\":\"14:30\"},"
        "\"maghrib\":{\"start\":\"16:00\",\"jamaat\":\"16:00\"},\"isha\":{\"start\":\"17:31\",\"jamaat\":\"19:30\"}}],"
        "\"jummah\":{\"bayaan\":\"12:30\"}}";
    // keys in a different order, date last
    const char* reversed =
        "{\"prayer_times\":[{\"fajr\":{\"start\":\"06:09\",\"jamaat\":\"06:45\"},\"sunrise\":\"07:49\","
        "\"dhuhr\":{\"start\":\"11:59\",\"jamaat\":\"13:00\"},\"asr\":{\"start\":\"14:10\",\"jamaat\":\"14:30\"},"
        "\"maghrib\":{\"start\":\"15:59\",\"jamaat\":\"15:59\"},\"isha\":{\"start\":\"17:30\",\"jamaat\":\"19:30\"},"
        "\"date\":\"2026-12-03\"}]}";
    int s[6], j[6];

    CHECK(AzanParse::parseDay(month, 2026, 12, 1, s, j));
    CHECK(s[0] == hm(6, 7) && j[0] == hm(6, 45));      // fajr
    CHECK(s[1] == hm(7, 47));                           // sunrise
    CHECK(s[2] == hm(11, 58) && j[2] == hm(13, 0));    // dhuhr
    CHECK(s[3] == hm(14, 12));                          // asr
    CHECK(s[4] == hm(16, 1));                           // maghrib
    CHECK(s[5] == hm(17, 32) && j[5] == hm(19, 30));   // isha

    CHECK(AzanParse::parseDay(month, 2026, 12, 2, s, j));
    CHECK(s[0] == hm(6, 8) && s[5] == hm(17, 31));      // spaces inside the JSON are fine

    CHECK(AzanParse::parseDay(reversed, 2026, 12, 3, s, j));
    CHECK(s[0] == hm(6, 9) && s[4] == hm(15, 59));      // key order does not matter

    CHECK(!AzanParse::parseDay(month, 2026, 12, 9, s, j));   // day not in file
    CHECK(!AzanParse::parseDay("not json", 2026, 12, 1, s, j));
}

static void testWeatherParser() {
    const char* js =
        "{\"latitude\":51.45,\"current\":{\"time\":\"2026-12-18T16:00\",\"temperature_2m\":8.3,\"weather_code\":3,\"is_day\":0},"
        "\"daily\":{\"time\":[\"2026-12-18\",\"2026-12-19\",\"2026-12-20\"],\"weather_code\":[3,61,0],"
        "\"temperature_2m_max\":[9.1,10.4,-2.0],\"temperature_2m_min\":[4.2,5.0,-5.5],"
        "\"precipitation_probability_max\":[20,null,5]}}";
    WeatherParse::Wx w;
    CHECK(WeatherParse::parse(js, w));
    CHECK(std::fabs(w.temp - 8.3f) < 0.01f);
    CHECK(w.code == 3);
    CHECK(w.isDay == 0 || w.isDay == false);
    CHECK(w.dcode[0] == 3 && w.dcode[1] == 61 && w.dcode[2] == 0);
    CHECK(std::fabs(w.hi[2] - (-2.0f)) < 0.01f);
    CHECK(std::fabs(w.lo[2] - (-5.5f)) < 0.01f);
    CHECK(w.rain[0] == 20 && w.rain[2] == 5);
    WeatherParse::Wx bad;
    CHECK(!WeatherParse::parse("{}", bad));
}

static void testHijri() {
    int y, m, d;
    Hijri::fromGregorian(2025, 3, 1, 0, y, m, d);
    CHECK(y == 1446 && m == 9 && d == 1);               // 1 Ramadan 1446
    Hijri::fromGregorian(2025, 3, 1, 1, y, m, d);
    CHECK(y == 1446 && m == 9 && d == 2);               // adjustment moves one day
}

int main() {
    testAzanParser();
    testWeatherParser();
    testHijri();
    if (failures) { printf("%d check(s) failed\n", failures); return 1; }
    printf("all checks passed\n");
    return 0;
}
