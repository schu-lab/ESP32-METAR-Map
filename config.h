// ============================================================================
// config.h -- shared settings + map selector.
//
// Which map gets built is chosen by the PlatformIO environment you upload with
// (see platformio.ini):  env "lax" -> Los Angeles,  env "san" -> San Diego.
// Per-map airport lists live in airports_lax.h / airports_san.h.
// WiFi credentials are separate, in arduino_secrets.h (git-ignored).
// ============================================================================
#ifndef CONFIG_H
#define CONFIG_H

// ---- Map selection (set via -D MAP_LAX / -D MAP_SAN in platformio.ini) ----
// Each header defines MAP_NAME, NUM_AIRPORTS, and the airports[] list.
#if defined(MAP_SAN)
  #include "airports_san.h"
#elif defined(MAP_LAX)
  #include "airports_lax.h"
#else
  #error "No map selected. Build with PlatformIO env 'lax' or 'san' (see platformio.ini)."
#endif

// ---- Firmware ----
const char* VERSION = "2.1.0";

// ---- Timezone (used for the local observation time shown on the OLED) ----
const int TIMEZONE_OFFSET_HOURS = -8;  // PST = UTC-8; use -7 for PDT

// ---- LED strip ----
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

#endif  // CONFIG_H
