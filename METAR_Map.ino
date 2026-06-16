// Project: METAR Map (LA/OC + San Diego)
// Author: Simon C.
// Date: 2026-06-16
//
// Sketch layout (the main file is capitalized so it sorts first when
// PlatformIO concatenates the .ino files -- it holds the shared globals):
//   METAR_Map.ino     -- setup/loop, serial commands, shared state (this file)
//   config.h          -- user settings (airports, pins, timing, timezone)+
//   arduino_secrets.h -- WiFi credentials (git-ignored)
//   network.ino       -- WiFi connection + METAR fetch/parse
//   leds.ino          -- LED colors and effects
//   display.ino       -- OLED screens
//   datetime.ino      -- observation-time formatting

#define FASTLED_ESP8266_RAW_PIN_ORDER

#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecure.h>
#include <FastLED.h>
#include <ArduinoJson.h>
#include <vector>
#include <time.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#include "arduino_secrets.h"  // WiFi credentials (git-ignored; see arduino_secrets.h.example)
#include "config.h"           // user-tunable settings

using namespace std;

// ---- WiFi credentials (from arduino_secrets.h) ----
const char* ssid = SECRET_SSID;
const char* pass = SECRET_PASS;

// ============================================================================
// Shared state -- defined here, used across the other .ino files
// ============================================================================
CRGB leds[NUM_AIRPORTS];
std::vector<unsigned short int> lightningLeds;
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

bool ledStatus = true;
int loopCount = -1;
bool forceRefresh = false;  // set by the 'refresh' command to break the delay loop
bool mappingMode = false;   // true while 'led'/'next'/'prev' hold a single LED (pauses OLED cycling)

struct AirportData {
    String station;
    String category;
    int windDir;
    int windSpeed;
    int windGust;
    float visibility;
    float temp;
    float dewpoint;
    bool hasData;
};
AirportData airportData[NUM_AIRPORTS];
int currentDisplayIndex = 0;       // which airport the OLED is showing
unsigned long lastDisplayChange = 0;

time_t lastUpdateEpoch = 0;        // observation time of the latest METAR fetch

// ============================================================================
// SETUP
// ============================================================================
void setup() {
    delay(100);
    Serial.begin(115200);
    Serial.println("\n\n=== ESP8266 METAR Map Starting ===");
    Serial.printf("Version: %s\n", VERSION);
    Serial.printf("Map: %s\n", MAP_NAME);

    for (int i = 0; i < NUM_AIRPORTS; i++) {
        airportData[i].hasData = false;
    }

    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, HIGH);

    FastLED.addLeds<LED_TYPE, DATA_PIN, COLOR_ORDER>(leds, NUM_AIRPORTS)
           .setCorrection(TypicalLEDStrip);
    FastLED.setBrightness(BRIGHTNESS);

    // Power-on LED check.
    Serial.println("Testing LEDs - RED");
    fill_solid(leds, NUM_AIRPORTS, CRGB::Red);
    FastLED.show();
    delay(500);

    Serial.println("Testing LEDs - GREEN");
    fill_solid(leds, NUM_AIRPORTS, CRGB::Green);
    FastLED.show();
    delay(500);

    Serial.println("Testing LEDs - BLUE");
    fill_solid(leds, NUM_AIRPORTS, CRGB::Blue);
    FastLED.show();
    delay(500);

    Serial.println("Testing LEDs - OFF");
    fill_solid(leds, NUM_AIRPORTS, CRGB::Black);
    FastLED.show();
    delay(500);

    if (!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
        Serial.println("ERROR: SSD1306 failed");
    } else {
        displayIntro();
    }

    Serial.println("Setup complete!");
}

