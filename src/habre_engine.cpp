#include "habre_engine.h"
#include <Wire.h>

Adafruit_SH1106G display(OLED_WIDTH, OLED_HEIGHT, &Wire, OLED_RESET, 400000UL, 400000UL);
bool habreReturnToMenu = false;

static portMUX_TYPE ioMux = portMUX_INITIALIZER_UNLOCKED;

// --- Shared Sound Effects ---
const SoundStep SFX_UI_CLICK[1] = {{true, 12}};
const SoundStep SFX_UI_START[5] = {{true, 45}, {false, 30}, {true, 45}, {false, 30}, {true, 110}};
const SoundStep SFX_GOOD[3]     = {{true, 30}, {false, 20}, {true, 60}};
const SoundStep SFX_EXPLODE[5]  = {{true, 90}, {false, 35}, {true, 60}, {false, 40}, {true, 130}};
const SoundStep SFX_FANFARE[7]  = {
    {true, 65}, {false, 35}, {true, 65}, {false, 35},
    {true, 65}, {false, 35}, {true, 180}
};

// --- Active Buzzer Sequencer (1ms Core 0) ---
static const SoundStep* sfxSteps = nullptr;
static size_t sfxLen = 0;
static size_t sfxIdx = 0;
static uint32_t sfxStepStartMs = 0;
static uint8_t sfxPrio = 0;
static SoundStep singleBeepStep = {true, 15};

void sfxStop() {
    portENTER_CRITICAL(&ioMux);
    sfxSteps = nullptr;
    sfxLen = 0;
    sfxIdx = 0;
    sfxPrio = 0;
    digitalWrite(BUZZER_PIN, LOW);
    portEXIT_CRITICAL(&ioMux);
}

bool sfxIsPlaying() {
    portENTER_CRITICAL(&ioMux);
    bool p = (sfxSteps != nullptr);
    portEXIT_CRITICAL(&ioMux);
    return p;
}

void sfxPlaySteps(const SoundStep* steps, size_t len, uint8_t prio) {
    if (!steps || len == 0) return;
    portENTER_CRITICAL(&ioMux);
    if (sfxSteps == nullptr || prio >= sfxPrio) {
        sfxSteps = steps;
        sfxLen = len;
        sfxIdx = 0;
        sfxPrio = prio;
        sfxStepStartMs = millis();
        digitalWrite(BUZZER_PIN, steps[0].on ? HIGH : LOW);
    }
    portEXIT_CRITICAL(&ioMux);
}

void sfxBeep(uint16_t ms, uint8_t prio) {
    portENTER_CRITICAL(&ioMux);
    if (sfxSteps == nullptr || prio >= sfxPrio) {
        singleBeepStep = {true, ms};
        sfxSteps = &singleBeepStep;
        sfxLen = 1;
        sfxIdx = 0;
        sfxPrio = prio;
        sfxStepStartMs = millis();
        digitalWrite(BUZZER_PIN, HIGH);
    }
    portEXIT_CRITICAL(&ioMux);
}

static void sfxUpdate(uint32_t now) {
    portENTER_CRITICAL(&ioMux);
    if (sfxSteps != nullptr && (now - sfxStepStartMs >= sfxSteps[sfxIdx].ms)) {
        sfxIdx++;
        if (sfxIdx >= sfxLen) {
            sfxSteps = nullptr;
            sfxLen = 0;
            sfxIdx = 0;
            sfxPrio = 0;
            digitalWrite(BUZZER_PIN, LOW);
        } else {
            sfxStepStartMs = now;
            digitalWrite(BUZZER_PIN, sfxSteps[sfxIdx].on ? HIGH : LOW);
        }
    }
    portEXIT_CRITICAL(&ioMux);
}

// --- Debounced Buttons (1 kHz Core 0 polling) ---
struct ButtonInput {
    uint8_t pin;
    bool raw;
    bool stable;
    uint32_t changedMs;
    bool latchedPress;
    bool justPressed;
    bool held;
    bool blockedUntilRelease;
};

