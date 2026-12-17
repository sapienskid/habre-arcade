#include "habre_engine.h"
#include "habre_games.h"
#include "habre_web.h"

constexpr size_t MAX_GAMES = 32;
static const GameEntry* games[MAX_GAMES];
static size_t numGames = 0;

static size_t selectedIdx = 0;
static size_t scrollOffset = 0;
static bool inGame = false;
static uint32_t comboExitStartMs = 0;
static uint32_t centerHoldStartMs = 0;
static bool globalPause = false;
static bool waitCenterRelease = false;
static uint8_t globalPauseChoice = 0;

static void renderGlobalPauseOverlay() {
    display.fillRect(16, 13, 96, 38, SH110X_BLACK);
    display.drawRect(16, 13, 96, 38, SH110X_WHITE);
    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);
    display.setCursor(46, 16);
    display.print(F("PAUSED"));
    display.drawFastHLine(20, 25, 88, SH110X_WHITE);
    display.setCursor(24, 29);
    display.print(globalPauseChoice == 0 ? F("> RESUME") : F("  RESUME"));
    display.setCursor(24, 39);
    display.print(globalPauseChoice == 1 ? F("> BACK TO MENU") : F("  BACK TO MENU"));
    display.display();
}

static void addGameGroup(const GameEntry* list, size_t count) {
    for (size_t i = 0; i < count && numGames < MAX_GAMES; i++) {
        games[numGames++] = &list[i];
    }
}

static void renderLauncher(uint32_t now) {
    display.clearDisplay();
    display.drawRect(0, 0, OLED_WIDTH, OLED_HEIGHT, SH110X_WHITE);

    // Header bar
    display.fillRect(0, 0, OLED_WIDTH, 11, SH110X_WHITE);
    display.setTextColor(SH110X_BLACK);
    display.setTextSize(1);
    display.setCursor(3, 2);
    display.print(F("HABRE"));

    display.setCursor(44, 2);
    display.print(habreWebHasClients() ? F("[LIVE]") : F("[AP]"));

    display.setCursor(90, 2);
    display.printf("%2u/%2u", (unsigned)(selectedIdx + 1), (unsigned)numGames);

    // Scrollable 4-row game list
    constexpr size_t VISIBLE_ROWS = 4;
    if (selectedIdx < scrollOffset) scrollOffset = selectedIdx;
    if (selectedIdx >= scrollOffset + VISIBLE_ROWS) scrollOffset = selectedIdx - VISIBLE_ROWS + 1;

    display.setTextColor(SH110X_WHITE);
    for (size_t row = 0; row < VISIBLE_ROWS; row++) {
        size_t idx = scrollOffset + row;
        if (idx >= numGames) break;
        int16_t y = 14 + row * 10;
        if (idx == selectedIdx) {
            display.fillRect(2, y - 1, OLED_WIDTH - 4, 9, SH110X_WHITE);
            display.setTextColor(SH110X_BLACK);
        } else {
            display.setTextColor(SH110X_WHITE);
        }
        display.setCursor(4, y);
        display.print(idx == selectedIdx ? F(">") : F(" "));
        display.print(games[idx]->name);

        // Right-aligned short category tag
        display.setCursor(92, y);
        display.printf("%.5s", games[idx]->category);
    }

    // Footer
    display.setTextColor(SH110X_WHITE);
    display.drawFastHLine(2, 54, OLED_WIDTH - 4, SH110X_WHITE);
    display.setCursor(6, 56);
    if (((now / 2500) & 1) == 0) {
        display.print(F("UP/DN:SEL  CTR:PLAY"));
    } else {
        display.print(F("WEB: 192.168.4.1"));
    }

    display.display();
}

