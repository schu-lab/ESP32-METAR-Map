// Project: LA/OC METAR Map
// Author: Simon C.
// Date: 2025-11-30

#define FASTLED_ESP8266_RAW_PIN_ORDER

#include <ESP8266WiFi.h>
#include <WiFiClientSecure.h>
#include <FastLED.h>
#include <vector>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

using namespace std;

// ============================================================================
// CONFIGURATION
// ============================================================================

const char* VERSION = "2.0.0";
const char* ssid = "INSERT SSID HERE";
const char* pass = "INSERT PASSWORD HERE";

// Timezone configuration (for display conversion from UTC)
const int TIMEZONE_OFFSET_HOURS = -8;  // Pacific Standard Time (PST) is UTC-8
// Change to -7 for PDT (Pacific Daylight Time)

#define NUM_AIRPORTS    27
#define DATA_PIN        15      // GPIO15 (D8 on NodeMCU)
#define LED_TYPE        WS2812B
#define COLOR_ORDER     GRB
#define BRIGHTNESS      20

#define WIND_THRESHOLD  20
#define DO_LIGHTNING    false
#define DO_WINDS        true

#define REQUEST_INTERVAL    900000
#define LOOP_INTERVAL       5000
#define WIFI_TIMEOUT        60
#define HTTP_TIMEOUT        15000
#define RETRY_TIMEOUT       15000

#define SCREEN_WIDTH    128
#define SCREEN_HEIGHT   64
#define OLED_RESET      -1
#define SCREEN_ADDRESS  0x3D

// ============================================================================
// Airport List
// ============================================================================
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

// ============================================================================
// Global Variables
// ============================================================================
CRGB leds[NUM_AIRPORTS];
std::vector<unsigned short int> lightningLeds;
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

bool ledStatus = true;
int loopCount = -1;
bool forceRefresh = false;  // Flag to break out of delay loop

// Store METAR data for all airports (for LCD cycling)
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
int currentDisplayIndex = 0;  // Which airport to display
unsigned long lastDisplayChange = 0;  // Last time display changed
#define DISPLAY_CYCLE_TIME 5000  // 5 seconds between display changes

// Timestamp for last METAR update
String lastUpdateTime = "";

