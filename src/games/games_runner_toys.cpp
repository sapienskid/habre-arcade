#include "habre_engine.h"
#include "habre_games.h"
#include <math.h>

// ============================================================================
// 1. FLAPPY BIRD ("FLAPPY BIRD", "RUNNER")
// ============================================================================
namespace GameFlappy {

enum State : uint8_t { ST_READY, ST_PLAY, ST_OVER };

struct Pipe {
    float x;
    int16_t gapY; // Center of gap
    bool passed;
};

struct Cloud {
    float x;
    int16_t y;
    uint8_t w;
};

static constexpr int16_t GROUND_Y = 56;
static constexpr int16_t BIRD_X = 28;
static constexpr int16_t PIPE_W = 14;
static constexpr int16_t GAP_H = 22;
static constexpr int16_t PIPE_SPACING = 48;

static State state;
static float birdY;
static float birdVy;
static uint32_t lastTick;
static uint32_t flapAnimUntil;
static uint16_t score;
static uint16_t bestScore = 0;
static float groundScroll;
static Pipe pipes[3];
static Cloud clouds[3];

static void resetGame() {
    state = ST_READY;
    birdY = 28.0f;
    birdVy = 0.0f;
    score = 0;
    groundScroll = 0.0f;
    flapAnimUntil = 0;
    lastTick = millis();

    for (int i = 0; i < 3; ++i) {
        pipes[i].x = 128.0f + i * PIPE_SPACING;
        pipes[i].gapY = 20 + (esp_random() % 20);
        pipes[i].passed = false;

        clouds[i].x = 16.0f + i * 44.0f;
        clouds[i].y = 8 + (i % 2) * 7;
        clouds[i].w = 14 + (i % 2) * 6;
    }
}

static void start() {
    resetGame();
}

static void flap() {
    birdVy = -2.15f;
    flapAnimUntil = millis() + 140;
    sfxBeep(16, 1);
}

static void update(uint32_t now) {
    if (state == ST_READY) {
        if (btnJustPressed(B_LEFT)) {
            sfxPlay(SFX_UI_CLICK, 3);
            habreReturnToMenu = true;
            return;
        }
        if (btnJustPressed(B_UP) || btnJustPressed(B_CENTER)) {
            state = ST_PLAY;
            sfxPlay(SFX_UI_START, 3);
            flap();
        }
        // Gentle idle bob at 60 Hz
        if (now - lastTick >= 16) {
            lastTick = now;
            birdY = 27.0f + sinf(now * 0.006f) * 2.5f;
            groundScroll = fmodf(groundScroll + 0.5f, 8.0f);
        }
        return;
    }

    if (state == ST_OVER) {
        if (btnJustPressed(B_LEFT)) {
            sfxPlay(SFX_UI_CLICK, 3);
            habreReturnToMenu = true;
            return;
        }
        if (btnJustPressed(B_CENTER)) {
            sfxPlay(SFX_UI_START, 3);
            resetGame();
            state = ST_PLAY;
            flap();
        }
        return;
    }

    // ST_PLAY
    if (btnJustPressed(B_UP) || btnJustPressed(B_CENTER)) {
        flap();
    }

    while (now - lastTick >= 16) {
        lastTick += 16;

        birdVy += 0.105f;
        if (birdVy > 2.6f) birdVy = 2.6f;
        birdY += birdVy;

        float speed = 0.85f + (score > 25 ? 0.30f : score * 0.012f);
        groundScroll = fmodf(groundScroll + speed, 8.0f);

        for (int i = 0; i < 3; ++i) {
            clouds[i].x -= speed * 0.25f;
            if (clouds[i].x < -24.0f) {
                clouds[i].x = 132.0f;
                clouds[i].y = 7 + (esp_random() % 11);
            }
        }

        // Find rightmost pipe for recycling
        float maxX = pipes[0].x;
        for (int i = 1; i < 3; ++i) {
            if (pipes[i].x > maxX) maxX = pipes[i].x;
        }

        for (int i = 0; i < 3; ++i) {
            pipes[i].x -= speed;
            if (!pipes[i].passed && pipes[i].x + PIPE_W * 0.5f < BIRD_X) {
                pipes[i].passed = true;
                score++;
                if (score > bestScore) bestScore = score;
                sfxPlay(SFX_GOOD, 3);
            }
            if (pipes[i].x < -PIPE_W - 4) {
                pipes[i].x = maxX + PIPE_SPACING;
                pipes[i].gapY = 18 + (esp_random() % 22);
                pipes[i].passed = false;
                maxX = pipes[i].x;
            }
        }

        // Collision checks (bird hitbox ~8x6 centered at BIRD_X, birdY)
        int16_t by = (int16_t)birdY;
        if (by - 3 < 0) {
            birdY = 3.0f;
            birdVy = 0.0f;
        }
        if (by + 4 >= GROUND_Y) {
            state = ST_OVER;
            sfxPlay(SFX_EXPLODE, 4);
            break;
        }

        for (int i = 0; i < 3; ++i) {
            int16_t px = (int16_t)pipes[i].x;
            if (BIRD_X + 4 > px && BIRD_X - 4 < px + PIPE_W) {
                int16_t topEnd = pipes[i].gapY - GAP_H / 2;
                int16_t botStart = pipes[i].gapY + GAP_H / 2;
                if (by - 3 < topEnd || by + 3 > botStart) {
                    state = ST_OVER;
                    sfxPlay(SFX_EXPLODE, 4);
                    break;
                }
            }
        }
        if (state == ST_OVER) break;
    }
}

static void drawBird(int16_t x, int16_t y, uint32_t now) {
    // Body
    display.fillRoundRect(x - 5, y - 4, 10, 8, 3, SH110X_WHITE);
    // Eye
    display.fillCircle(x + 2, y - 2, 1, SH110X_BLACK);
    // Beak
    display.fillTriangle(x + 5, y - 1, x + 8, y, x + 5, y + 2, SH110X_WHITE);
    // Flapping wing
    bool wingUp = (now < flapAnimUntil) || ((state == ST_READY) && ((now / 160) % 2 == 0));
    if (wingUp) {
        display.fillTriangle(x - 3, y - 1, x + 1, y - 1, x - 2, y - 6, SH110X_BLACK);
        display.drawTriangle(x - 3, y - 1, x + 1, y - 1, x - 2, y - 6, SH110X_WHITE);
    } else {
        display.fillRect(x - 3, y, 4, 3, SH110X_BLACK);
        display.drawRect(x - 3, y, 4, 3, SH110X_WHITE);
    }
}

static void render(uint32_t now) {
    display.clearDisplay();

    // Clouds
    for (int i = 0; i < 3; ++i) {
        int16_t cx = (int16_t)clouds[i].x;
        int16_t cy = clouds[i].y;
        display.drawCircle(cx, cy, 3, SH110X_WHITE);
        display.drawCircle(cx + 4, cy - 1, 4, SH110X_WHITE);
        display.drawCircle(cx + 9, cy, 3, SH110X_WHITE);
        display.drawLine(cx - 2, cy + 3, cx + 11, cy + 3, SH110X_BLACK);
    }

    // Pipes with lip caps
    for (int i = 0; i < 3; ++i) {
        int16_t px = (int16_t)pipes[i].x;
        int16_t topEnd = pipes[i].gapY - GAP_H / 2;
        int16_t botStart = pipes[i].gapY + GAP_H / 2;

        if (topEnd > 4) {
            display.fillRect(px, 0, PIPE_W, topEnd - 4, SH110X_WHITE);
            display.fillRect(px - 2, topEnd - 4, PIPE_W + 4, 4, SH110X_WHITE);
            display.drawFastVLine(px + 2, 0, topEnd - 4, SH110X_BLACK);
        }
        if (botStart < GROUND_Y - 4) {
            display.fillRect(px - 2, botStart, PIPE_W + 4, 4, SH110X_WHITE);
            display.fillRect(px, botStart + 4, PIPE_W, GROUND_Y - (botStart + 4), SH110X_WHITE);
            display.drawFastVLine(px + 2, botStart + 4, GROUND_Y - (botStart + 4), SH110X_BLACK);
        }
    }

    // Scrolling ground
    display.drawFastHLine(0, GROUND_Y, 128, SH110X_WHITE);
    int16_t gOff = (int16_t)groundScroll;
    for (int16_t gx = -gOff; gx < 128; gx += 8) {
        display.drawLine(gx, GROUND_Y + 1, gx - 4, 63, SH110X_WHITE);
    }

    // Bird
    drawBird(BIRD_X, (int16_t)birdY, now);

    // Score HUD
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);
    display.setCursor(4, 3);
    display.print(score);

