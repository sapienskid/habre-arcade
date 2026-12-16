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

void setup() {
    habreInitHardware();
    habreWebInit();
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
                sfxStop();
                games[selectedIdx]->start();
            }
        }
        renderLauncher(now);
    } else {
        // Universal escape: hold LEFT + RIGHT together for 500 ms to return to HABRE menu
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