// ============================================================================
// SETUP
// ============================================================================
void setup() {
    delay(100);
    Serial.begin(115200);
    Serial.println("\n\n=== ESP8266 METAR Map Starting ===");
    Serial.printf("Version: %s\n", VERSION);
    
    // Initialize airport data array
    for (int i = 0; i < NUM_AIRPORTS; i++) {
        airportData[i].hasData = false;
    }
    
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, HIGH);
    
    FastLED.addLeds<LED_TYPE, DATA_PIN, COLOR_ORDER>(leds, NUM_AIRPORTS)
           .setCorrection(TypicalLEDStrip);
    FastLED.setBrightness(BRIGHTNESS);
    
    // Test pattern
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
            if (lastUpdateTime.length() > 0) {
                Serial.printf("METAR Observation Time (UTC): %s\n", lastUpdateTime.c_str());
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
// Delay that still checks for serial commands
// ============================================================================
void delayWithSerialCheck(unsigned long ms) {
    unsigned long start = millis();
    while (millis() - start < ms) {
        if (Serial.available()) {
            String cmd = Serial.readStringUntil('\n');
            cmd.trim();
            handleSerialCommand(cmd);
        }
        // Break out early if refresh was requested
        if (forceRefresh) {
            forceRefresh = false;
            return;
        }
        
        // Cycle display every 5 seconds
        if (millis() - lastDisplayChange >= DISPLAY_CYCLE_TIME) {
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
        Serial.println("Date: 11-30-2025");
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
        display.println("Date: 11-30-2025");
        display.display();
    }
    else if (cmdLower == "help") {
        Serial.println("\n=== COMMANDS ===");
        Serial.println("  testLED  - Run LED test sequence");
        Serial.println("  red      - All LEDs red");
        Serial.println("  green    - All LEDs green");
        Serial.println("  blue     - All LEDs blue");
        Serial.println("  off      - All LEDs off");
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
        display.println("testLED  red");
        display.println("green    blue");
        display.println("off      refresh");
        display.println("status   version");
        display.println("help");
        display.println("");
        display.println("See serial console");
        display.println("for full details");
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

// ============================================================================
// Show LEDs - with WiFi workaround
// ============================================================================
void showLEDs() {
    // Multiple attempts to overcome WiFi timing interference
    for (int attempt = 0; attempt < 10; attempt++) {
        yield();
        delay(30);
        FastLED.show();
    }
}

// ============================================================================
// LED Test Sequence
// ============================================================================
void testLEDs() {
    Serial.println("\n=== LED TEST SEQUENCE ===");
    
    Serial.println("All RED...");
    fill_solid(leds, NUM_AIRPORTS, CRGB::Red);
    showLEDs();
    delay(1000);
    
    Serial.println("All GREEN...");
    fill_solid(leds, NUM_AIRPORTS, CRGB::Green);
    showLEDs();
    delay(1000);
    
    Serial.println("All BLUE...");
    fill_solid(leds, NUM_AIRPORTS, CRGB::Blue);
    showLEDs();
    delay(1000);
    
    Serial.println("All MAGENTA (LIFR)...");
    fill_solid(leds, NUM_AIRPORTS, CRGB::Magenta);
    showLEDs();
    delay(1000);
    
    Serial.println("All YELLOW (Windy)...");
    fill_solid(leds, NUM_AIRPORTS, CRGB::Yellow);
    showLEDs();
    delay(1000);
    
    Serial.println("Chase pattern...");
    for (int i = 0; i < NUM_AIRPORTS; i++) {
        fill_solid(leds, NUM_AIRPORTS, CRGB::Black);
        leds[i] = CRGB::White;
        showLEDs();
        Serial.printf("  LED %d (%s) ON\n", i, airports[i]);
        delay(100);
    }
    
    Serial.println("All OFF...");
    fill_solid(leds, NUM_AIRPORTS, CRGB::Black);
    showLEDs();
    delay(500);
    
    Serial.println("=== TEST COMPLETE ===\n");
}

// ============================================================================
// WiFi Connection
// ============================================================================
bool connectWiFi() {
    if (ledStatus) {
        fill_solid(leds, NUM_AIRPORTS, CRGB::Orange);
        FastLED.show();
    }
    
    WiFi.mode(WIFI_STA);
    WiFi.hostname("ESP8266-METAR-Map");
    
    Serial.print("Connecting to WiFi");
    WiFi.begin(ssid, pass);
    
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < WIFI_TIMEOUT) {
        Serial.print(".");
        delay(1000);
        attempts++;
    }
    
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println(" FAILED!");
        fill_solid(leds, NUM_AIRPORTS, CRGB::Orange);
        FastLED.show();
        ledStatus = true;
        return false;
    }
    
    Serial.println(" OK!");
    Serial.print("Connected to WiFi: ");
    Serial.println(WiFi.SSID());
    Serial.print("IP: ");
    Serial.println(WiFi.localIP());
    
    if (ledStatus) {
        fill_solid(leds, NUM_AIRPORTS, CRGB::Purple);
        FastLED.show();
    }
    ledStatus = false;
    return true;
}

// ============================================================================
// Convert Unix timestamp to ISO format string
// ============================================================================
String convertUnixToISO(String unixTimestampStr) {
    // Convert string to long
    unsigned long unixTime = unixTimestampStr.toInt();
    
    // Calculate date/time components from Unix timestamp
    unsigned long seconds = unixTime % 60;
    unsigned long minutes = (unixTime / 60) % 60;
    unsigned long hours = (unixTime / 3600) % 24;
    unsigned long days = unixTime / 86400;
    
    // Calculate year, month, day (simplified - starting from 1970)
    int year = 1970;
    int daysInYear = 365;
    
    while (days >= daysInYear) {
        days -= daysInYear;
        year++;
        // Leap year check
        if ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0)) {
            daysInYear = 366;
        } else {
            daysInYear = 365;
        }
    }
    
    // Days in each month
    int daysInMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0)) {
        daysInMonth[1] = 29; // Leap year
    }
    
    int month = 0;
    while (days >= daysInMonth[month]) {
        days -= daysInMonth[month];
        month++;
    }
    month++; // Convert to 1-based
    int day = days + 1; // Convert to 1-based
    
    // Format as ISO: "YYYY-MM-DDTHH:MM:SSZ"
    char buffer[21];
    snprintf(buffer, sizeof(buffer), "%04d-%02d-%02dT%02d:%02d:%02dZ",
             year, month, day, (int)hours, (int)minutes, (int)seconds);
    
    return String(buffer);
}