    if (state == ST_READY) {
        display.fillRect(22, 16, 84, 28, SH110X_BLACK);
        display.drawRect(22, 16, 84, 28, SH110X_WHITE);
        display.setCursor(31, 20);
        display.print("FLAPPY BIRD");
        display.setCursor(28, 32);
        display.print("UP/CTR: FLAP");
    } else if (state == ST_OVER) {
        drawHabreGameOver("GAME OVER", score, bestScore);
    }

    display.display();
}

} // namespace GameFlappy

// ============================================================================
// 2. CHROME DINO ("CHROME DINO", "RUNNER")
// ============================================================================
namespace GameDino {

enum State : uint8_t { ST_READY, ST_PLAY, ST_OVER };

struct Obstacle {
    bool active;
    bool isPtero;
    float x;
    int16_t y;      // base Y for ptero, or GROUND_Y for cactus
    uint8_t count;  // 1..3 cacti
    uint8_t height; // cactus height
};

struct Pebble {
    float x;
    uint8_t y;
    uint8_t len;
};

static constexpr int16_t GROUND_Y = 54;
static constexpr int16_t DINO_X = 16;

static State state;
static float dinoY;
static float dinoVy;
static bool grounded;
static bool ducking;
static uint32_t lastTick;
static uint32_t scoreTick;
static uint16_t score;
static uint16_t bestScore = 0;
static float speed;
static Obstacle obs[3];
static Pebble pebbles[8];
static uint16_t spawnCooldown;

static void resetGame() {
    state = ST_READY;
    dinoY = (float)GROUND_Y;
    dinoVy = 0.0f;
    grounded = true;
    ducking = false;
    score = 0;
    speed = 2.0f;
    spawnCooldown = 30;
    lastTick = millis();
    scoreTick = lastTick;

    for (int i = 0; i < 3; ++i) obs[i].active = false;
    for (int i = 0; i < 8; ++i) {
        pebbles[i].x = (float)(i * 18 + (esp_random() % 10));
        pebbles[i].y = GROUND_Y + 2 + (esp_random() % 7);
        pebbles[i].len = 1 + (esp_random() % 3);
    }
}

static void start() {
    resetGame();
}

static void spawnObstacle() {
    for (int i = 0; i < 3; ++i) {
        if (!obs[i].active) {
            obs[i].active = true;
            obs[i].x = 132.0f;
            bool ptero = (score >= 80) && ((esp_random() % 4) == 0);
            obs[i].isPtero = ptero;
            if (ptero) {
                // Either low (jump over) or mid (duck under)
                obs[i].y = ((esp_random() % 2) == 0) ? (GROUND_Y - 11) : (GROUND_Y - 21);
                obs[i].count = 1;
                obs[i].height = 8;
            } else {
                obs[i].y = GROUND_Y;
                obs[i].count = 1 + (esp_random() % 3);
                obs[i].height = 10 + (esp_random() % 6);
            }
            return;
        }
    }
}

static void update(uint32_t now) {
    if (state == ST_READY) {
        if (btnJustPressed(B_LEFT)) {
            sfxPlay(SFX_UI_CLICK, 3);
            habreReturnToMenu = true;
            return;
        }
        if (btnJustPressed(B_UP) || btnJustPressed(B_CENTER)) {
            state = ST_PLAY;
            sfxPlay(SFX_UI_START, 3);
            dinoVy = -3.7f;
            grounded = false;
            lastTick = now;
            scoreTick = now;
        }
        return;
    }

    if (state == ST_OVER) {
        if (btnJustPressed(B_LEFT)) {
            sfxPlay(SFX_UI_CLICK, 3);
            habreReturnToMenu = true;
            return;
        }
        if (btnJustPressed(B_CENTER)) {
            sfxPlay(SFX_UI_START, 3);
            resetGame();
            state = ST_PLAY;
        }
        return;
    }

    // ST_PLAY
    ducking = btnHeld(B_DOWN);
    if ((btnJustPressed(B_UP) || btnJustPressed(B_CENTER)) && grounded) {
        dinoVy = -3.35f;
        grounded = false;
        sfxBeep(18, 2);
    }

    if (now - scoreTick >= 90) {
        scoreTick = now;
        score++;
        if (score > bestScore) bestScore = score;
        if (score % 100 == 0) {
            sfxPlay(SFX_GOOD, 3);
        }
    }

    while (now - lastTick >= 16) {
        lastTick += 16;

        speed = 1.25f + fminf(1.25f, score * 0.0025f);

        if (!grounded) {
            dinoVy += ducking ? 0.28f : 0.16f;
            dinoY += dinoVy;
            if (dinoY >= (float)GROUND_Y) {
                dinoY = (float)GROUND_Y;
                dinoVy = 0.0f;
                grounded = true;
            }
        }

        for (int i = 0; i < 8; ++i) {
            pebbles[i].x -= speed;
            if (pebbles[i].x < -4.0f) {
                pebbles[i].x = 128.0f + (esp_random() % 12);
                pebbles[i].y = GROUND_Y + 2 + (esp_random() % 7);
                pebbles[i].len = 1 + (esp_random() % 3);
            }
        }

        if (spawnCooldown > 0) {
            spawnCooldown--;
        } else {
            spawnObstacle();
            spawnCooldown = 36 + (esp_random() % 34);
        }

        // Dino hitbox
        int16_t dLeft = DINO_X + 2;
        int16_t dRight = DINO_X + (ducking && grounded ? 14 : 9);
        int16_t dBot = (int16_t)dinoY;
        int16_t dTop = dBot - (ducking && grounded ? 9 : 15);

        for (int i = 0; i < 3; ++i) {
            if (!obs[i].active) continue;
            obs[i].x -= speed;
            if (obs[i].x < -24.0f) {
                obs[i].active = false;
                continue;
            }

            int16_t ox = (int16_t)obs[i].x;
            int16_t oLeft, oRight, oTop, oBot;
            if (obs[i].isPtero) {
                oLeft = ox + 1;
                oRight = ox + 11;
                oTop = obs[i].y - 5;
                oBot = obs[i].y + 2;
            } else {
                oLeft = ox + 1;
                oRight = ox + obs[i].count * 6 - 1;
                oTop = GROUND_Y - obs[i].height + 2;
                oBot = GROUND_Y;
            }

            if (dRight > oLeft && dLeft < oRight && dBot > oTop && dTop < oBot) {
                state = ST_OVER;
                sfxPlay(SFX_EXPLODE, 4);
                break;
            }
        }
        if (state == ST_OVER) break;
    }
}

static void drawDino(int16_t x, int16_t baseY, bool isDuck, uint32_t now) {
    bool legStep = grounded && (state == ST_PLAY) && (((now / 90) % 2) == 0);
    if (isDuck && grounded) {
        // Low horizontal ducking posture
        display.fillRect(x, baseY - 9, 10, 6, SH110X_WHITE);      // torso
        display.fillRect(x + 9, baseY - 10, 6, 5, SH110X_WHITE); // head
        display.drawPixel(x + 12, baseY - 9, SH110X_BLACK);      // eye
        display.drawLine(x - 2, baseY - 8, x, baseY - 6, SH110X_WHITE); // tail
        // Legs
        display.drawFastVLine(x + 2 + (legStep ? 1 : 0), baseY - 3, 3, SH110X_WHITE);
        display.drawFastVLine(x + 6 + (legStep ? 0 : 1), baseY - 3, 3, SH110X_WHITE);
    } else {
        // Standing / running posture
        display.fillRect(x + 5, baseY - 16, 7, 6, SH110X_WHITE); // head
        display.drawPixel(x + 8, baseY - 15, SH110X_BLACK);      // eye
        display.fillRect(x + 2, baseY - 11, 7, 7, SH110X_WHITE); // torso
        display.drawLine(x, baseY - 10, x + 2, baseY - 7, SH110X_WHITE); // tail
        display.drawLine(x + 9, baseY - 9, x + 11, baseY - 8, SH110X_WHITE); // arm
        // Running legs
        if (!grounded) {
            display.drawFastVLine(x + 3, baseY - 4, 4, SH110X_WHITE);
            display.drawFastVLine(x + 7, baseY - 4, 4, SH110X_WHITE);
        } else if (legStep) {
            display.drawFastVLine(x + 3, baseY - 4, 4, SH110X_WHITE);
            display.drawFastVLine(x + 7, baseY - 4, 2, SH110X_WHITE);
        } else {
            display.drawFastVLine(x + 3, baseY - 4, 2, SH110X_WHITE);
            display.drawFastVLine(x + 7, baseY - 4, 4, SH110X_WHITE);
        }
    }
}

static void render(uint32_t now) {
    display.clearDisplay();

    // Ground & pebbles
    display.drawFastHLine(0, GROUND_Y, 128, SH110X_WHITE);
    for (int i = 0; i < 8; ++i) {
        display.drawFastHLine((int16_t)pebbles[i].x, pebbles[i].y, pebbles[i].len, SH110X_WHITE);
    }

    // Obstacles
    for (int i = 0; i < 3; ++i) {
        if (!obs[i].active) continue;
        int16_t ox = (int16_t)obs[i].x;
        if (obs[i].isPtero) {
            int16_t oy = obs[i].y;
            bool wingUp = ((now / 140) % 2) == 0;
            // Body & beak
            display.fillRect(ox + 3, oy - 1, 7, 3, SH110X_WHITE);
            display.fillTriangle(ox, oy, ox + 3, oy - 2, ox + 3, oy + 1, SH110X_WHITE);
            // Oscillating wing
            if (wingUp) {
                display.fillTriangle(ox + 4, oy - 1, ox + 8, oy - 1, ox + 6, oy - 7, SH110X_WHITE);
            } else {
                display.fillTriangle(ox + 4, oy + 1, ox + 8, oy + 1, ox + 6, oy + 6, SH110X_WHITE);
            }
        } else {
            // Clustered triangle cacti
            for (uint8_t c = 0; c < obs[i].count; ++c) {
                int16_t cx = ox + c * 6;
                int16_t ch = obs[i].height - (c == 1 ? 2 : 0);
                display.fillTriangle(cx + 2, GROUND_Y - ch, cx, GROUND_Y, cx + 4, GROUND_Y, SH110X_WHITE);
                if (ch >= 11) {
                    display.drawLine(cx, GROUND_Y - 6, cx - 1, GROUND_Y - 8, SH110X_WHITE);
                    display.drawLine(cx + 4, GROUND_Y - 5, cx + 5, GROUND_Y - 7, SH110X_WHITE);
                }
            }
        }
    }

    drawDino(DINO_X, (int16_t)dinoY, ducking, now);

    // HUD
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);
    display.setCursor(4, 3);
    display.printf("HI %04u  %04u", bestScore, score);