// ============================================================================
// MAIN LOOP
// ============================================================================
void loop() {
    // Check for serial commands
    if (Serial.available()) {
        String cmd = Serial.readStringUntil('\n');
        cmd.trim();
        handleSerialCommand(cmd);
    }

    digitalWrite(LED_BUILTIN, LOW);

    loopCount++;
    Serial.printf("\n--- Loop %d ---\n", loopCount);

    unsigned int loopThreshold = DO_LIGHTNING ? (REQUEST_INTERVAL / LOOP_INTERVAL) : 1;

    if (WiFi.status() != WL_CONNECTED) {
        if (!connectWiFi()) {
            delayWithSerialCheck(RETRY_TIMEOUT);
            return;
        }
    }

    if (DO_LIGHTNING && lightningLeds.size() > 0) {
        doLightningEffect();
    }

    if (loopCount >= (int)loopThreshold || loopCount == 0) {
        loopCount = 0;

        Serial.println("Fetching METAR data...");
        if (getMetars()) {
            Serial.println("Weather update successful!");
            if (lastUpdateEpoch > 0) {
                Serial.printf("METAR Observation Time (UTC): %s\n",
                              metarTimeUTC(lastUpdateEpoch).c_str());
            }

            unsigned long sleepTime = (DO_LIGHTNING && lightningLeds.size() > 0)
                                      ? LOOP_INTERVAL : REQUEST_INTERVAL;
            Serial.printf("Sleeping for %lu ms (type 'help' for commands)\n", sleepTime);
            digitalWrite(LED_BUILTIN, HIGH);
            delayWithSerialCheck(sleepTime);
        } else {
            Serial.println("Weather update failed, retrying...");
            digitalWrite(LED_BUILTIN, HIGH);
            delayWithSerialCheck(RETRY_TIMEOUT);
        }
    } else {
        digitalWrite(LED_BUILTIN, HIGH);
        delayWithSerialCheck(LOOP_INTERVAL);
    }
}

// ============================================================================
// Delay that keeps servicing serial commands and cycling the OLED
// ============================================================================
void delayWithSerialCheck(unsigned long ms) {
    unsigned long start = millis();
    while (millis() - start < ms) {
        if (Serial.available()) {
            String cmd = Serial.readStringUntil('\n');
            cmd.trim();
            handleSerialCommand(cmd);
        }
        // Break out early if a refresh was requested
        if (forceRefresh) {
            forceRefresh = false;
            return;
        }

        // Cycle the OLED to the next airport on an interval (paused during LED mapping)
        if (!mappingMode && millis() - lastDisplayChange >= DISPLAY_CYCLE_TIME) {
            cycleDisplay();
            lastDisplayChange = millis();
        }

        delay(10);
        yield();
    }
}