// ============================================================================
// Convert UTC timestamp to local time and format for display
// ============================================================================
String formatTimestampForDisplay(String utcTimestamp) {
    if (utcTimestamp.length() < 16) return "";
    
    // Parse UTC timestamp: YYYY-MM-DDTHH:MM:SS
    int year = utcTimestamp.substring(0, 4).toInt();
    int month = utcTimestamp.substring(5, 7).toInt();
    int day = utcTimestamp.substring(8, 10).toInt();
    int hour = utcTimestamp.substring(11, 13).toInt();
    int minute = utcTimestamp.substring(14, 16).toInt();
    
    // Apply timezone offset
    hour += TIMEZONE_OFFSET_HOURS;
    
    // Handle day/month/year rollover when adjusting hours
    if (hour < 0) {
        hour += 24;
        day -= 1;
        if (day < 1) {
            month -= 1;
            if (month < 1) {
                month = 12;
                year -= 1;
            }
            // Simple day calculation (doesn't handle all edge cases perfectly)
            if (month == 2) day = 28;
            else if (month == 4 || month == 6 || month == 9 || month == 11) day = 30;
            else day = 31;
        }
    } else if (hour >= 24) {
        hour -= 24;
        day += 1;
        // Simple day overflow (doesn't handle all edge cases perfectly)
        int maxDay = 31;
        if (month == 2) maxDay = 28;
        else if (month == 4 || month == 6 || month == 9 || month == 11) maxDay = 30;
        
        if (day > maxDay) {
            day = 1;
            month += 1;
            if (month > 12) {
                month = 1;
                year += 1;
            }
        }
    }
    
    // Format as "YYYY-MM-DD HH:MM"
    char buffer[20];
    snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d %02d:%02d",
             year, month, day, hour, minute);
    
    return String(buffer);
}

// ============================================================================
// Get UTC offset label (e.g., "UTC-8" or "UTC+5")
// ============================================================================
String getUTCLabel() {
    if (TIMEZONE_OFFSET_HOURS >= 0) {
        return "UTC+" + String(TIMEZONE_OFFSET_HOURS);
    } else {
        return "UTC" + String(TIMEZONE_OFFSET_HOURS);
    }
}

// ============================================================================
// Build airport list for API query
// ============================================================================
String buildAirportList() {
    String list = "";
    bool first = true;
    
    for (int i = 0; i < NUM_AIRPORTS; i++) {
        String apt = airports[i];
        if (apt != "NULL" && apt != "VFR" && apt != "MVFR" && 
            apt != "WVFR" && apt != "IFR" && apt != "LIFR") {
            if (!first) list += ",";
            list += apt;
            first = false;
        }
    }
    return list;
}

// ============================================================================
// Find LED index for airport
// ============================================================================
int findAirportLed(const String& icao) {
    for (int i = 0; i < NUM_AIRPORTS; i++) {
        if (icao == airports[i]) {
            return i;
        }
    }
    return -1;
}

// ============================================================================
// Get LED color based on flight category
// ============================================================================
CRGB getCategoryColor(const String& category, int windSpeed, int windGust) {
    if (category == "LIFR") return CRGB::Magenta;
    if (category == "IFR") return CRGB::Red;
    if (category == "MVFR") return CRGB::Blue;
    if (category == "VFR") {
        if (DO_WINDS && (windSpeed > WIND_THRESHOLD || windGust > WIND_THRESHOLD)) {
            return CRGB::Yellow;
        }
        return CRGB::Green;
    }
    return CRGB(32, 32, 32);  // Dim white for unknown
}

// ============================================================================
// Find matching closing brace (handles nested objects/arrays)
// ============================================================================
int findMatchingBrace(const String& json, int openPos) {
    int depth = 0;
    bool inString = false;
    
    for (int i = openPos; i < (int)json.length(); i++) {
        char c = json[i];
        
        // Handle string contents (ignore braces inside strings)
        if (c == '"' && (i == 0 || json[i-1] != '\\')) {
            inString = !inString;
            continue;
        }
        
        if (inString) continue;
        
        if (c == '{' || c == '[') {
            depth++;
        } else if (c == '}' || c == ']') {
            depth--;
            if (depth == 0) {
                return i;
            }
        }
    }
    return -1;  // No matching brace found
}

