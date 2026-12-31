#pragma once
// Islamic (Hijri) date from a Gregorian date: tabular "Kuwaiti" algorithm.
// May differ by 1 day from the moon-sighting date; use adj (-1/0/+1) to correct.
namespace Hijri {

static const char* MONTHS[12] = { "MUHARRAM", "SAFAR", "RABI I", "RABI II", "JUMADA I", "JUMADA II",
                                  "RAJAB", "SHABAN", "RAMADAN", "SHAWWAL", "DHUL QADAH", "DHUL HIJJAH" };

static inline void fromGregorian(int y, int m, int d, int adj, int& hy, int& hm, int& hd) {
    int a = (14 - m) / 12;
    int yy = y + 4800 - a;
    int mm = m + 12 * a - 3;
    long jdn = d + (153 * mm + 2) / 5 + 365L * yy + yy / 4 - yy / 100 + yy / 400 - 32045 + adj;
    long l = jdn - 1948440 + 10632;
    long n = (l - 1) / 10631;
    l = l - 10631 * n + 354;
    long j = ((10985 - l) / 5316) * ((50 * l) / 17719) + (l / 5670) * ((43 * l) / 15238);
    l = l - ((30 - j) / 15) * ((17719 * j) / 50) - (j / 16) * ((15238 * j) / 43) + 29;
    long mo = (24 * l) / 709;
    long da = l - (709 * mo) / 24;
    long ye = 30 * n + j - 30;
    hy = (int)ye; hm = (int)mo; hd = (int)da;
}

} // namespace Hijri