    if (state == ST_READY) {
        display.setCursor(22, 22);
        display.print("CHROME DINO");
        display.setCursor(16, 33);
        display.print("UP:JUMP DN:DUCK");
    } else if (state == ST_OVER) {
        drawHabreGameOver("GAME OVER", score, bestScore);
    }

    display.display();
}

} // namespace GameDino

// ============================================================================
// 3. SIMON SAYS ("SIMON SAYS", "BRAIN")
// ============================================================================
namespace GameSimon {

enum State : uint8_t { ST_SHOW, ST_INPUT, ST_PAUSE_NEXT, ST_OVER };

static constexpr uint8_t MAX_SEQ = 64;
static uint8_t seq[MAX_SEQ];
static uint8_t seqLen;
static uint8_t showIdx;
static uint8_t inputIdx;
static uint8_t activePad;     // 0..4, or 255 = none
static uint32_t padLitUntil;
static uint32_t nextStepAt;
static State state;
static uint16_t bestRound = 0;
static uint32_t centerHoldStart = 0;

// Pad indices: 0=LEFT, 1=UP, 2=RIGHT, 3=DOWN, 4=CENTER
static const uint16_t PAD_BEEP_MS[5] = { 45, 70, 95, 120, 150 };

static void lightPad(uint8_t pad, uint16_t durMs, uint32_t now) {
    activePad = pad;
    padLitUntil = now + durMs;
    if (pad < 5) sfxBeep(PAD_BEEP_MS[pad], 3);
}

static void resetGame() {
    seqLen = 1;
    seq[0] = esp_random() % 5;
    showIdx = 0;
    inputIdx = 0;
    activePad = 255;
    padLitUntil = 0;
    state = ST_SHOW;
    nextStepAt = millis() + 350;
    centerHoldStart = 0;
}

static void start() {
    resetGame();
}

static void update(uint32_t now) {
    // Hold CENTER > 700ms anytime to exit to menu
    if (btnHeld(B_CENTER)) {
        if (centerHoldStart == 0) centerHoldStart = now;
        else if (now - centerHoldStart >= 700) {
            sfxPlay(SFX_UI_CLICK, 3);
            habreReturnToMenu = true;
            return;
        }
    } else {
        centerHoldStart = 0;
    }

    if (activePad != 255 && now >= padLitUntil) {
        activePad = 255;
    }

    if (state == ST_OVER) {
        if (btnJustPressed(B_LEFT)) {
            sfxPlay(SFX_UI_CLICK, 3);
            habreReturnToMenu = true;
            return;
        }
        if (btnJustPressed(B_CENTER)) {
            sfxPlay(SFX_UI_START, 3);
            resetGame();
        }
        return;
    }

    if (state == ST_SHOW) {
        if (now >= nextStepAt) {
            if (showIdx < seqLen) {
                uint16_t onMs = (seqLen > 10) ? 220 : 300;
                uint16_t gapMs = (seqLen > 10) ? 100 : 140;
                lightPad(seq[showIdx], onMs, now);
                showIdx++;
                nextStepAt = now + onMs + gapMs;
            } else {
                state = ST_INPUT;
                inputIdx = 0;
            }
        }
        return;
    }

    if (state == ST_PAUSE_NEXT) {
        if (now >= nextStepAt) {
            if (seqLen < MAX_SEQ) {
                seq[seqLen++] = esp_random() % 5;
            }
            showIdx = 0;
            state = ST_SHOW;
            nextStepAt = now + 250;
        }
        return;
    }

    // ST_INPUT
    int8_t pressed = -1;
    if (btnJustPressed(B_LEFT)) pressed = 0;
    else if (btnJustPressed(B_UP)) pressed = 1;
    else if (btnJustPressed(B_RIGHT)) pressed = 2;
    else if (btnJustPressed(B_DOWN)) pressed = 3;
    else if (btnJustPressed(B_CENTER)) pressed = 4;

    if (pressed >= 0) {
        if ((uint8_t)pressed == seq[inputIdx]) {
            lightPad((uint8_t)pressed, 180, now);
            inputIdx++;
            if (inputIdx >= seqLen) {
                if (seqLen > bestRound) bestRound = seqLen;
                sfxPlay(SFX_GOOD, 3);
                state = ST_PAUSE_NEXT;
                nextStepAt = now + 520;
            }
        } else {
            activePad = seq[inputIdx]; // Flash expected pad briefly
            padLitUntil = now + 450;
            sfxPlay(SFX_EXPLODE, 4);
            state = ST_OVER;
        }
    }
}

static void drawPadArrow(uint8_t pad, bool lit) {
    // Center at (64, 35)
    switch (pad) {
        case 0: // LEFT
            if (lit) {
                display.fillTriangle(26, 35, 42, 26, 42, 44, SH110X_WHITE);
                display.drawTriangle(23, 35, 44, 23, 44, 47, SH110X_WHITE);
            } else {
                display.drawTriangle(26, 35, 42, 26, 42, 44, SH110X_WHITE);
            }
            break;
        case 1: // UP
            if (lit) {
                display.fillTriangle(64, 10, 54, 23, 74, 23, SH110X_WHITE);
                display.drawTriangle(64, 7, 51, 25, 77, 25, SH110X_WHITE);
            } else {
                display.drawTriangle(64, 10, 54, 23, 74, 23, SH110X_WHITE);
            }
            break;
        case 2: // RIGHT
            if (lit) {
                display.fillTriangle(102, 35, 86, 26, 86, 44, SH110X_WHITE);
                display.drawTriangle(105, 35, 84, 23, 84, 47, SH110X_WHITE);
            } else {
                display.drawTriangle(102, 35, 86, 26, 86, 44, SH110X_WHITE);
            }
            break;
        case 3: // DOWN
            if (lit) {
                display.fillTriangle(64, 60, 54, 47, 74, 47, SH110X_WHITE);
                display.drawTriangle(64, 63, 51, 45, 77, 45, SH110X_WHITE);
            } else {
                display.drawTriangle(64, 60, 54, 47, 74, 47, SH110X_WHITE);
            }
            break;
        case 4: // CENTER
            if (lit) {
                display.fillCircle(64, 35, 8, SH110X_WHITE);
                display.drawCircle(64, 35, 11, SH110X_WHITE);
            } else {
                display.drawCircle(64, 35, 8, SH110X_WHITE);
            }
            break;
    }
}

static void render(uint32_t now) {
    (void)now;
    display.clearDisplay();

    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);
    display.setCursor(2, 1);
    display.printf("RND:%u", seqLen);
    display.setCursor(86, 1);
    display.printf("HI:%u", bestRound);