// ============================================================================
// Serial Command Handler
// ============================================================================
void handleSerialCommand(const String& cmd) {
    Serial.printf("Command received: '%s'\n", cmd.c_str());

    // Convert command to lowercase for case-insensitive matching
    String cmdLower = cmd;
    cmdLower.toLowerCase();

    // Tracks the current LED for the 'led <n>' / 'next' / 'prev' mapping commands
    static int idIndex = -1;

    // Any command exits LED-mapping mode; led/next/prev re-enter it via identifyLed().
    mappingMode = false;

    if (cmdLower == "testled" || cmdLower == "test") {
        display.clearDisplay();
        display.setTextSize(1);
        display.setTextColor(WHITE);
        display.setCursor(0, 20);
        display.println("Running LED Tests...");
        display.display();
        testLEDs();
    }
    else if (cmdLower == "red") {
        fill_solid(leds, NUM_AIRPORTS, CRGB::Red);
        showLEDs();
        Serial.println("All LEDs set to RED");
        display.clearDisplay();
        display.setTextSize(1);
        display.setTextColor(WHITE);
        display.setCursor(0, 20);
        display.println("All LEDs set to RED");
        display.display();
    }
    else if (cmdLower == "green") {
        fill_solid(leds, NUM_AIRPORTS, CRGB::Green);
        showLEDs();
        Serial.println("All LEDs set to GREEN");
        display.clearDisplay();
        display.setTextSize(1);
        display.setTextColor(WHITE);
        display.setCursor(0, 20);
        display.println("All LEDs set to GREEN");
        display.display();
    }
    else if (cmdLower == "blue") {
        fill_solid(leds, NUM_AIRPORTS, CRGB::Blue);
        showLEDs();
        Serial.println("All LEDs set to BLUE");
        display.clearDisplay();
        display.setTextSize(1);
        display.setTextColor(WHITE);
        display.setCursor(0, 20);
        display.println("All LEDs set to BLUE");
        display.display();
    }
    else if (cmdLower == "off") {
        fill_solid(leds, NUM_AIRPORTS, CRGB::Black);
        showLEDs();
        Serial.println("All LEDs OFF");
        display.clearDisplay();
        display.setTextSize(1);
        display.setTextColor(WHITE);
        display.setCursor(0, 20);
        display.println("All LEDs OFF");
        display.display();
    }
    else if (cmdLower.startsWith("led ")) {
        int n = cmd.substring(4).toInt();
        if (n >= 0 && n < NUM_AIRPORTS) {
            idIndex = n;
            identifyLed(idIndex);
        } else {
            Serial.printf("LED index out of range (valid: 0-%d)\n", NUM_AIRPORTS - 1);
        }
    }
    else if (cmdLower == "next") {
        if (idIndex < NUM_AIRPORTS - 1) idIndex++;
        identifyLed(idIndex);
    }
    else if (cmdLower == "prev" || cmdLower == "back") {
        idIndex = (idIndex > 0) ? idIndex - 1 : 0;
        identifyLed(idIndex);
    }
    else if (cmdLower == "refresh" || cmdLower == "update") {
        Serial.println("Forcing weather update...");
        display.clearDisplay();
        display.setTextSize(1);
        display.setTextColor(WHITE);
        display.setCursor(0, 20);
        display.println("Updating weather...");
        display.display();
        loopCount = 0;
        forceRefresh = true;  // Break out of delay loop
    }
    else if (cmdLower == "status") {
        Serial.println("\n=== STATUS ===");
        Serial.printf("Version: %s\n", VERSION);
        Serial.printf("WiFi: %s\n", WiFi.status() == WL_CONNECTED ? "Connected" : "Disconnected");
        if (WiFi.status() == WL_CONNECTED) {
            Serial.printf("SSID: %s\n", WiFi.SSID().c_str());
        }
        Serial.printf("IP: %s\n", WiFi.localIP().toString().c_str());
        Serial.println("==============\n");

        // Display on OLED
        display.clearDisplay();
        display.setTextSize(1);
        display.setTextColor(WHITE);
        display.setCursor(0, 0);
        display.println("=== STATUS ===");
        display.print("Ver: ");
        display.println(VERSION);
        display.print("WiFi: ");
        display.println(WiFi.status() == WL_CONNECTED ? "Connected" : "Disconnected");
        if (WiFi.status() == WL_CONNECTED) {
            display.print("SSID: ");
            display.println(WiFi.SSID());
            display.print("IP: ");
            display.println(WiFi.localIP());
        }
        display.display();
    }
    else if (cmdLower == "version") {
        Serial.println("\n=== VERSION INFO ===");
        Serial.println("Author: Simon C.");
        Serial.printf("Version: %s\n", VERSION);
        Serial.println("Date: 06-16-2026");
        Serial.println("====================\n");

        // Display on OLED
        display.clearDisplay();
        display.setTextSize(1);
        display.setTextColor(WHITE);
        display.setCursor(0, 10);
        display.println("=== VERSION ===");
        display.println("Author: Simon C.");
        display.print("Version: ");
        display.println(VERSION);
        display.println("Date: 06-16-2026");
        display.display();
    }
    else if (cmdLower == "help") {
        Serial.println("\n=== COMMANDS ===");
        Serial.println("  testLED  - Run LED test sequence");
        Serial.println("  red      - All LEDs red");
        Serial.println("  green    - All LEDs green");
        Serial.println("  blue     - All LEDs blue");
        Serial.println("  off      - All LEDs off");
        Serial.println("  led <n>  - Light only LED n (map LED -> airport)");
        Serial.println("  next     - Light the next LED");
        Serial.println("  prev     - Light the previous LED");
        Serial.println("  refresh  - Force weather update");
        Serial.println("  status   - Show system status");
        Serial.println("  version  - Show version info");
        Serial.println("  help     - Show this help");
        Serial.println("================\n");

        // Display on OLED
        display.clearDisplay();
        display.setTextSize(1);
        display.setTextColor(WHITE);
        display.setCursor(0, 0);
        display.println("=== COMMANDS ===");
        display.println("testLED red green");
        display.println("blue off refresh");
        display.println("status version help");
        display.println("led<n> next prev");
        display.println("");
        display.println("Full details on");
        display.println("serial console");
        display.display();
    }
    else {
        Serial.println("Unknown command. Type 'help' for available commands.");
        display.clearDisplay();
        display.setTextSize(1);
        display.setTextColor(WHITE);
        display.setCursor(0, 20);
        display.println("Unknown command!");
        display.println("Type 'help' for");
        display.println("command list");
        display.display();
    }
}
