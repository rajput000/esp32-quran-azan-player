#pragma once
// Reads the Open-Meteo forecast JSON. Pure C, testable on a PC.
#include <stdlib.h>
#include <string.h>
#include "azan_parse.h"

namespace WeatherParse {

struct Wx {
    float temp = 0; int code = 0; int isDay = 1;
    float hi[3] = {0,0,0}, lo[3] = {0,0,0};
    int dcode[3] = {0,0,0}, rain[3] = {0,0,0};
};

static inline bool numAt(const char* p, float& v) {
    if (!p) return false;
    p = AzanParse::skipWs(p);
    if (strncmp(p, "null", 4) == 0) { v = 0; return true; }
    char* e;
    v = strtof(p, &e);
    return e != p;
}

static inline int parseArr(const char* p, float* out, int n) {
    if (!p || *p != '[') return 0;
    p++;
    int k = 0;
    while (k < n) {
        p = AzanParse::skipWs(p);
        if (*p == ']' || *p == 0) break;
        if (strncmp(p, "null", 4) == 0) { out[k++] = 0; p += 4; }
        else { char* e; out[k] = strtof(p, &e); if (e == p) break; k++; p = e; }
        p = AzanParse::skipWs(p);
        if (*p == ',') p++;
    }
    return k;
}

static inline bool parse(const char* js, Wx& w) {
    const char* cur = AzanParse::afterKey(js, "current");
    const char* dly = AzanParse::afterKey(js, "daily");
    if (!cur || !dly || *cur != '{') return false;
    float v;
    if (!numAt(AzanParse::afterKey(cur, "temperature_2m"), v)) return false;
    w.temp = v;
    if (numAt(AzanParse::afterKey(cur, "weather_code"), v)) w.code = (int)v;
    if (numAt(AzanParse::afterKey(cur, "is_day"), v)) w.isDay = (int)v;
    float a[3];
    if (parseArr(AzanParse::afterKey(dly, "weather_code"), a, 3) >= 1) for (int i = 0; i < 3; i++) w.dcode[i] = (int)a[i];
    if (parseArr(AzanParse::afterKey(dly, "temperature_2m_max"), a, 3) >= 1) for (int i = 0; i < 3; i++) w.hi[i] = a[i];
    if (parseArr(AzanParse::afterKey(dly, "temperature_2m_min"), a, 3) >= 1) for (int i = 0; i < 3; i++) w.lo[i] = a[i];
    if (parseArr(AzanParse::afterKey(dly, "precipitation_probability_max"), a, 3) >= 1) for (int i = 0; i < 3; i++) w.rain[i] = (int)a[i];
    return true;
}

} // namespace WeatherParse