    if (state == ST_SHOW) {
        display.setCursor(2, 55);
        display.print("WATCH");
    } else if (state == ST_INPUT) {
        display.setCursor(2, 55);
        display.printf("%u/%u", inputIdx, seqLen);
    }

    for (uint8_t p = 0; p < 5; ++p) {
        drawPadArrow(p, activePad == p);
    }

    if (state == ST_OVER) {
        drawHabreGameOver("GAME OVER", seqLen - 1);
    }

    display.display();
}

} // namespace GameSimon

// ============================================================================
// 4. STACK / TOWER BLOXX ("STACK BLOXX", "ARCADE")
// ============================================================================
namespace GameStack {

enum State : uint8_t { ST_PLAY, ST_OVER };

struct Block {
    int16_t x;
    int16_t w;
};

static constexpr int16_t BLOCK_H = 6;
static constexpr int16_t MAX_STACK = 128;

static State state;
static Block stackBlocks[MAX_STACK];
static uint16_t stackCount;
static uint16_t score;
static uint16_t bestScore = 0;

static float curX;
static float curVx;
static int16_t curW;
static float camY;        // World-to-screen scroll offset
static float targetCamY;
static uint32_t lastTick;
static uint32_t perfectUntil;

// Falling sliced off-cut
static bool cutActive;
static float cutX;
static float cutY;
static float cutVy;
static int16_t cutW;

static void resetGame() {
    state = ST_PLAY;
    stackCount = 1;
    stackBlocks[0] = { 36, 56 };
    score = 0;
    curW = 56;
    curX = 8.0f;
    curVx = 1.45f;
    camY = 0.0f;
    targetCamY = 0.0f;
    perfectUntil = 0;
    cutActive = false;
    lastTick = millis();
}

static void start() {
    resetGame();
}

static void dropBlock(uint32_t now) {
    const Block& top = stackBlocks[stackCount - 1];
    int16_t ix = (int16_t)roundf(curX);
    int16_t diff = ix - top.x;

    int16_t newX = ix;
    int16_t newW = curW;

    if (abs(diff) <= 2) {
        // Perfect alignment!
        newX = top.x;
        newW = top.w;
        perfectUntil = now + 450;
        sfxPlay(SFX_GOOD, 3);
    } else {
        int16_t overlapL = (ix > top.x) ? ix : top.x;
        int16_t overlapR = ((ix + curW) < (top.x + top.w)) ? (ix + curW) : (top.x + top.w);
        newW = overlapR - overlapL;
        if (newW <= 0) {
            state = ST_OVER;
            sfxPlay(SFX_EXPLODE, 4);
            return;
        }
        newX = overlapL;

        // Spawn falling off-cut
        cutActive = true;
        cutW = curW - newW;
        cutX = (ix < top.x) ? (float)ix : (float)overlapR;
        cutY = (float)(58 - (int16_t)stackCount * BLOCK_H) + camY;
        cutVy = 0.5f;
        sfxBeep(22, 2);
    }

    if (stackCount < MAX_STACK) {
        stackBlocks[stackCount++] = { newX, newW };
    } else {
        // Shift down if tower exceeds buffer
        for (int i = 1; i < MAX_STACK; ++i) stackBlocks[i - 1] = stackBlocks[i];
        stackBlocks[MAX_STACK - 1] = { newX, newW };
    }

    score++;
    if (score > bestScore) bestScore = score;

    curW = newW;
    curX = (score % 2 == 0) ? 4.0f : (float)(124 - curW);
    float spd = 1.45f + fminf(2.0f, score * 0.055f);
    curVx = (score % 2 == 0) ? spd : -spd;

    // Scroll camera upward once tower reaches above mid-screen
    int16_t topScreenY = 58 - (int16_t)stackCount * BLOCK_H;
    if (topScreenY < 26) {
        targetCamY = (float)(26 - topScreenY);
    }
}

static void update(uint32_t now) {
    if (state == ST_OVER) {
        if (btnJustPressed(B_LEFT)) {
            sfxPlay(SFX_UI_CLICK, 3);
            habreReturnToMenu = true;
            return;
        }
        if (btnJustPressed(B_CENTER)) {
            sfxPlay(SFX_UI_START, 3);
            resetGame();
        }
        return;
    }

    if (btnJustPressed(B_CENTER)) {
        dropBlock(now);
        if (state == ST_OVER) return;
    }

    while (now - lastTick >= 16) {
        lastTick += 16;

        curX += curVx;
        if (curX <= 2.0f) {
            curX = 2.0f;
            curVx = fabsf(curVx);
        } else if (curX + curW >= 126.0f) {
            curX = (float)(126 - curW);
            curVx = -fabsf(curVx);
        }

        camY += (targetCamY - camY) * 0.18f;

        if (cutActive) {
            cutVy += 0.25f;
            cutY += cutVy;
            if (cutY > 68.0f) cutActive = false;
        }
    }
}

static void render(uint32_t now) {
    display.clearDisplay();

    // Draw stacked tower
    for (uint16_t i = 0; i < stackCount; ++i) {
        int16_t sy = 58 - (int16_t)i * BLOCK_H + (int16_t)camY;
        if (sy > 64 || sy + BLOCK_H < 0) continue;
        display.fillRect(stackBlocks[i].x, sy, stackBlocks[i].w, BLOCK_H - 1, SH110X_WHITE);
    }

    // Active sliding block
    if (state == ST_PLAY) {
        int16_t ay = 58 - (int16_t)stackCount * BLOCK_H + (int16_t)camY;
        display.fillRect((int16_t)roundf(curX), ay, curW, BLOCK_H - 1, SH110X_WHITE);
    }

    // Falling cut piece
    if (cutActive) {
        display.drawRect((int16_t)cutX, (int16_t)cutY, cutW, BLOCK_H - 1, SH110X_WHITE);
    }

    // Perfect flash
    if (now < perfectUntil) {
        display.drawRect(0, 0, 128, 64, SH110X_WHITE);
        display.setTextSize(1);
        display.setTextColor(SH110X_WHITE);
        display.setCursor(40, 2);
        display.print("PERFECT!");
    }

    // Score HUD
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);
    display.setCursor(4, 2);
    display.print(score);