// ============================================================================
// JSON Helper Functions
// ============================================================================
String extractJsonString(const String& json, const char* key) {
    // Try with quotes first: "key":"value"
    String search = "\"" + String(key) + "\":\"";
    int start = json.indexOf(search);
    if (start >= 0) {
        start += search.length();
        int end = json.indexOf("\"", start);
        if (end >= 0) {
            return json.substring(start, end);
        }
    }
    
    // Try without quotes for the value: "key":value
    search = "\"" + String(key) + "\":";
    start = json.indexOf(search);
    if (start >= 0) {
        start += search.length();
        // Skip whitespace
        while (start < (int)json.length() && json[start] == ' ') start++;
        // If it's a quoted string
        if (json[start] == '"') {
            start++;
            int end = json.indexOf("\"", start);
            if (end >= 0) return json.substring(start, end);
        }
        // Otherwise read until comma or }
        int end = start;
        while (end < (int)json.length() && json[end] != ',' && json[end] != '}') end++;
        return json.substring(start, end);
    }
    
    return "";
}

int extractJsonInt(const String& json, const char* key) {
    String search = "\"" + String(key) + "\":";
    int start = json.indexOf(search);
    if (start < 0) return 0;
    start += search.length();
    while (start < (int)json.length() && (json[start] == ' ' || json[start] == '\t')) start++;
    String num = "";
    while (start < (int)json.length() && (isDigit(json[start]) || json[start] == '-')) {
        num += json[start++];
    }
    return num.toInt();
}

float extractJsonFloat(const String& json, const char* key) {
    String search = "\"" + String(key) + "\":";
    int start = json.indexOf(search);
    if (start < 0) return 0;
    start += search.length();
    while (start < (int)json.length() && (json[start] == ' ' || json[start] == '"')) start++;
    String num = "";
    while (start < (int)json.length() && (isDigit(json[start]) || json[start] == '.' || json[start] == '-')) {
        num += json[start++];
    }
    return num.toFloat();
}

