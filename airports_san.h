// ============================================================================
// airports_san.h -- San Diego map (PlatformIO env "san").
// Included by config.h when built with -D MAP_SAN.
// ============================================================================
#ifndef AIRPORTS_SAN_H
#define AIRPORTS_SAN_H

#define MAP_NAME        "San Diego"

// One entry per LED, in physical wire order: NULL + 5 legend keys (ending in
// VFR/green), then the 16 airports running Imperial Beach -> Palm Springs.
// ( ) = the position number marked on the map photo.
const char* airports[] = {
    "NULL",   // 0
    "LIFR",   // 1  legend - magenta
    "IFR",    // 2  legend - red
    "MVFR",   // 3  legend - blue
    "WVFR",   // 4  legend - yellow
    "VFR",    // 5  legend - green
    "KNRS",   // 6  (16) Imperial Beach
    "KSDM",   // 7  (15) Brown Field
    "KNZY",   // 8  (14) North Island
    "KSAN",   // 9  (13) San Diego Intl
    "KMYF",   // 10 (12) Montgomery-Gibbs
    "KNKX",   // 11 (11) Miramar
    "KSEE",   // 12 (10) Gillespie
    "KRNM",   // 13 (9)  Ramona
    "KCRQ",   // 14 (8)  Carlsbad / Palomar
    "KOKB",   // 15 (7)  Oceanside
    "KNFG",   // 16 (6)  Camp Pendleton
    "L18",    // 17 (5)  Fallbrook       (likely no METAR)
    "F70",    // 18 (4)  French Valley   (likely no METAR)
    "L65",    // 19 (3)  Perris Valley   (likely no METAR)
    "KRIV",   // 20 (2)  March ARB
    "KPSP",   // 21 (1)  Palm Springs
};

// Count is derived from the list above so it can never drift out of sync.
constexpr int NUM_AIRPORTS = sizeof(airports) / sizeof(airports[0]);

#endif  // AIRPORTS_SAN_H
