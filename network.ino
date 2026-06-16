// ============================================================================
// network.ino -- WiFi connection and METAR fetch/parse.
//
// Uses ESP8266HTTPClient (handles HTTPS + chunked transfer cleanly) and
// ArduinoJson (streaming parse with a field filter to keep memory low).
// ============================================================================

// Connect to WiFi, showing orange (trying) / purple (connected) on the strip.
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

// Comma-separated ICAO list for the API query (skips legend pseudo-entries).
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

// LED index for a given ICAO code, or -1 if it isn't on the map.
int findAirportLed(const String& icao) {
    for (int i = 0; i < NUM_AIRPORTS; i++) {
        if (icao == airports[i]) return i;
    }
    return -1;
}

// True for the six legend/pseudo entries that aren't real airports.
bool isLegendEntry(const char* code) {
    return strcmp(code, "NULL") == 0 || strcmp(code, "VFR")  == 0 ||
           strcmp(code, "MVFR") == 0 || strcmp(code, "WVFR") == 0 ||
           strcmp(code, "IFR")  == 0 || strcmp(code, "LIFR") == 0;
}

// Fetch METARs, color the LEDs, and cache per-airport data for the OLED.
bool getMetars() {
    mappingMode = false;  // a weather refresh ends any LED-mapping session
    lightningLeds.clear();
    bool gotData[NUM_AIRPORTS] = {false};

    // Dim white = "no data yet" for every real airport.
    for (int i = 0; i < NUM_AIRPORTS; i++) {
        if (!isLegendEntry(airports[i])) {
            leds[i] = CRGB(32, 32, 32);
        }
    }

    String url = "https://aviationweather.gov/api/data/metar?ids=" +
                 buildAirportList() + "&format=json";

    WiFiClientSecure client;
    client.setInsecure();

    HTTPClient https;
    https.setTimeout(HTTP_TIMEOUT);
    https.setUserAgent("ESP8266-METAR/2.0");

    Serial.println("Requesting METARs from aviationweather.gov...");
    if (!https.begin(client, url)) {
        Serial.println("Unable to start HTTPS request!");
        return false;
    }

    int httpCode = https.GET();
    if (httpCode != HTTP_CODE_OK) {
        Serial.printf("HTTP GET failed: %d %s\n", httpCode,
                      https.errorToString(httpCode).c_str());
        https.end();
        return false;
    }

    // Only keep the fields we use -- keeps the parsed document small.
    JsonDocument filter;
    JsonObject filterFields = filter.add<JsonObject>();
    filterFields["icaoId"]   = true;
    filterFields["fltCat"]   = true;
    filterFields["wdir"]     = true;
    filterFields["wspd"]     = true;
    filterFields["wgst"]     = true;
    filterFields["visib"]    = true;
    filterFields["temp"]     = true;
    filterFields["dewp"]     = true;
    filterFields["wxString"] = true;
    filterFields["obsTime"]  = true;

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, https.getStream(),
                                               DeserializationOption::Filter(filter));
    https.end();

    if (err) {
        Serial.printf("JSON parse failed: %s\n", err.c_str());
        return false;
    }

    Serial.println("Parsing METARs...");
    int metarCount = 0;

    for (JsonObject m : doc.as<JsonArray>()) {
        String station = m["icaoId"] | "";
        if (station.length() == 0) continue;

        String category = m["fltCat"] | "";
        int wdir = m["wdir"] | 0;
        int wspd = m["wspd"] | 0;
        int wgst = m["wgst"] | 0;
        float visib = m["visib"].as<float>();   // handles numbers and "10+" strings
        float temp  = m["temp"].as<float>();
        float dewp  = m["dewp"].as<float>();
        const char* wx = m["wxString"] | "";
        unsigned long obsEpoch = m["obsTime"] | 0UL;

        metarCount++;
        if (metarCount == 1 && obsEpoch > 0) {
            lastUpdateEpoch = (time_t)obsEpoch;
        }

        int ledIdx = findAirportLed(station);
        if (ledIdx < 0) { yield(); continue; }

        gotData[ledIdx] = true;
        leds[ledIdx] = getCategoryColor(category, wspd, wgst);

        airportData[ledIdx].station    = station;
        airportData[ledIdx].category   = category;
        airportData[ledIdx].windDir    = wdir;
        airportData[ledIdx].windSpeed  = wspd;
        airportData[ledIdx].windGust   = wgst;
        airportData[ledIdx].visibility = visib;
        airportData[ledIdx].temp       = temp;
        airportData[ledIdx].dewpoint   = dewp;
        airportData[ledIdx].hasData    = true;

        Serial.printf("%s: LED %d, %s, Wind %03d @ %02dG%02d\n",
                      station.c_str(), ledIdx, category.c_str(), wdir, wspd, wgst);

        if (strstr(wx, "TS") != nullptr) {
            lightningLeds.push_back(ledIdx);
            Serial.println("  ^ Thunderstorm!");
        }
        yield();
    }

    Serial.printf("\nParsed %d METARs total\n", metarCount);

    // Report any airports the API didn't return data for.
    Serial.println("Airports with NO DATA:");
    for (int i = 0; i < NUM_AIRPORTS; i++) {
        if (!isLegendEntry(airports[i]) && !gotData[i]) {
            Serial.printf("  LED %d: %s\n", i, airports[i]);
        }
    }

    // Fixed legend reference colors.
    for (int i = 0; i < NUM_AIRPORTS; i++) {
        if      (strcmp(airports[i], "VFR")  == 0) leds[i] = CRGB::Green;
        else if (strcmp(airports[i], "WVFR") == 0) leds[i] = CRGB::Yellow;
        else if (strcmp(airports[i], "MVFR") == 0) leds[i] = CRGB::Blue;
        else if (strcmp(airports[i], "IFR")  == 0) leds[i] = CRGB::Red;
        else if (strcmp(airports[i], "LIFR") == 0) leds[i] = CRGB::Magenta;
    }

    Serial.println("Updating LEDs...");
    showLEDs();

    if (metarCount > 0 && lastUpdateEpoch > 0) {
        Serial.printf("METAR Observation Time (UTC): %s\n",
                      metarTimeUTC(lastUpdateEpoch).c_str());
    }

    return metarCount > 0;
}