// ============================================================================
// Fetch and parse METAR data
// ============================================================================
bool getMetars() {
    lightningLeds.clear();
    
    // Track which airports got data
    bool gotData[NUM_AIRPORTS] = {false};
    
    // Set all airport LEDs to dim white (no data yet)
    for (int i = 0; i < NUM_AIRPORTS; i++) {
        if (strcmp(airports[i], "NULL") != 0 && 
            strcmp(airports[i], "VFR") != 0 && 
            strcmp(airports[i], "MVFR") != 0 &&
            strcmp(airports[i], "WVFR") != 0 && 
            strcmp(airports[i], "IFR") != 0 && 
            strcmp(airports[i], "LIFR") != 0) {
            leds[i] = CRGB(32, 32, 32);
        }
    }
    
    String airportList = buildAirportList();
    
    WiFiClientSecure client;
    client.setInsecure();
    client.setTimeout(HTTP_TIMEOUT);
    
    Serial.println("Connecting to aviationweather.gov...");
    if (!client.connect("aviationweather.gov", 443)) {
        Serial.println("Connection failed!");
        return false;
    }
    
    Serial.println("Sending request...");
    client.print("GET /api/data/metar?ids=" + airportList + "&format=json HTTP/1.1\r\n");
    client.print("Host: aviationweather.gov\r\n");
    client.print("User-Agent: ESP8266-METAR/1.0\r\n");
    client.print("Connection: close\r\n\r\n");
    
    // Wait for response
    unsigned long timeout = millis();
    while (client.available() == 0) {
        if (millis() - timeout > HTTP_TIMEOUT) {
            Serial.println("Timeout!");
            client.stop();
            return false;
        }
        delay(100);
        yield();
    }
    
    // Skip headers
    while (client.connected()) {
        String line = client.readStringUntil('\n');
        if (line == "\r" || line.length() == 1) break;
        yield();
    }
    
    // Read entire JSON response
    Serial.println("Reading JSON...");
    String json = "";
    json.reserve(12000);  // Reserve space for ~10KB response
    
    timeout = millis();
    while (client.connected() || client.available()) {
        if (client.available()) {
            json += (char)client.read();
            timeout = millis();
        }
        if (millis() - timeout > 15000) break;
        yield();
    }
    client.stop();
    
    Serial.printf("Received %d bytes\n", json.length());
    
    // Parse each METAR object
    Serial.println("Parsing METARs...");
    int metarCount = 0;
    int searchStart = 0;
    
    while (true) {
        // Find next object
        int objStart = json.indexOf('{', searchStart);
        if (objStart < 0) break;
        
        // Find matching closing brace (handle nested objects/arrays)
        int objEnd = findMatchingBrace(json, objStart);
        if (objEnd < 0) break;
        
        String obj = json.substring(objStart, objEnd + 1);
        searchStart = objEnd + 1;
        
        // Extract fields
        String station = extractJsonString(obj, "icaoId");
        String category = extractJsonString(obj, "fltCat");
        int wdir = extractJsonInt(obj, "wdir");
        int wspd = extractJsonInt(obj, "wspd");
        int wgst = extractJsonInt(obj, "wgst");
        float visib = extractJsonFloat(obj, "visib");
        float temp = extractJsonFloat(obj, "temp");
        float dewp = extractJsonFloat(obj, "dewp");
        String wxString = extractJsonString(obj, "wxString");
        String obsTime = extractJsonString(obj, "obsTime");  // Get observation time
        
        if (station.length() == 0) continue;
        
        metarCount++;
        
        // Save the first observation time as our update timestamp
        if (metarCount == 1 && obsTime.length() > 0) {
            // Check if obsTime is a Unix timestamp (all digits) or ISO format
            bool isUnixTimestamp = true;
            for (unsigned int i = 0; i < obsTime.length(); i++) {
                if (!isDigit(obsTime.charAt(i))) {
                    isUnixTimestamp = false;
                    break;
                }
            }
            
            if (isUnixTimestamp) {
                lastUpdateTime = convertUnixToISO(obsTime);
            } else {
                lastUpdateTime = obsTime;
                // Add Z suffix if not present
                if (!lastUpdateTime.endsWith("Z")) {
                    lastUpdateTime += "Z";
                }
            }
        }
        
        int ledIdx = findAirportLed(station);
        
        if (ledIdx >= 0) {
            gotData[ledIdx] = true;  // Mark that we got data for this airport
            
            CRGB color = getCategoryColor(category, wspd, wgst);
            leds[ledIdx] = color;
            
            // Store data for display cycling
            airportData[ledIdx].station = station;
            airportData[ledIdx].category = category;
            airportData[ledIdx].windDir = wdir;
            airportData[ledIdx].windSpeed = wspd;
            airportData[ledIdx].windGust = wgst;
            airportData[ledIdx].visibility = visib;
            airportData[ledIdx].temp = temp;
            airportData[ledIdx].dewpoint = dewp;
            airportData[ledIdx].hasData = true;
            
            Serial.printf("%s: LED %d, %s, Wind %03d@%02dG%02d\n", 
                          station.c_str(), ledIdx, category.c_str(),
                          wdir, wspd, wgst);
            
            // Check for thunderstorm
            if (wxString.indexOf("TS") >= 0) {
                lightningLeds.push_back(ledIdx);
                Serial.println("  ^ Thunderstorm!");
            }
        }
        
        yield();
    }
    
    Serial.printf("\nParsed %d METARs total\n", metarCount);
    
    // Show airports with no data
    Serial.println("Airports with NO DATA:");
    for (int i = 0; i < NUM_AIRPORTS; i++) {
        if (strcmp(airports[i], "NULL") != 0 && 
            strcmp(airports[i], "VFR") != 0 && 
            strcmp(airports[i], "MVFR") != 0 &&
            strcmp(airports[i], "WVFR") != 0 && 
            strcmp(airports[i], "IFR") != 0 && 
            strcmp(airports[i], "LIFR") != 0) {
            if (!gotData[i]) {
                Serial.printf("  LED %d: %s\n", i, airports[i]);
            }
        }
    }
    
    // Set legend LEDs
    for (int i = 0; i < NUM_AIRPORTS; i++) {
        if (strcmp(airports[i], "VFR") == 0)       leds[i] = CRGB::Green;
        else if (strcmp(airports[i], "WVFR") == 0) leds[i] = CRGB::Yellow;
        else if (strcmp(airports[i], "MVFR") == 0) leds[i] = CRGB::Blue;
        else if (strcmp(airports[i], "IFR") == 0)  leds[i] = CRGB::Red;
        else if (strcmp(airports[i], "LIFR") == 0) leds[i] = CRGB::Magenta;
    }
    
    // Debug: Print all LED colors before showing
    Serial.println("\nLED colors before FastLED.show():");
    for (int i = 0; i < NUM_AIRPORTS; i++) {
        Serial.printf("  LED %d (%s): R=%d G=%d B=%d\n", 
                      i, airports[i], leds[i].r, leds[i].g, leds[i].b);
    }
    
    Serial.println("\nCalling FastLED.show()...");
    
    // Multiple attempts to overcome WiFi timing interference
    for (int attempt = 0; attempt < 10; attempt++) {
        yield();
        delay(30);
        FastLED.show();
    }
    
    Serial.println("Done!");
    
    // Update timestamp if we got data
    // Log the observation timestamp (already set from first METAR's obsTime)
    if (metarCount > 0 && lastUpdateTime.length() > 0) {
        Serial.printf("METAR Observation Time (UTC): %s\n", lastUpdateTime.c_str());
    }
    
    return metarCount > 0;
}

