// ============================================================================
// leds.ino -- LED strip helpers and visual effects.
// ============================================================================

// FastLED.show() can glitch under WiFi timing; retry a few times.
void showLEDs() {
    for (int attempt = 0; attempt < 10; attempt++) {
        yield();
        delay(30);
        FastLED.show();
    }
}

// Mapping aid: light a single LED white (all others off) so you can see which
// physical airport position it lights up. Used by the 'led'/'next'/'prev'
// serial commands to rebuild the airports[] order for a new map.
void identifyLed(int n) {
    if (n < 0 || n >= NUM_AIRPORTS) {
        Serial.printf("LED index out of range (valid: 0-%d)\n", NUM_AIRPORTS - 1);
        return;
    }
    mappingMode = true;  // hold this LED + its OLED label until the next command/update
    fill_solid(leds, NUM_AIRPORTS, CRGB::Black);
    leds[n] = CRGB::White;
    showLEDs();
    Serial.printf("LED %d is ON (all others off) -- note which airport lights up.\n", n);

    display.clearDisplay();
    display.setTextColor(WHITE);
    display.setTextSize(3);
    display.setCursor(0, 4);
    display.printf("LED %d", n);
    display.setTextSize(1);
    display.setCursor(0, 44);
    display.println("Which airport is");
    display.println("lit on the map?");
    display.display();
}

// Map a flight category (plus wind) to an LED color.
CRGB getCategoryColor(const String& category, int windSpeed, int windGust) {
    if (category == "LIFR") return CRGB::Magenta;
    if (category == "IFR")  return CRGB::Red;
    if (category == "MVFR") return CRGB::Blue;
    if (category == "VFR") {
        if (DO_WINDS && (windSpeed > WIND_THRESHOLD || windGust > WIND_THRESHOLD)) {
            return CRGB::Yellow;
        }
        return CRGB::Green;
    }
    return CRGB(32, 32, 32);  // dim white for unknown
}

// Brief white flash on any airports currently reporting thunderstorms.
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

// Full color-cycle / chase self-test (triggered by the 'test' serial command).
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