// --- Built-in Settings Screen ---
namespace HabreSettingsScreen {
static uint8_t sel = 0;
static uint32_t calMsgUntil = 0;
constexpr uint8_t NUM_ITEMS = 7;

void start() {
    sel = 0;
    calMsgUntil = 0;
    sfxPlay(SFX_UI_CLICK, 2);
}

void update(uint32_t now) {
    if (btnJustPressed(B_UP)) {
        sel = (sel == 0) ? (NUM_ITEMS - 1) : (sel - 1);
        sfxPlay(SFX_UI_CLICK, 2);
    } else if (btnJustPressed(B_DOWN)) {
        sel = (sel + 1) % NUM_ITEMS;
        sfxPlay(SFX_UI_CLICK, 2);
    } else if (btnJustPressed(B_LEFT)) {
        habreReturnToMenu = true;
    } else if (btnJustPressed(B_CENTER) || btnJustPressed(B_RIGHT)) {
        HabreSettings& s = habreSettings();
        switch (sel) {
            case 0:
                s.soundEnabled = !s.soundEnabled;
                if (!s.soundEnabled) sfxStop();
                habreSaveSettings();
                sfxPlay(SFX_UI_CLICK, 3);
                break;
            case 1:
                s.imuEnabled = !s.imuEnabled;
                habreSaveSettings();
                sfxPlay(SFX_UI_CLICK, 3);
                break;
            case 2:
                s.invertRoll = !s.invertRoll;
                habreSaveSettings();
                sfxPlay(SFX_UI_CLICK, 3);
                break;
            case 3:
                s.invertOled = !s.invertOled;
                display.invertDisplay(s.invertOled);
                habreSaveSettings();
                sfxPlay(SFX_UI_CLICK, 3);
                break;
            case 4:
                s.webEnabled = !s.webEnabled;
                habreWebSetEnabled(s.webEnabled);
                habreSaveSettings();
                sfxPlay(SFX_UI_CLICK, 3);
                break;
            case 5:
                habreImuCalibrate();
                calMsgUntil = now + 1200;
                sfxPlay(SFX_GOOD, 3);
                break;
            case 6:
                habreReturnToMenu = true;
                break;
        }
    }
}

void render(uint32_t now) {
    display.clearDisplay();
    display.fillRect(0, 0, OLED_WIDTH, 11, SH110X_WHITE);
    display.setTextColor(SH110X_BLACK);
    display.setTextSize(1);
    display.setCursor(4, 2);
    display.print(F("HABRE SETTINGS"));

    const HabreSettings& s = habreSettings();
    const char* labels[NUM_ITEMS] = {
        "SOUND",
        "TILT (IMU)",
        "INVERT TILT",
        "INVERT OLED",
        "WEB MIRROR",
        "CAL. IMU ZERO",
        "BACK TO MENU"
    };
    const char* vals[NUM_ITEMS] = {
        s.soundEnabled ? "ON" : "OFF",
        s.imuEnabled   ? "ON" : "OFF",
        s.invertRoll   ? "YES" : "NO",
        s.invertOled   ? "YES" : "NO",
        s.webEnabled   ? "ON" : "OFF",
        (now < calMsgUntil) ? "DONE!" : "SET",
        ""
    };

    constexpr uint8_t VIS = 4;
    uint8_t off = (sel >= VIS) ? (sel - VIS + 1) : 0;
    for (uint8_t row = 0; row < VIS; row++) {
        uint8_t idx = off + row;
        if (idx >= NUM_ITEMS) break;
        int16_t y = 14 + row * 10;
        if (idx == sel) {
            display.fillRect(2, y - 1, OLED_WIDTH - 4, 9, SH110X_WHITE);
            display.setTextColor(SH110X_BLACK);
        } else {
            display.setTextColor(SH110X_WHITE);
        }
        display.setCursor(4, y);
        display.print(idx == sel ? F(">") : F(" "));
        display.print(labels[idx]);
        if (vals[idx][0]) {
            display.setCursor(98, y);
            display.print(vals[idx]);
        }
    }

    display.setTextColor(SH110X_WHITE);
    display.drawFastHLine(2, 54, OLED_WIDTH - 4, SH110X_WHITE);
    display.setCursor(6, 56);
    display.print(F("CTR:TOGGLE  <:BACK"));
    display.display();
}
} // namespace HabreSettingsScreen

static const GameEntry SETTINGS_ENTRY = {
    "SETTINGS", "SYS", HabreSettingsScreen::start, HabreSettingsScreen::update, HabreSettingsScreen::render
};