// ============================================================================
// Lightning effect
// ============================================================================
void doLightningEffect() {
    std::vector<CRGB> originalColors(lightningLeds.size());
    
    for (size_t i = 0; i < lightningLeds.size(); i++) {
        int ledIdx = lightningLeds[i];
        originalColors[i] = leds[ledIdx];
        leds[ledIdx] = CRGB::White;
    }
    
    FastLED.show();
    delay(50);
    
    for (size_t i = 0; i < lightningLeds.size(); i++) {
        leds[lightningLeds[i]] = originalColors[i];
    }
    
    FastLED.show();
}

// ============================================================================
// Display Functions
// ============================================================================
void displayIntro() {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(WHITE);
    display.setCursor(0, 10);
    display.println("Simon's Los Angeles");
    display.println("VFR Sectional Map");
    display.println("");
    display.print("Version: ");
    display.println(VERSION);
    display.display();
}

// Cycle to next airport with data and display it
void cycleDisplay() {
    // Find next airport with data
    int startIdx = currentDisplayIndex;
    do {
        currentDisplayIndex++;
        if (currentDisplayIndex >= NUM_AIRPORTS) {
            currentDisplayIndex = 6;  // Start from first real airport (skip legend LEDs 0-5)
        }
        
        // Check if this airport has data
        if (airportData[currentDisplayIndex].hasData) {
            displayAirport(currentDisplayIndex);
            return;
        }
    } while (currentDisplayIndex != startIdx);
    
    // No airports with data found, show intro
    displayIntro();
}

// Display a specific airport's METAR data
void displayAirport(int idx) {
    if (!airportData[idx].hasData) return;
    
    display.clearDisplay();
    display.setTextSize(1);
    
    display.setTextColor(BLACK, WHITE);
    display.setCursor(0, 0);
    display.println("LA/OC METAR MAP      ");
    
    display.setTextColor(WHITE, BLACK);
    display.print("Airport: ");
    display.print(airportData[idx].station);
    display.print(" ");
    display.println(airportData[idx].category);
    
    display.print("Wind: ");
    if (airportData[idx].windDir == 0 && airportData[idx].windSpeed == 0) {
        display.println("Calm");
    } else {
        display.printf("%03d@%02d", airportData[idx].windDir, airportData[idx].windSpeed);
        if (airportData[idx].windGust > 0) {
            display.print("G");
            display.print(airportData[idx].windGust);
        }
        display.println("kt");
    }
    
    display.print("Visibility: ");
    if (airportData[idx].visibility >= 10) {
        display.println("10+ SM");
    } else {
        display.print(airportData[idx].visibility, 1);
        display.println(" SM");
    }
    
    display.print("Temp: ");
    display.print((int)airportData[idx].temp);
    display.print("C Dew: ");
    display.print((int)airportData[idx].dewpoint);
    display.println("C");
    
    // Display ISO timestamp at the bottom
    if (lastUpdateTime.length() > 0) {
        // Show full ISO timestamp (UTC): "2025-01-15T14:30:00Z"
        display.print(lastUpdateTime);
        if (!lastUpdateTime.endsWith("Z")) {
            display.print("Z");
        }
        display.println();
    }
    
    display.display();
}
