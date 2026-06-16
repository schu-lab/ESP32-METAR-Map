// ============================================================================
// display.ino -- OLED screens: intro + per-airport METAR readout.
// ============================================================================

void displayIntro() {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(WHITE);
    display.setCursor(0, 10);
    display.print("Simon's ");
    display.println(MAP_NAME);
    display.println("VFR Sectional Map");
    display.println("");
    display.print("Version: ");
    display.println(VERSION);
    display.display();
}

// Render one airport's cached METAR data.
void displayAirport(int idx) {
    if (!airportData[idx].hasData) return;

    display.clearDisplay();
    display.setTextSize(1);

    display.setTextColor(BLACK, WHITE);
    display.setCursor(0, 0);
    String title = String(MAP_NAME) + " METAR";
    while (title.length() < 21) title += " ";  // pad so the inverted title bar spans the row
    display.println(title);

    display.setTextColor(WHITE, BLACK);
    display.print("Airport: ");
    display.print(airportData[idx].station);
    display.print(" ");
    display.println(airportData[idx].category);

    display.print("Wind: ");
    if (airportData[idx].windDir == 0 && airportData[idx].windSpeed == 0) {
        display.println("Calm");
    } else {
        display.printf("%03d @ %02d", airportData[idx].windDir, airportData[idx].windSpeed);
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

    // Observation time, shown in local time (see TIMEZONE_OFFSET_HOURS).
    if (lastUpdateEpoch > 0) {
        display.print("Obs: ");
        display.println(metarTimeLocal(lastUpdateEpoch));
    }

    display.display();
}

// Advance to the next airport that has data and show it.
void cycleDisplay() {
    int startIdx = currentDisplayIndex;
    do {
        currentDisplayIndex++;
        if (currentDisplayIndex >= NUM_AIRPORTS) {
            currentDisplayIndex = 6;  // skip legend LEDs 0-5
        }
        if (airportData[currentDisplayIndex].hasData) {
            displayAirport(currentDisplayIndex);
            return;
        }
    } while (currentDisplayIndex != startIdx);

    displayIntro();  // nothing has data yet
}
