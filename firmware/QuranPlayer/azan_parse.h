#pragma once
// Pure C helpers: read one day's prayer times out of the mosque's monthly JSON text.
// No Arduino dependency, so it can be tested on a PC.
#include <stdio.h>
#include <string.h>
#include <ctype.h>

namespace AzanParse {

static inline const char* skipWs(const char* p) {
    while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
    return p;
}

// Returns pointer to the value after  "key" :   (or nullptr)
static inline const char* afterKey(const char* from, const char* key) {
    char n[48];
    snprintf(n, sizeof(n), "\"%s\"", key);
    const char* p = strstr(from, n);
    if (!p) return nullptr;
    p = skipWs(p + strlen(n));
    if (*p != ':') return nullptr;
    return skipWs(p + 1);
}

// "HH:MM" in quotes -> minutes since midnight, or -1
static inline int readHHMM(const char* p) {
    if (!p || *p != '"') return -1;
    p++;
    if (!isdigit((unsigned char)p[0]) || !isdigit((unsigned char)p[1]) || p[2] != ':' ||
        !isdigit((unsigned char)p[3]) || !isdigit((unsigned char)p[4])) return -1;
    return ((p[0] - '0') * 10 + (p[1] - '0')) * 60 + (p[3] - '0') * 10 + (p[4] - '0');
}

// Order of the six entries: fajr, sunrise, dhuhr, asr, maghrib, isha
// start[i] / jamaat[i] = minutes since midnight, -1 if unknown.
static inline bool parseDay(const char* base, int y, int m, int d, int* start, int* jamaat) {
    static const char* KEYS[6] = { "fajr", "sunrise", "dhuhr", "asr", "maghrib", "isha" };
    char dk[16];
    snprintf(dk, sizeof(dk), "\"%04d-%02d-%02d\"", y, m, d);
    const char* p = strstr(base, dk);
    if (!p) return false;

    // find the '{' that opens this day's object (depth-aware, so key order does not matter)
    const char* s = p;
    int depth = 0;
    while (s > base) {
        s--;
        if (*s == '}') depth++;
        else if (*s == '{') { if (depth == 0) break; depth--; }
    }
    if (*s != '{') return false;
    // find its closing '}'
    const char* e = s;
    depth = 0;
    do {
        if (*e == '{') depth++;
        else if (*e == '}') depth--;
        e++;
    } while (*e && depth > 0);
    size_t n = (size_t)(e - s);
    if (n > 1500) return false;
    char reg[1520];
    memcpy(reg, s, n);
    reg[n] = 0;

    for (int i = 0; i < 6; i++) {
        start[i] = -1; jamaat[i] = -1;
        const char* v = afterKey(reg, KEYS[i]);
        if (!v) continue;
        if (*v == '{') {
            start[i]  = readHHMM(afterKey(v, "start"));
            jamaat[i] = readHHMM(afterKey(v, "jamaat"));
        } else {
            start[i] = readHHMM(v);
        }
    }
    return start[0] >= 0 && start[2] >= 0 && start[3] >= 0 && start[4] >= 0 && start[5] >= 0;
}

} // namespace AzanParse
