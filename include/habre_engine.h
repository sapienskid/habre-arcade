#pragma once

#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>

// --- Hardware Pins (ESP-32S / WROOM-32) ---
constexpr uint8_t I2C_SDA_PIN = 26;
constexpr uint8_t I2C_SCL_PIN = 27;
constexpr uint8_t IMU_SDA_PIN = 33;
constexpr uint8_t IMU_SCL_PIN = 32;
constexpr uint8_t BUZZER_PIN  = 21;

constexpr uint8_t BTN_LEFT_PIN   = 4;
constexpr uint8_t BTN_UP_PIN     = 16;
constexpr uint8_t BTN_RIGHT_PIN  = 17;
constexpr uint8_t BTN_CENTER_PIN = 18;
constexpr uint8_t BTN_DOWN_PIN   = 19;

constexpr uint8_t OLED_WIDTH  = 128;
constexpr uint8_t OLED_HEIGHT = 64;
constexpr int8_t  OLED_RESET  = -1;

extern Adafruit_SH1106G display;
extern bool habreReturnToMenu;

// --- Buttons ---
enum BtnIdx : uint8_t {
    B_LEFT   = 0,
    B_UP     = 1,
    B_RIGHT  = 2,
    B_CENTER = 3,
    B_DOWN   = 4
};

void habreInitHardware();
void habreConsumeButtons();
bool btnJustPressed(BtnIdx b);
bool btnHeld(BtnIdx b);

// --- Non-blocking 1ms-Accurate Active Buzzer Audio ---
struct SoundStep {
    bool on;
    uint16_t ms;
};

void sfxPlaySteps(const SoundStep* steps, size_t len, uint8_t prio);
void sfxBeep(uint16_t ms, uint8_t prio = 2);
void sfxStop();
bool sfxIsPlaying();

template <size_t N>
inline void sfxPlay(const SoundStep (&seq)[N], uint8_t prio = 3) {
    sfxPlaySteps(seq, N, prio);
}

// Shared procedural audio patterns
extern const SoundStep SFX_UI_CLICK[1];
extern const SoundStep SFX_UI_START[5];
extern const SoundStep SFX_GOOD[3];
extern const SoundStep SFX_EXPLODE[5];
extern const SoundStep SFX_FANFARE[7];

// --- Computational Habre (Red Panda) Mascot & Shared UI ---
void drawHabreMascot(int16_t cx, int16_t cy);
void drawMiniHabre(int16_t cx, int16_t cy, bool facingLeft = false);
void drawHabreGameOver(const char* title, int32_t score, int32_t best = -1);
void showHabreBootSplash();

// --- IMU (MPU-6050 / MPU-9250 on Wire1: SDA=33, SCL=32) ---
struct HabreImuData {
    bool connected;
    uint8_t addr;
    uint8_t whoAmI;
    bool hasMag;
    float ax, ay, az;
    float gx, gy, gz;
    float pitchDeg, rollDeg;
};

void habreImuUpdate();
const HabreImuData& habreImu();
void habreImuCalibrate();

// --- Console Settings ---
struct HabreSettings {
    bool soundEnabled;
    bool imuEnabled;
    bool invertRoll;
    bool invertOled;
    bool webEnabled;
    float rollOffset;
    float pitchOffset;
};

HabreSettings& habreSettings();
void habreSaveSettings();