    if (state == ST_OVER) {
        drawHabreGameOver("GAME OVER", score, bestScore);
    }

    display.display();
}

} // namespace GameStack

// ============================================================================
// 5. CONWAY'S GAME OF LIFE ("GAME OF LIFE", "TOY")
// ============================================================================
namespace GameLife {

static constexpr uint8_t COLS = 64;
static constexpr uint8_t ROWS = 28;
static constexpr uint8_t HUD_H = 8;

static uint8_t grid[ROWS][COLS];
static uint8_t nextGrid[ROWS][COLS];
static bool playing;
static uint8_t cursorX;
static uint8_t cursorY;
static uint16_t generation;
static uint8_t speedIdx; // 0..3
static const uint16_t SPEED_MS[4] = { 320, 180, 95, 45 };
static uint32_t lastStepAt;
static uint32_t centerHoldStart;
static bool centerHoldTriggered;
static uint32_t lastMoveAt;

static void seedSoupAndGlider() {
    generation = 0;
    for (uint8_t y = 0; y < ROWS; ++y) {
        for (uint8_t x = 0; x < COLS; ++x) {
            grid[y][x] = ((esp_random() % 10) < 3) ? 1 : 0;
        }
    }
    // Clear top-left patch and stamp a classic glider
    for (uint8_t y = 1; y <= 6; ++y) {
        for (uint8_t x = 1; x <= 6; ++x) grid[y][x] = 0;
    }
    grid[2][3] = 1;
    grid[3][4] = 1;
    grid[4][2] = 1;
    grid[4][3] = 1;
    grid[4][4] = 1;
}

static void stepGeneration() {
    for (uint8_t y = 0; y < ROWS; ++y) {
        uint8_t ym = (y + ROWS - 1) % ROWS;
        uint8_t yp = (y + 1) % ROWS;
        for (uint8_t x = 0; x < COLS; ++x) {
            uint8_t xm = (x + COLS - 1) % COLS;
            uint8_t xp = (x + 1) % COLS;
            uint8_t n = grid[ym][xm] + grid[ym][x] + grid[ym][xp] +
                        grid[y][xm]  +               grid[y][xp]  +
                        grid[yp][xm] + grid[yp][x] + grid[yp][xp];
            if (grid[y][x]) {
                nextGrid[y][x] = (n == 2 || n == 3) ? 1 : 0;
            } else {
                nextGrid[y][x] = (n == 3) ? 1 : 0;
            }
        }
    }
    for (uint8_t y = 0; y < ROWS; ++y) {
        for (uint8_t x = 0; x < COLS; ++x) {
            grid[y][x] = nextGrid[y][x];
        }
    }
    generation++;
}

static void start() {
    playing = true;
    cursorX = COLS / 2;
    cursorY = ROWS / 2;
    speedIdx = 1;
    centerHoldStart = 0;
    centerHoldTriggered = false;
    lastStepAt = millis();
    lastMoveAt = 0;
    seedSoupAndGlider();
}

static void update(uint32_t now) {
    // Hold CENTER > 700ms = exit to menu; short tap CENTER = play/pause
    if (btnHeld(B_CENTER)) {
        if (centerHoldStart == 0) {
            centerHoldStart = now;
            centerHoldTriggered = false;
        } else if (!centerHoldTriggered && (now - centerHoldStart >= 700)) {
            centerHoldTriggered = true;
            sfxPlay(SFX_UI_CLICK, 3);
            habreReturnToMenu = true;
            return;
        }
    } else {
        if (centerHoldStart != 0 && !centerHoldTriggered) {
            playing = !playing;
            lastStepAt = now;
            sfxBeep(15, 2);
        }
        centerHoldStart = 0;
        centerHoldTriggered = false;
    }

    // LEFT + RIGHT chord reseeds soup + glider
    if ((btnJustPressed(B_LEFT) && btnHeld(B_RIGHT)) ||
        (btnJustPressed(B_RIGHT) && btnHeld(B_LEFT))) {
        seedSoupAndGlider();
        sfxPlay(SFX_UI_START, 3);
        return;
    }

    if (playing) {
        if (btnJustPressed(B_UP) || btnJustPressed(B_RIGHT)) {
            if (speedIdx < 3) speedIdx++;
            sfxBeep(10, 1);
        } else if (btnJustPressed(B_DOWN) || btnJustPressed(B_LEFT)) {
            if (speedIdx > 0) speedIdx--;
            sfxBeep(10, 1);
        }

        if (now - lastStepAt >= SPEED_MS[speedIdx]) {
            lastStepAt = now;
            stepGeneration();
        }
    } else {
        // Paused: move cursor with auto-repeat, toggle cell with LEFT+RIGHT or UP+DOWN?
        // Actually: UP/DOWN/LEFT/RIGHT move cursor; if both LEFT+RIGHT pressed -> reseed (handled above),
        // and to toggle cell without conflicting with CENTER=play/pause, support UP+DOWN or a quick tap?
        // Wait: let's check both! If user holds no chord, UP/DOWN/LEFT/RIGHT moves cursor.
        // Pressing UP+DOWN together toggles cell at cursor!
        if ((btnJustPressed(B_UP) && btnHeld(B_DOWN)) ||
            (btnJustPressed(B_DOWN) && btnHeld(B_UP))) {
            grid[cursorY][cursorX] ^= 1;
            sfxBeep(12, 1);
            return;
        }

        bool moved = false;
        if (btnJustPressed(B_LEFT) || (btnHeld(B_LEFT) && now - lastMoveAt >= 90)) {
            cursorX = (cursorX + COLS - 1) % COLS;
            moved = true;
        }
        if (btnJustPressed(B_RIGHT) || (btnHeld(B_RIGHT) && now - lastMoveAt >= 90)) {
            cursorX = (cursorX + 1) % COLS;
            moved = true;
        }
        if (btnJustPressed(B_UP) || (btnHeld(B_UP) && now - lastMoveAt >= 90)) {
            cursorY = (cursorY + ROWS - 1) % ROWS;
            moved = true;
        }
        if (btnJustPressed(B_DOWN) || (btnHeld(B_DOWN) && now - lastMoveAt >= 90)) {
            cursorY = (cursorY + 1) % ROWS;
            moved = true;
        }
        if (moved) lastMoveAt = now;
    }
}

static void render(uint32_t now) {
    display.clearDisplay();

    // 8px HUD
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);
    display.setCursor(0, 0);
    if (centerHoldStart != 0 && (now - centerHoldStart) > 180) {
        display.print("HOLD CTR: EXIT MENU");
    } else if (playing) {
        display.printf("G:%u S:%u HOLD:MENU", generation, speedIdx + 1);
    } else {
        display.print("PAUSE U+D:BIT H:MENU");
    }
    display.drawFastHLine(0, HUD_H - 1, 128, SH110X_WHITE);

