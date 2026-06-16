// ============================================================================
// config.h -- user-tunable settings for the LA/OC METAR Map.
//
// Everything you'd normally tweak lives here. WiFi credentials are kept
// separately in arduino_secrets.h (git-ignored).
// ============================================================================
#ifndef CONFIG_H
#define CONFIG_H

// ---- Firmware ----
const char* VERSION = "2.0.0";

// ---- Timezone (used for the local observation time shown on the OLED) ----
const int TIMEZONE_OFFSET_HOURS = -8;  // PST = UTC-8; use -7 for PDT

// ---- LED strip ----
#define NUM_AIRPORTS    27
#define DATA_PIN        15      // GPIO15 (D8 on NodeMCU)
#define LED_TYPE        WS2812B
#define COLOR_ORDER     GRB
#define BRIGHTNESS      20

// ---- Behavior ----
#define WIND_THRESHOLD  20      // knots; VFR + wind/gust above this shows yellow
#define DO_LIGHTNING    false
#define DO_WINDS        true

// ---- Timing (milliseconds, except WIFI_TIMEOUT which is seconds) ----
#define REQUEST_INTERVAL    900000  // 15 min between weather refreshes
#define LOOP_INTERVAL       5000
#define WIFI_TIMEOUT        60      // seconds to wait for a WiFi connection
#define HTTP_TIMEOUT        15000
#define RETRY_TIMEOUT       15000
#define DISPLAY_CYCLE_TIME  5000    // ms each airport is shown on the OLED

// ---- OLED (SSD1306, I2C on D1 = SCL / D2 = SDA) ----
#define SCREEN_WIDTH    128
#define SCREEN_HEIGHT   64
#define OLED_RESET      -1
#define SCREEN_ADDRESS  0x3D    // try 0x3C if your display stays blank

// ---- Airport list ----
// One entry per LED, in physical order on your map. The six pseudo-entries
// (NULL + legend keys) drive the legend LEDs; the ICAO codes drive the rest.
// If you change this list, keep NUM_AIRPORTS above in sync with its length.
const char* airports[] = {
    "NULL",   // 0
    "LIFR",   // 1
    "IFR",    // 2
    "MVFR",   // 3
    "WVFR",   // 4
    "VFR",    // 5
    "KAVX",   // 6
    "KTOA",   // 7
    "KLGB",   // 8
    "KSLI",   // 9
    "KSNA",   // 10
    "KFUL",   // 11
    "KHHR",   // 12
    "KLAX",   // 13
    "KSMO",   // 14
    "KVNY",   // 15
    "KWHP",   // 16
    "KBUR",   // 17
    "KEMT",   // 18
    "KPOC",   // 19
    "KCCB",   // 20
    "KONT",   // 21
    "KCNO",   // 22
    "KAJO",   // 23
    "KRAL",   // 24
    "KNFG",   // 25
    "KOKB",   // 26
};

#endif  // CONFIG_H
