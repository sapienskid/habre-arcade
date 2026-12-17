#include "habre_engine.h"
#include <Wire.h>
#include <Preferences.h>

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

static HabreSettings settings = {true, true, false, false, true, 0.0f, 0.0f};
static Preferences prefs;

HabreSettings& habreSettings() { return settings; }

void habreSaveSettings() {
    prefs.begin("habre", false);
    prefs.putBool("snd", settings.soundEnabled);
    prefs.putBool("imu", settings.imuEnabled);
    prefs.putBool("invR", settings.invertRoll);
    prefs.putBool("invO", settings.invertOled);
    prefs.putBool("web", settings.webEnabled);
    prefs.putFloat("rOff", settings.rollOffset);
    prefs.putFloat("pOff", settings.pitchOffset);
    prefs.end();
}

static void habreLoadSettings() {
    prefs.begin("habre", true);
    settings.soundEnabled = prefs.getBool("snd", true);
    settings.imuEnabled   = prefs.getBool("imu", true);
    settings.invertRoll   = prefs.getBool("invR", false);
    settings.invertOled   = prefs.getBool("invO", false);
    settings.webEnabled   = prefs.getBool("web", true);
    settings.rollOffset   = prefs.getFloat("rOff", 0.0f);
    settings.pitchOffset  = prefs.getFloat("pOff", 0.0f);
    prefs.end();
}

void sfxPlaySteps(const SoundStep* steps, size_t len, uint8_t prio) {
    if (!settings.soundEnabled || !steps || len == 0) return;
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
    if (!settings.soundEnabled) return;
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
        Serial.println(F("ERROR: SH1106 OLED init failed! Continuing without OLED..."));
    }

    habreLoadSettings();
    display.invertDisplay(settings.invertOled);

    randomSeed(esp_random());
    xTaskCreatePinnedToCore(ioTask, "ioTask", 2048, nullptr, 2, nullptr, 0);

    // Initialize secondary I2C bus (Wire1) for MPU-6050 / MPU-9250
    Wire1.begin(IMU_SDA_PIN, IMU_SCL_PIN);
    Wire1.setClock(100000UL);
    extern void habreImuInit();
    habreImuInit();
}

// --- MPU-6050 / MPU-9250 Driver (Wire1: SDA=33, SCL=32) ---
static HabreImuData imuData = {};
static uint32_t lastImuReadMs = 0;

static bool imuWriteReg(uint8_t addr, uint8_t reg, uint8_t val) {
    Wire1.beginTransmission(addr);
    Wire1.write(reg);
    Wire1.write(val);
    return Wire1.endTransmission() == 0;
}

static bool imuReadReg(uint8_t addr, uint8_t reg, uint8_t* out, size_t len) {
    Wire1.beginTransmission(addr);
    Wire1.write(reg);
    if (Wire1.endTransmission(false) != 0) return false;
    if (Wire1.requestFrom(addr, (uint8_t)len) != len) return false;
    for (size_t i = 0; i < len; i++) out[i] = Wire1.read();
    return true;
}

