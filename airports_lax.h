// ============================================================================
// airports_lax.h -- LA / Orange County map (PlatformIO env "lax").
// Included by config.h when built with -D MAP_LAX.
// ============================================================================
#ifndef AIRPORTS_LAX_H
#define AIRPORTS_LAX_H

#define MAP_NAME        "Los Angeles"

// One entry per LED, in physical wire order: NULL + 5 legend keys, then airports.
const char* airports[] = {
    "NULL",   // 0
    "LIFR",   // 1  legend - magenta
    "IFR",    // 2  legend - red
    "MVFR",   // 3  legend - blue
    "WVFR",   // 4  legend - yellow
    "VFR",    // 5  legend - green
    "KAVX",   // 6  Catalina (Avalon)
    "KTOA",   // 7  Torrance / Zamperini
    "KLGB",   // 8  Long Beach
    "KSLI",   // 9  Los Alamitos AAF
    "KSNA",   // 10 John Wayne / Orange County
    "KFUL",   // 11 Fullerton
    "KHHR",   // 12 Hawthorne
    "KLAX",   // 13 Los Angeles Intl
    "KSMO",   // 14 Santa Monica
    "KVNY",   // 15 Van Nuys
    "KWHP",   // 16 Whiteman (Pacoima)
    "KBUR",   // 17 Hollywood Burbank
    "KEMT",   // 18 El Monte
    "KPOC",   // 19 Brackett (La Verne)
    "KCCB",   // 20 Cable (Upland)
    "KONT",   // 21 Ontario Intl
    "KCNO",   // 22 Chino
    "KAJO",   // 23 Corona Muni
    "KRAL",   // 24 Riverside Muni
    "KNFG",   // 25 Camp Pendleton
    "KOKB",   // 26 Oceanside
};

// Count is derived from the list above so it can never drift out of sync.
constexpr int NUM_AIRPORTS = sizeof(airports) / sizeof(airports[0]);

#endif  // AIRPORTS_LAX_H