    // 64x28 toroidal cells (2x2 px each)
    for (uint8_t y = 0; y < ROWS; ++y) {
        int16_t py = HUD_H + y * 2;
        for (uint8_t x = 0; x < COLS; ++x) {
            if (grid[y][x]) {
                display.fillRect(x * 2, py, 2, 2, SH110X_WHITE);
            }
        }
    }

    // Blinking cursor when paused
    if (!playing && ((now / 220) % 2 == 0)) {
        int16_t cx = cursorX * 2;
        int16_t cy = HUD_H + cursorY * 2;
        display.drawRect(cx - 1, cy - 1, 4, 4, SH110X_WHITE);
    }

    display.display();
}

} // namespace GameLife

// ============================================================================
// 6. IMU TEST / SPIRIT LEVEL (Wire1: SDA=33, SCL=32)
// ============================================================================
namespace GameImuTest {

void start() {
    sfxPlay(SFX_UI_START, 3);
}

void update(uint32_t /*now*/) {
    if (btnJustPressed(B_LEFT) || btnJustPressed(B_CENTER)) {
        sfxPlay(SFX_UI_CLICK, 3);
        habreReturnToMenu = true;
    }
}

void render(uint32_t /*now*/) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    const HabreImuData& imu = habreImu();
    display.setCursor(0, 0);
    if (!imu.connected) {
        display.print(F("IMU NOT FOUND"));
        display.setCursor(0, 14);
        display.print(F("SDA=33 SCL=32 3V3 GND"));
        display.setCursor(0, 28);
        display.print(F("Check wiring & reboot"));
        display.setCursor(0, 52);
        display.print(F("LFT/CTR: MENU"));
        display.display();
        return;
    }