void habreImuInit() {
    imuData = {};
    for (uint8_t addr : {uint8_t(0x68), uint8_t(0x69)}) {
        uint8_t who = 0;
        if (imuReadReg(addr, 0x75, &who, 1) && (who == 0x68 || who == 0x70 || who == 0x71 || who == 0x73)) {
            imuData.connected = true;
            imuData.addr = addr;
            imuData.whoAmI = who;
            break;
        }
    }

    if (!imuData.connected) {
        Serial.printf("IMU (Wire1 SDA=%u, SCL=%u): not detected. Scanning Wire1...\n",
                      IMU_SDA_PIN, IMU_SCL_PIN);
        uint8_t found = 0;
        for (uint8_t a = 1; a < 127; a++) {
            Wire1.beginTransmission(a);
            if (Wire1.endTransmission() == 0) {
                Serial.printf("  Wire1 ACK at 0x%02X\n", a);
                found++;
            }
        }
        if (found == 0) Serial.println(F("  Wire1 scan: 0 devices found."));
        return;
    }

    // Wake up MPU, +/-2g accel, +/-250 dps gyro, DLPF ~42 Hz
    imuWriteReg(imuData.addr, 0x6B, 0x01);
    imuWriteReg(imuData.addr, 0x1A, 0x03);
    imuWriteReg(imuData.addr, 0x1B, 0x00);
    imuWriteReg(imuData.addr, 0x1C, 0x00);

    // Enable I2C bypass and probe AK8963 magnetometer at 0x0C
    imuWriteReg(imuData.addr, 0x37, 0x02);
    uint8_t magWho = 0;
    if (imuReadReg(0x0C, 0x00, &magWho, 1) && magWho == 0x48) {
        imuData.hasMag = true;
    }

    Serial.printf("IMU detected on Wire1 (SDA=%u, SCL=%u) addr=0x%02X WHO_AM_I=0x%02X MAG=%s\n",
                  IMU_SDA_PIN, IMU_SCL_PIN, imuData.addr, imuData.whoAmI,
                  imuData.hasMag ? "YES(AK8963)" : "NO");
}

static HabreImuData imuDisabledData = {};
static float filtRoll = 0.0f;
static float filtPitch = 0.0f;
static bool filtInit = false;

void habreImuUpdate() {
    if (!imuData.connected) return;
    uint32_t now = millis();
    uint32_t dtMs = now - lastImuReadMs;
    if (dtMs < 16) return;
    lastImuReadMs = now;
    float dt = (dtMs > 100) ? 0.016f : (dtMs * 0.001f);

    uint8_t buf[14];
    if (!imuReadReg(imuData.addr, 0x3B, buf, 14)) return;

    auto s16 = [&](int idx) -> int16_t {
        return (int16_t)((buf[idx] << 8) | buf[idx + 1]);
    };

    imuData.ax = s16(0) / 16384.0f;
    imuData.ay = s16(2) / 16384.0f;
    imuData.az = s16(4) / 16384.0f;
    imuData.gx = s16(8) / 131.0f;
    imuData.gy = s16(10) / 131.0f;
    imuData.gz = s16(12) / 131.0f;

    float accelRoll  = -atan2f(imuData.ay, imuData.az) * 57.29578f;
    float accelPitch = atan2f(-imuData.ax, sqrtf(imuData.ay * imuData.ay + imuData.az * imuData.az)) * 57.29578f;
    if (settings.invertRoll) accelRoll = -accelRoll;

    float gyroRollRate  = settings.invertRoll ? imuData.gx : -imuData.gx;
    float gyroPitchRate = -imuData.gy;

    if (!filtInit) {
        filtRoll = accelRoll;
        filtPitch = accelPitch;
        filtInit = true;
    } else {
        // Complementary filter: smooths button vibration while keeping fast gyro response
        filtRoll  = 0.94f * (filtRoll  + gyroRollRate * dt)  + 0.06f * accelRoll;
        filtPitch = 0.94f * (filtPitch + gyroPitchRate * dt) + 0.06f * accelPitch;
    }

    imuData.rollDeg  = filtRoll - settings.rollOffset;
    imuData.pitchDeg = filtPitch - settings.pitchOffset;
}

void habreImuCalibrate() {
    if (!imuData.connected) return;
    float rawRoll  = -atan2f(imuData.ay, imuData.az) * 57.29578f;
    float rawPitch = atan2f(-imuData.ax, sqrtf(imuData.ay * imuData.ay + imuData.az * imuData.az)) * 57.29578f;
    if (settings.invertRoll) rawRoll = -rawRoll;
    settings.rollOffset = rawRoll;
    settings.pitchOffset = rawPitch;
    habreSaveSettings();
}

const HabreImuData& habreImu() {
    if (!settings.imuEnabled) return imuDisabledData;
    return imuData;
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