static ButtonInput btns[5] = {
    {BTN_LEFT_PIN,   HIGH, HIGH, 0, false, false, false, false},
    {BTN_UP_PIN,     HIGH, HIGH, 0, false, false, false, false},
    {BTN_RIGHT_PIN,  HIGH, HIGH, 0, false, false, false, false},
    {BTN_CENTER_PIN, HIGH, HIGH, 0, false, false, false, false},
    {BTN_DOWN_PIN,   HIGH, HIGH, 0, false, false, false, false},
};

static void ioTask(void* /*param*/) {
    for (;;) {
        uint32_t now = millis();
        for (int i = 0; i < 5; i++) {
            bool r = digitalRead(btns[i].pin);
            if (r != btns[i].raw) {
                btns[i].raw = r;
                btns[i].changedMs = now;
            }
            if ((now - btns[i].changedMs) >= 8 && r != btns[i].stable) {
                btns[i].stable = r;
                if (r == HIGH) {
                    btns[i].blockedUntilRelease = false;
                } else if (!btns[i].blockedUntilRelease) {
                    portENTER_CRITICAL(&ioMux);
                    btns[i].latchedPress = true;
                    portEXIT_CRITICAL(&ioMux);
                }
            }
        }
        sfxUpdate(now);
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

void habreConsumeButtons() {
    portENTER_CRITICAL(&ioMux);
    for (int i = 0; i < 5; i++) {
        btns[i].justPressed = btns[i].latchedPress;
        btns[i].latchedPress = false;
        btns[i].held = (btns[i].stable == LOW) && !btns[i].blockedUntilRelease;
    }
    portEXIT_CRITICAL(&ioMux);
}

bool btnJustPressed(BtnIdx b) { return btns[b].justPressed; }
bool btnHeld(BtnIdx b)        { return btns[b].held; }

void habreInitHardware() {
    pinMode(BUZZER_PIN, OUTPUT);
    digitalWrite(BUZZER_PIN, LOW);

    for (int i = 0; i < 5; i++) {
        pinMode(btns[i].pin, INPUT_PULLUP);
    }
    delay(5);
    for (int i = 0; i < 5; i++) {
        bool s = digitalRead(btns[i].pin);
        btns[i].raw = s;
        btns[i].stable = s;
        if (s == LOW) {
            btns[i].blockedUntilRelease = true;
        }
    }

    Serial.begin(115200);
    delay(150);
    Serial.println(F("\n=== HABRE (Red Panda) Arcade Console ==="));

    Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
    Wire.setClock(400000UL);

    uint8_t addr = 0x3C;
    Wire.beginTransmission(0x3D);
    if (Wire.endTransmission() == 0) addr = 0x3D;

    if (!display.begin(addr, true)) {
        Serial.println(F("ERROR: SH1106 OLED init failed!"));
        while (true) delay(1000);
    }

    randomSeed(esp_random());
    xTaskCreatePinnedToCore(ioTask, "ioTask", 2048, nullptr, 2, nullptr, 0);
}

// --- Computational Red Panda (Habre) Mascot ---
void drawHabreMascot(int16_t cx, int16_t cy) {
    // Rounded fluffy ears (outer white, inner dark)
    display.fillTriangle(cx - 14, cy - 4, cx - 12, cy - 16, cx - 4, cy - 10, SH110X_WHITE);
    display.fillTriangle(cx + 14, cy - 4, cx + 12, cy - 16, cx + 4, cy - 10, SH110X_WHITE);
    display.fillTriangle(cx - 12, cy - 6, cx - 11, cy - 13, cx - 6, cy - 9, SH110X_BLACK);
    display.fillTriangle(cx + 12, cy - 6, cx + 11, cy - 13, cx + 6, cy - 9, SH110X_BLACK);

    // Wide red-panda head
    display.fillRoundRect(cx - 13, cy - 10, 27, 20, 7, SH110X_WHITE);

    // Fluffy white cheek tufts
    display.fillCircle(cx - 11, cy + 3, 4, SH110X_WHITE);
    display.fillCircle(cx + 11, cy + 3, 4, SH110X_WHITE);

    // Iconic dark tear-stripe eye masks
    display.fillRoundRect(cx - 8, cy - 4, 5, 7, 2, SH110X_BLACK);
    display.fillRoundRect(cx + 4, cy - 4, 5, 7, 2, SH110X_BLACK);

    // Bright eyes inside masks
    display.drawPixel(cx - 6, cy - 2, SH110X_WHITE);
    display.drawPixel(cx + 6, cy - 2, SH110X_WHITE);

    // White brow spots
    display.fillRect(cx - 7, cy - 7, 3, 2, SH110X_BLACK);
    display.fillRect(cx + 5, cy - 7, 3, 2, SH110X_BLACK);

    // Muzzle & nose
    display.fillRoundRect(cx - 4, cy + 2, 9, 6, 2, SH110X_WHITE);
    display.fillTriangle(cx - 2, cy + 3, cx + 2, cy + 3, cx, cy + 5, SH110X_BLACK);
    display.drawPixel(cx, cy + 6, SH110X_BLACK);

    // Ringed bushy tail curving to the right
    display.fillRoundRect(cx + 14, cy + 2, 16, 7, 3, SH110X_WHITE);
    display.fillRect(cx + 18, cy + 2, 2, 7, SH110X_BLACK);
    display.fillRect(cx + 23, cy + 2, 2, 7, SH110X_BLACK);
    display.fillRect(cx + 28, cy + 3, 2, 5, SH110X_BLACK);
}

void drawMiniHabre(int16_t cx, int16_t cy, bool facingLeft) {
    // Pointed ears
    display.drawPixel(cx - 3, cy - 3, SH110X_WHITE);
    display.drawPixel(cx - 2, cy - 3, SH110X_WHITE);
    display.drawPixel(cx + 2, cy - 3, SH110X_WHITE);
    display.drawPixel(cx + 3, cy - 3, SH110X_WHITE);
    // Head
    display.fillRoundRect(cx - 3, cy - 2, 7, 5, 1, SH110X_WHITE);
    // Eye masks & nose
    display.drawPixel(cx - 2, cy - 1, SH110X_BLACK);
    display.drawPixel(cx + 2, cy - 1, SH110X_BLACK);
    display.drawPixel(cx,     cy + 1, SH110X_BLACK);
    // Striped tail
    int16_t tx = facingLeft ? (cx + 4) : (cx - 7);
    display.fillRect(tx, cy + 1, 4, 2, SH110X_WHITE);
    display.drawPixel(tx + 1, cy + 1, SH110X_BLACK);
    display.drawPixel(tx + 1, cy + 2, SH110X_BLACK);
}

void drawHabreGameOver(const char* title, int32_t score, int32_t best) {
    display.fillRect(8, 10, 112, 44, SH110X_BLACK);
    display.drawRect(8, 10, 112, 44, SH110X_WHITE);
    drawMiniHabre(20, 20, false);

    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);
    display.setCursor(32, 16);
    display.print(title);

    display.setCursor(14, 29);
    if (best >= 0) {
        display.printf("SCR:%ld  HI:%ld", (long)score, (long)best);
    } else if (score >= 0) {
        display.printf("SCORE: %ld", (long)score);
    }

    display.drawFastHLine(12, 39, 104, SH110X_WHITE);
    display.setCursor(19, 43);
    display.print(F("OK:AGAIN  <:EXIT"));
}

void showHabreBootSplash() {
    display.clearDisplay();
    display.drawRect(0, 0, OLED_WIDTH, OLED_HEIGHT, SH110X_WHITE);
    drawHabreMascot(56, 22);
    display.setTextColor(SH110X_WHITE);
    display.setTextSize(2);
    display.setCursor(34, 38);
    display.print(F("HABRE"));
    display.setTextSize(1);
    display.setCursor(16, 54);
    display.print(F("RED PANDA  ARCADE"));
    display.display();
    sfxPlay(SFX_UI_START, 5);
    delay(1500);
}