    display.printf("IMU:0x%02X MAG:%s", imu.whoAmI, imu.hasMag ? "YES" : "NO");
    display.drawFastHLine(0, 9, 128, SH110X_WHITE);

    display.setCursor(0, 13);
    display.printf("R:%+5.1f", imu.rollDeg);
    display.setCursor(0, 23);
    display.printf("P:%+5.1f", imu.pitchDeg);
    display.setCursor(0, 34);
    display.printf("Z:%+4.2fg", imu.az);
    display.setCursor(0, 54);
    display.print(F("<:EXIT"));

    // 2D Spirit-Level Bullseye on right half
    constexpr int16_t CX = 94, CY = 36, RAD = 22;
    display.drawCircle(CX, CY, RAD, SH110X_WHITE);
    display.drawCircle(CX, CY, 6, SH110X_WHITE);
    display.drawFastHLine(CX - RAD, CY, RAD * 2 + 1, SH110X_WHITE);
    display.drawFastVLine(CX, CY - RAD, RAD * 2 + 1, SH110X_WHITE);

    float bx = CX + constrain(imu.rollDeg / 45.0f, -1.0f, 1.0f) * (RAD - 4);
    float by = CY + constrain(imu.pitchDeg / 45.0f, -1.0f, 1.0f) * (RAD - 4);
    display.fillCircle((int16_t)bx, (int16_t)by, 3, SH110X_WHITE);

    display.display();
}

} // namespace GameImuTest