void setup() {
    habreInitHardware();
    habreWebInit();
    habreWebSetEnabled(habreSettings().webEnabled);
    showHabreBootSplash();

    const GameEntry* list = nullptr;
    size_t count = 0;
    registerArcade1Games(list, count);
    addGameGroup(list, count);
    registerArcade2Games(list, count);
    addGameGroup(list, count);
    registerPuzzleGames(list, count);
    addGameGroup(list, count);
    registerRunnerToyGames(list, count);
    addGameGroup(list, count);
    registerExtra1Games(list, count);
    addGameGroup(list, count);
    registerExtra2Games(list, count);
    addGameGroup(list, count);
    addGameGroup(&SETTINGS_ENTRY, 1);

    Serial.printf("HABRE loaded %u games.\n", (unsigned)numGames);
}

void loop() {
    uint32_t now = millis();
    habreConsumeButtons();
    habreImuUpdate();

    if (!inGame) {
        if (numGames > 0) {
            if (btnJustPressed(B_UP)) {
                selectedIdx = (selectedIdx == 0) ? (numGames - 1) : (selectedIdx - 1);
                sfxPlay(SFX_UI_CLICK, 2);
            } else if (btnJustPressed(B_DOWN)) {
                selectedIdx = (selectedIdx + 1) % numGames;
                sfxPlay(SFX_UI_CLICK, 2);
            } else if (btnJustPressed(B_CENTER)) {
                habreReturnToMenu = false;
                inGame = true;
                comboExitStartMs = 0;
                centerHoldStartMs = 0;
                globalPause = false;
                waitCenterRelease = false;
                sfxStop();
                games[selectedIdx]->start();
            }
        }
        renderLauncher(now);
    } else if (globalPause) {
        if (waitCenterRelease) {
            if (!btnHeld(B_CENTER)) waitCenterRelease = false;
        } else {
            if (btnJustPressed(B_UP) || btnJustPressed(B_DOWN)) {
                globalPauseChoice ^= 1;
                sfxPlay(SFX_UI_CLICK, 3);
            } else if (btnJustPressed(B_LEFT)) {
                globalPause = false;
                inGame = false;
                habreReturnToMenu = false;
                sfxStop();
                sfxPlay(SFX_UI_CLICK, 3);
            } else if (btnJustPressed(B_CENTER)) {
                if (globalPauseChoice == 0) {
                    globalPause = false;
                    centerHoldStartMs = 0;
                    sfxPlay(SFX_UI_CLICK, 3);
                } else {
                    globalPause = false;
                    inGame = false;
                    habreReturnToMenu = false;
                    sfxStop();
                    sfxPlay(SFX_UI_CLICK, 3);
                }
            }
        }
        if (globalPause) renderGlobalPauseOverlay();
    } else {
        // Long-press CENTER (> 850 ms) opens universal Pause / Back to Menu overlay
        if (btnHeld(B_CENTER)) {
            if (centerHoldStartMs == 0) centerHoldStartMs = now;
            else if (now - centerHoldStartMs >= 850) {
                globalPause = true;
                globalPauseChoice = 1; // Default highlight BACK TO MENU for quick exit
                waitCenterRelease = true;
                sfxStop();
                sfxPlay(SFX_UI_CLICK, 4);
                renderGlobalPauseOverlay();
                habreWebBroadcastFrame(display.getBuffer());
                return;
            }
        } else {
            centerHoldStartMs = 0;
        }

        // Universal fast escape: hold LEFT + RIGHT together for 500 ms
        if (btnHeld(B_LEFT) && btnHeld(B_RIGHT)) {
            if (comboExitStartMs == 0) comboExitStartMs = now;
            else if (now - comboExitStartMs >= 500) {
                habreReturnToMenu = true;
            }
        } else {
            comboExitStartMs = 0;
        }

        games[selectedIdx]->update(now);
        if (habreReturnToMenu) {
            habreReturnToMenu = false;
            inGame = false;
            sfxStop();
            sfxPlay(SFX_UI_CLICK, 3);
        } else {
            games[selectedIdx]->render(now);
        }
    }

    // Stream exact 1024-byte OLED framebuffer to any connected web browser
    habreWebBroadcastFrame(display.getBuffer());
}