// ============================================================================
// 7. GYRO LABYRINTH (Accelerometer + Gyroscope Physics Maze)
// ============================================================================
namespace GameGyroLabyrinth {

constexpr int8_t GW = 21;
constexpr int8_t GH = 11;
constexpr int8_t TILE = 5;
constexpr int8_t OX = 11;
constexpr int8_t OY = 8;

static constexpr uint8_t NUM_LEVELS = 4;
static const char* LEVELS[NUM_LEVELS][GH] = {
    {
        "#####################",
        "#S....#.......O.....#",
        "###.#.#.#####.###.#.#",
        "#...#...#...O.....#.#",
        "#.#####.#.#########.#",
        "#.....O.#...........#",
        "#.###.###.#######.###",
        "#...#.....#..O......#",
        "###.#####.#.#######.#",
        "#.......O.#........G#",
        "#####################"
    },
    {
        "#####################",
        "#S..O.....#....O....#",
        "#.#######.#.#######.#",
        "#.#.....#.#.#.....#.#",
        "#.#.###.#.#.#.###.#.#",
        "#...#O..#...#..O#...#",
        "#####.#######.#####.#",
        "#.....O.....#.......#",
        "#.#########.#.#####.#",
        "#.........O.#......G#",
        "#####################"
    },
    {
        "#####################",
        "#S..#...O.....#....G#",
        "#.#.#.#######.#.###.#",
        "#.#...#...O...#...#.#",
        "#.#####.#.#######.#.#",
        "#...O...#.......O.#.#",
        "###.###.#########.#.#",
        "#...#...O...#.....#.#",
        "#.###.#####.#.#####.#",
        "#.........O.#.......#",
        "#####################"
    },
    {
        "#####################",
        "#S....O...#...O.....#",
        "#.#######.#.#.#####.#",
        "#.#..O..#...#.#...O.#",
        "#.#.###.#####.#.###.#",
        "#...#...O.....#...#.#",
        "#####.#######.###.#.#",
        "#...O.....#...#...#.#",
        "#.#.#####.#.###.###.#",
        "#.#.....O.#........G#",
        "#####################"
    }
};

enum State : uint8_t { PLAYING, LEVEL_CLEAR, GAME_OVER };
static State state = PLAYING;
static uint8_t level = 1;
static uint8_t lives = 3;
static uint16_t score = 0;
static float bx, by, vx, vy;
static float startX, startY;
static uint32_t lastTick = 0;

static void loadLevel(uint8_t lvl) {
    uint8_t idx = (lvl - 1) % NUM_LEVELS;
    for (int8_t y = 0; y < GH; y++) {
        for (int8_t x = 0; x < GW; x++) {
            if (LEVELS[idx][y][x] == 'S') {
                startX = OX + x * TILE + 2.5f;
                startY = OY + y * TILE + 2.5f;
            }
        }
    }
    bx = startX;
    by = startY;
    vx = 0.0f;
    vy = 0.0f;
    state = PLAYING;
    lastTick = millis();
}

void start() {
    level = 1;
    lives = 3;
    score = 0;
    loadLevel(level);
    sfxPlay(SFX_UI_START, 3);
}

static char tileAtPixel(float px, float py) {
    int8_t gx = (int8_t)floorf((px - OX) / TILE);
    int8_t gy = (int8_t)floorf((py - OY) / TILE);
    if (gx < 0 || gx >= GW || gy < 0 || gy >= GH) return '#';
    return LEVELS[(level - 1) % NUM_LEVELS][gy][gx];
}

static bool hitsWall(float px, float py) {
    constexpr float R = 1.6f;
    return tileAtPixel(px - R, py - R) == '#' ||
           tileAtPixel(px + R, py - R) == '#' ||
           tileAtPixel(px - R, py + R) == '#' ||
           tileAtPixel(px + R, py + R) == '#';
}

void update(uint32_t now) {
    if (state == GAME_OVER) {
        if (btnJustPressed(B_CENTER)) { start(); }
        else if (btnJustPressed(B_LEFT)) { habreReturnToMenu = true; }
        return;
    }
    if (state == LEVEL_CLEAR) {
        if (btnJustPressed(B_CENTER)) {
            level++;
            loadLevel(level);
            sfxPlay(SFX_UI_START, 3);
        } else if (btnJustPressed(B_LEFT)) {
            habreReturnToMenu = true;
        }
        return;
    }

    while (now - lastTick >= 16) {
        lastTick += 16;

        float ax = 0.0f, ay = 0.0f;
        const HabreImuData& imu = habreImu();
        if (imu.connected) {
            // Accelerometer tilt angle + Gyroscope angular rate kick
            if (fabsf(imu.rollDeg) > 4.0f)  ax += constrain(imu.rollDeg / 32.0f, -1.0f, 1.0f) * 0.09f;
            if (fabsf(imu.pitchDeg) > 4.0f) ay += constrain(imu.pitchDeg / 32.0f, -1.0f, 1.0f) * 0.09f;
            ax += constrain(imu.gy / 180.0f, -0.5f, 0.5f) * 0.03f;
            ay += constrain(imu.gx / 180.0f, -0.5f, 0.5f) * 0.03f;
        }
        // D-pad fallback
        if (btnHeld(B_LEFT))  ax -= 0.08f;
        if (btnHeld(B_RIGHT)) ax += 0.08f;
        if (btnHeld(B_UP))    ay -= 0.08f;
        if (btnHeld(B_DOWN))  ay += 0.08f;

        vx = (vx + ax) * 0.90f;
        vy = (vy + ay) * 0.90f;
        if (vx > 1.3f) vx = 1.3f; if (vx < -1.3f) vx = -1.3f;
        if (vy > 1.3f) vy = 1.3f; if (vy < -1.3f) vy = -1.3f;

        if (!hitsWall(bx + vx, by)) bx += vx;
        else { vx = -vx * 0.35f; }

        if (!hitsWall(bx, by + vy)) by += vy;
        else { vy = -vy * 0.35f; }

        char c = tileAtPixel(bx, by);
        if (c == 'O') {
            sfxPlay(SFX_EXPLODE, 4);
            if (lives > 1) {
                lives--;
                bx = startX; by = startY; vx = 0; vy = 0;
            } else {
                lives = 0;
                state = GAME_OVER;
            }
            return;
        } else if (c == 'G') {
            score += 100 * level;
            state = LEVEL_CLEAR;
            sfxPlay(SFX_FANFARE, 5);
            return;
        }
    }
}

void render(uint32_t now) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);
    display.setCursor(1, 0);
    display.printf("LV:%u HP:%u S:%u", level, lives, score);

    uint8_t idx = (level - 1) % NUM_LEVELS;
    for (int8_t y = 0; y < GH; y++) {
        for (int8_t x = 0; x < GW; x++) {
            int16_t px = OX + x * TILE;
            int16_t py = OY + y * TILE;
            char c = LEVELS[idx][y][x];
            if (c == '#') {
                display.fillRect(px, py, TILE, TILE, SH110X_WHITE);
            } else if (c == 'O') {
                display.drawCircle(px + 2, py + 2, 2, SH110X_WHITE);
            } else if (c == 'G') {
                if ((now / 180) & 1) display.fillRect(px + 1, py + 1, 3, 3, SH110X_WHITE);
                else display.drawRect(px, py, TILE, TILE, SH110X_WHITE);
            }
        }
    }

    // Ball
    display.fillCircle((int16_t)bx, (int16_t)by, 2, SH110X_WHITE);

    if (state == GAME_OVER || state == LEVEL_CLEAR) {
        drawHabreGameOver(state == LEVEL_CLEAR ? "MAZE CLEAR!" : "FELL IN PIT", score);
    }
    display.display();
}

} // namespace GameGyroLabyrinth

// ============================================================================
// MODULE REGISTRATION
// ============================================================================
static const GameEntry RUNNER_TOY_GAMES[] = {
    { "FLAPPY BIRD",  "RUNNER", GameFlappy::start,        GameFlappy::update,        GameFlappy::render },
    { "CHROME DINO",  "RUNNER", GameDino::start,          GameDino::update,          GameDino::render },
    { "SIMON SAYS",   "BRAIN",  GameSimon::start,         GameSimon::update,         GameSimon::render },
    { "STACK BLOXX",  "ARCADE", GameStack::start,         GameStack::update,         GameStack::render },
    { "GAME OF LIFE", "TOY",    GameLife::start,          GameLife::update,          GameLife::render },
    { "IMU TEST",     "TOY",    GameImuTest::start,       GameImuTest::update,       GameImuTest::render },
    { "GYRO MAZE",    "ARCADE", GameGyroLabyrinth::start, GameGyroLabyrinth::update, GameGyroLabyrinth::render }
};

void registerRunnerToyGames(const GameEntry*& list, size_t& count) {
    list = RUNNER_TOY_GAMES;
    count = sizeof(RUNNER_TOY_GAMES) / sizeof(RUNNER_TOY_GAMES[0]);
}
