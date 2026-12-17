#include "habre_engine.h"
#include "habre_games.h"
#include <math.h>

// ============================================================================
// 1. MICRO MARIO ("MICRO MARIO", "RUNNER")
// ============================================================================
namespace GameMicroMario {

enum State : uint8_t { ST_READY, ST_PLAY, ST_OVER };

struct Platform {
    float x;
    int16_t y;
    int16_t w;
    bool active;
};

struct Coin {
    float x;
    int16_t y;
    bool collected;
    bool active;
};

struct Spike {
    float x;
    int16_t y; // Base y (sits on platform)
    uint8_t count; // 1..3 triangles
    bool active;
};

static constexpr int16_t HUD_H = 10;
static constexpr int16_t GROUND_BASE_Y = 56;
static constexpr float GRAVITY = 0.22f;
static constexpr float JUMP_VEL = -3.65f;
static constexpr float MOVE_SPEED = 1.65f;
static constexpr float SCROLL_ANCHOR_X = 52.0f;

static State state;
static float playerX, playerY;
static float playerVx, playerVy;
static bool onGround;
static bool crouching;
static bool facingRight;
static uint8_t lives;
static uint16_t score;
static uint16_t bestScore = 0;
static uint32_t distAccum;
static float worldX;
static float nextGenX;
static uint32_t lastTick;
static uint32_t invulnUntil;
static uint8_t animFrame;
static uint32_t animTick;

static constexpr uint8_t MAX_PLATS = 10;
static constexpr uint8_t MAX_COINS = 14;
static constexpr uint8_t MAX_SPIKES = 8;

static Platform plats[MAX_PLATS];
static Coin coins[MAX_COINS];
static Spike spikes[MAX_SPIKES];

static void spawnSegment(float startX, int16_t prevY, int16_t& outEndY, float& outEndX) {
    // Decide gap or continuous step
    bool hasGap = (startX > 100.0f) && ((esp_random() % 100) < 42);
    float gapW = hasGap ? (16.0f + (esp_random() % 16)) : 0.0f;
    float px = startX + gapW;

    int16_t deltaY = (int16_t)(esp_random() % 17) - 8; // -8..+8
    int16_t py = prevY + deltaY;
    if (py < 30) py = 30;
    if (py > 58) py = 58;

    int16_t pw = 36 + (int16_t)(esp_random() % 44); // 36..79

    for (uint8_t i = 0; i < MAX_PLATS; ++i) {
        if (!plats[i].active) {
            plats[i] = { px, py, pw, true };
            break;
        }
    }

    // Spawn 1-3 coins above platform or over gap
    uint8_t coinRoll = esp_random() % 100;
    if (coinRoll < 75) {
        uint8_t nCoins = 1 + (esp_random() % 3);
        int16_t coinY = (hasGap && (esp_random() % 2 == 0)) ? (py - 14) : (py - 10);
        float coinStart = (hasGap && coinY == py - 14) ? (startX + 4.0f) : (px + 8.0f);
        for (uint8_t c = 0; c < nCoins; ++c) {
            float cx = coinStart + c * 9.0f;
            if (cx > px + pw - 6) break;
            for (uint8_t j = 0; j < MAX_COINS; ++j) {
                if (!coins[j].active) {
                    coins[j] = { cx, coinY, false, true };
                    break;
                }
            }
        }
    }

    // Spawn spike hazard on wider platforms after intro
    if (px > 120.0f && pw >= 48 && (esp_random() % 100) < 52) {
        uint8_t cnt = 1 + (esp_random() % 2);
        float sx = px + 16.0f + (esp_random() % (pw - 28));
        for (uint8_t k = 0; k < MAX_SPIKES; ++k) {
            if (!spikes[k].active) {
                spikes[k] = { sx, py, cnt, true };
                break;
            }
        }
    }

    outEndY = py;
    outEndX = px + pw;
}

static uint32_t lastGroundedMs = 0;
static uint32_t jumpBufferUntilMs = 0;

static void resetGame() {
    state = ST_READY;
    playerX = 24.0f;
    playerY = (float)GROUND_BASE_Y;
    playerVx = 0.0f;
    playerVy = 0.0f;
    onGround = true;
    crouching = false;
    facingRight = true;
    lives = 3;
    score = 0;
    distAccum = 0;
    worldX = 0.0f;
    invulnUntil = 0;
    animFrame = 0;
    animTick = millis();
    lastTick = millis();

    for (uint8_t i = 0; i < MAX_PLATS; ++i) plats[i].active = false;
    for (uint8_t i = 0; i < MAX_COINS; ++i) coins[i].active = false;
    for (uint8_t i = 0; i < MAX_SPIKES; ++i) spikes[i].active = false;

    // Safe starting platform
    plats[0] = { 0.0f, GROUND_BASE_Y, 96, true };
    int16_t curY = GROUND_BASE_Y;
    float curX = 96.0f;
    while (curX < 200.0f) {
        spawnSegment(curX, curY, curY, curX);
    }
    nextGenX = curX;
}

static void start() {
    resetGame();
}

static void respawnOnSafePlatform(uint32_t now) {
    // Find the first active platform visible or ahead
    int16_t bestIdx = -1;
    float bestDist = 9999.0f;
    for (uint8_t i = 0; i < MAX_PLATS; ++i) {
        if (!plats[i].active) continue;
        float center = plats[i].x + plats[i].w * 0.5f;
        if (plats[i].x + plats[i].w > 10.0f) {
            float d = fabsf(center - 28.0f);
            if (d < bestDist) {
                bestDist = d;
                bestIdx = i;
            }
        }
    }
    if (bestIdx >= 0) {
        playerX = plats[bestIdx].x + 10.0f;
        if (playerX < 12.0f) playerX = 12.0f;
        if (playerX > 80.0f) playerX = 24.0f;
        playerY = (float)plats[bestIdx].y - 12.0f;
    } else {
        playerX = 24.0f;
        playerY = 20.0f;
    }
    playerVx = 0.0f;
    playerVy = 0.0f;
    onGround = false;
    invulnUntil = now + 1500;
}

static void hurtPlayer(uint32_t now) {
    if (now < invulnUntil) return;
    if (lives > 1) {
        lives--;
        sfxPlay(SFX_EXPLODE, 3);
        respawnOnSafePlatform(now);
    } else {
        lives = 0;
        state = ST_OVER;
        if (score > bestScore) bestScore = score;
        sfxPlay(SFX_EXPLODE, 4);
    }
}

static void update(uint32_t now) {
    if (state == ST_READY) {
        if (btnJustPressed(B_LEFT)) {
            sfxPlay(SFX_UI_CLICK, 3);
            habreReturnToMenu = true;
            return;
        }
        if (btnJustPressed(B_CENTER) || btnJustPressed(B_UP) || btnJustPressed(B_RIGHT)) {
            state = ST_PLAY;
            lastTick = now;
            sfxPlay(SFX_UI_START, 3);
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
    if (btnJustPressed(B_UP) || btnJustPressed(B_CENTER)) {
        jumpBufferUntilMs = now + 110;
    }

    while (now - lastTick >= 16) {
        lastTick += 16;

        if (onGround) {
            lastGroundedMs = now;
        }
        if (jumpBufferUntilMs > now && (onGround || (now - lastGroundedMs <= 90))) {
            playerVy = JUMP_VEL;
            onGround = false;
            crouching = false;
            jumpBufferUntilMs = 0;
            lastGroundedMs = 0;
            sfxBeep(18, 1);
        }

        crouching = onGround && btnHeld(B_DOWN);

        float speedScale = crouching ? 0.55f : 1.0f;
        if (btnHeld(B_LEFT)) {
            playerVx = -MOVE_SPEED * speedScale;
            facingRight = false;
        } else if (btnHeld(B_RIGHT)) {
            playerVx = MOVE_SPEED * speedScale;
            facingRight = true;
        } else if (onGround) {
            // Smooth ground deceleration; mid-air keeps full forward momentum for 1-thumb jumps!
            playerVx *= 0.72f;
            if (fabsf(playerVx) < 0.08f) playerVx = 0.0f;
        }

        playerX += playerVx;
        if (playerX < 4.0f) playerX = 4.0f;

        // World scroll when pushing past anchor
        if (playerX > SCROLL_ANCHOR_X) {
            float dx = playerX - SCROLL_ANCHOR_X;
            playerX = SCROLL_ANCHOR_X;
            worldX += dx;
            nextGenX -= dx;
            distAccum += (uint32_t)(dx * 10.0f);
            if (distAccum >= 120) {
                distAccum -= 120;
                score++;
            }

            for (uint8_t i = 0; i < MAX_PLATS; ++i) {
                if (plats[i].active) {
                    plats[i].x -= dx;
                    if (plats[i].x + plats[i].w < -16.0f) plats[i].active = false;
                }
            }
            for (uint8_t i = 0; i < MAX_COINS; ++i) {
                if (coins[i].active) {
                    coins[i].x -= dx;
                    if (coins[i].x < -10.0f) coins[i].active = false;
                }
            }
            for (uint8_t i = 0; i < MAX_SPIKES; ++i) {
                if (spikes[i].active) {
                    spikes[i].x -= dx;
                    if (spikes[i].x < -20.0f) spikes[i].active = false;
                }
            }
        }

        // Generate ahead
        while (nextGenX < 180.0f) {
            // Find rightmost platform Y
            int16_t rightY = GROUND_BASE_Y;
            float maxRx = -100.0f;
            for (uint8_t i = 0; i < MAX_PLATS; ++i) {
                if (plats[i].active && (plats[i].x + plats[i].w) > maxRx) {
                    maxRx = plats[i].x + plats[i].w;
                    rightY = plats[i].y;
                }
            }
            spawnSegment(nextGenX, rightY, rightY, nextGenX);
        }

        // Gravity & vertical landing
        float prevY = playerY;
        playerVy += GRAVITY;
        if (playerVy > 3.6f) playerVy = 3.6f;
        playerY += playerVy;
        onGround = false;

        int16_t pxL = (int16_t)playerX - 3;
        int16_t pxR = (int16_t)playerX + 3;

        if (playerVy >= 0.0f) {
            for (uint8_t i = 0; i < MAX_PLATS; ++i) {
                if (!plats[i].active) continue;
                int16_t pl = (int16_t)plats[i].x;
                int16_t pr = pl + plats[i].w;
                if (pxR >= pl && pxL <= pr) {
                    if (prevY <= (float)plats[i].y + 2.0f && playerY >= (float)plats[i].y) {
                        playerY = (float)plats[i].y;
                        playerVy = 0.0f;
                        onGround = true;
                        break;
                    }
                }
            }
        }

        // Fall into pit
        if (playerY > 68.0f) {
            hurtPlayer(now);
            break;
        }

        // Collect coins
        int16_t bodyH = crouching ? 6 : 10;
        int16_t pyTop = (int16_t)playerY - bodyH;
        for (uint8_t i = 0; i < MAX_COINS; ++i) {
            if (!coins[i].active || coins[i].collected) continue;
            if (fabsf(coins[i].x - playerX) <= 6.0f &&
                coins[i].y >= pyTop - 2 && coins[i].y <= (int16_t)playerY + 1) {
                coins[i].collected = true;
                coins[i].active = false;
                score += 5;
                sfxPlay(SFX_GOOD, 2);
            }
        }

        // Spike collision
        for (uint8_t i = 0; i < MAX_SPIKES; ++i) {
            if (!spikes[i].active) continue;
            int16_t sxL = (int16_t)spikes[i].x;
            int16_t sxR = sxL + spikes[i].count * 6;
            int16_t syTop = spikes[i].y - 5;
            if (pxR > sxL + 1 && pxL < sxR - 1 &&
                (int16_t)playerY > syTop && pyTop < spikes[i].y) {
                hurtPlayer(now);
                break;
            }
        }
    }

    if (now - animTick >= 90) {
        animTick = now;
        if (fabsf(playerVx) > 0.1f && onGround) {
            animFrame = (animFrame + 1) % 4;
        } else {
            animFrame = 0;
        }
    }
}

static void drawPlayer(int16_t x, int16_t footY, bool crouch, uint8_t frame, bool right, uint32_t now) {
    if (now < invulnUntil && ((now / 70) % 2 == 0)) return;

    if (crouch) {
        // Crouched block/stick figure (6px tall)
        display.fillRect(x - 3, footY - 6, 6, 4, SH110X_WHITE);
        display.drawFastHLine(x - 3, footY - 1, 6, SH110X_WHITE);
        display.drawPixel(right ? x + 1 : x - 2, footY - 5, SH110X_BLACK);
        return;
    }

    // Cap + head
    display.drawFastHLine(x - 3, footY - 11, 6, SH110X_WHITE);
    display.fillRect(x - 2, footY - 10, 5, 3, SH110X_WHITE);
    display.drawPixel(right ? x + 1 : x - 1, footY - 9, SH110X_BLACK); // eye

    // Torso
    display.fillRect(x - 2, footY - 7, 4, 4, SH110X_WHITE);

    // Animated legs
    if (!onGround) {
        display.drawLine(x - 1, footY - 3, x - 3, footY - 1, SH110X_WHITE);
        display.drawLine(x + 1, footY - 3, x + 3, footY - 2, SH110X_WHITE);
    } else if (frame == 1) {
        display.drawLine(x - 1, footY - 3, x - 3, footY, SH110X_WHITE);
        display.drawLine(x + 1, footY - 3, x + 2, footY, SH110X_WHITE);
    } else if (frame == 3) {
        display.drawLine(x - 1, footY - 3, x - 2, footY, SH110X_WHITE);
        display.drawLine(x + 1, footY - 3, x + 3, footY, SH110X_WHITE);
    } else {
        display.drawFastVLine(x - 1, footY - 3, 3, SH110X_WHITE);
        display.drawFastVLine(x + 1, footY - 3, 3, SH110X_WHITE);
    }
}

static void render(uint32_t now) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    // HUD
    display.setCursor(0, 0);
    display.printf("S:%u", score);
    display.setCursor(46, 0);
    display.printf("B:%u", bestScore);
    display.setCursor(92, 0);
    display.print("L:");
    for (uint8_t i = 0; i < lives; ++i) {
        display.fillRect(104 + i * 7, 1, 5, 5, SH110X_WHITE);
    }
    display.drawFastHLine(0, HUD_H - 1, 128, SH110X_WHITE);

    // Platforms
    for (uint8_t i = 0; i < MAX_PLATS; ++i) {
        if (!plats[i].active) continue;
        int16_t px = (int16_t)plats[i].x;
        int16_t py = plats[i].y;
        int16_t pw = plats[i].w;
        display.fillRect(px, py, pw, 3, SH110X_WHITE);
        display.drawRect(px, py + 3, pw, 64 - (py + 3), SH110X_WHITE);
        for (int16_t bx = px + 6; bx < px + pw - 2; bx += 8) {
            display.drawFastVLine(bx, py + 3, 64 - (py + 3), SH110X_WHITE);
        }
    }

    // Coins (circles)
    for (uint8_t i = 0; i < MAX_COINS; ++i) {
        if (!coins[i].active || coins[i].collected) continue;
        int16_t cx = (int16_t)coins[i].x;
        int16_t cy = coins[i].y;
        display.drawCircle(cx, cy, 3, SH110X_WHITE);
        display.drawFastVLine(cx, cy - 1, 3, SH110X_WHITE);
    }

    // Spikes (triangles)
    for (uint8_t i = 0; i < MAX_SPIKES; ++i) {
        if (!spikes[i].active) continue;
        int16_t sx = (int16_t)spikes[i].x;
        int16_t sy = spikes[i].y;
        for (uint8_t k = 0; k < spikes[i].count; ++k) {
            int16_t tx = sx + k * 6;
            display.fillTriangle(tx, sy, tx + 3, sy - 6, tx + 6, sy, SH110X_WHITE);
        }
    }

    // Player (Habre Red Panda!)
    drawMiniHabre((int16_t)playerX, (int16_t)playerY - (crouching ? 3 : 6), !facingRight);
    if (!crouching) {
        int16_t px = (int16_t)playerX;
        int16_t py = (int16_t)playerY;
        display.drawFastVLine(px, py - 3, 2, SH110X_WHITE);
        display.drawPixel(px + (animFrame ? -1 : 1), py - 1, SH110X_WHITE);
    }

    if (state == ST_READY) {
        display.fillRect(14, 16, 100, 26, SH110X_BLACK);
        display.drawRect(14, 16, 100, 26, SH110X_WHITE);
        display.setCursor(26, 20);
        display.print("MICRO MARIO");
        display.setCursor(20, 31);
        display.print("CTR:GO  L:MENU");
    } else if (state == ST_OVER) {
        drawHabreGameOver("GAME OVER", score);
    }

    display.display();
}

} // namespace GameMicroMario

// ============================================================================
// 2. HELI / CAVE FLYER ("HELI CAVE", "RUNNER")
// ============================================================================
namespace GameHeliCave {

enum State : uint8_t { ST_READY, ST_PLAY, ST_OVER };

static constexpr int16_t HUD_H = 9;
static constexpr float HELI_X = 28.0f;
static constexpr float GRAVITY = 0.045f;
static constexpr float THRUST = -0.095f;

static State state;
static float heliY;
static float heliVy;
static float scrollX;
static float speed;
static uint32_t score;
static uint32_t bestScore = 0;
static float phaseA, phaseB;
static uint32_t lastTick;
static uint8_t rotorPhase;

struct Smoke {
    float x, y;
    uint8_t life;
};
static Smoke puffs[8];

static void caveBoundsAt(float wx, int16_t& topY, int16_t& botY) {
    // Smooth sine-sum heightmap with generous starting gap
    float center = 36.0f + 7.0f * sinf(wx * 0.022f + phaseA) + 3.0f * sinf(wx * 0.022f * 2.3f + phaseB);
    float halfGap = 22.0f - fminf(7.0f, wx * 0.0018f);
    float wobble = 1.5f * sinf(wx * 0.04f);
    topY = (int16_t)(center - halfGap + wobble);
    botY = (int16_t)(center + halfGap + wobble * 0.5f);
    if (topY < HUD_H + 2) topY = HUD_H + 2;
    if (botY > 62) botY = 62;
    if (botY - topY < 22) {
        int16_t mid = (topY + botY) / 2;
        topY = mid - 11;
        botY = mid + 11;
    }
}

static uint32_t lastGroundedMs = 0;
static uint32_t jumpBufferUntilMs = 0;

static void resetGame() {
    state = ST_READY;
    heliVy = 0.0f;
    scrollX = 0.0f;
    speed = 0.85f;
    score = 0;
    phaseA = (esp_random() % 628) * 0.01f;
    phaseB = (esp_random() % 628) * 0.01f;
    int16_t ty = 12, by = 58;
    caveBoundsAt(HELI_X, ty, by);
    heliY = (ty + by) * 0.5f;
    rotorPhase = 0;
    lastTick = millis();
    for (uint8_t i = 0; i < 8; ++i) puffs[i].life = 0;
}

static void start() {
    resetGame();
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
            lastTick = now;
            heliVy = -0.25f;
            sfxPlay(SFX_UI_START, 3);
        }
        if (now - lastTick >= 20) {
            lastTick = now;
            rotorPhase = (rotorPhase + 1) % 4;
            int16_t ty = 12, by = 58;
            caveBoundsAt(HELI_X, ty, by);
            heliY = (ty + by) * 0.5f + sinf(now * 0.006f) * 1.5f;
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

    while (now - lastTick >= 16) {
        lastTick += 16;
        rotorPhase = (rotorPhase + 1) % 4;

        bool thrusting = btnHeld(B_UP) || btnHeld(B_CENTER) ||
                         (habreImu().connected && habreImu().pitchDeg < -12.0f);
        if (thrusting) {
            heliVy += THRUST;
            if ((rotorPhase % 2) == 0) sfxBeep(8, 1);
            // Spawn exhaust puff
            for (uint8_t i = 0; i < 8; ++i) {
                if (puffs[i].life == 0) {
                    puffs[i] = { HELI_X - 8.0f, heliY, 12 };
                    break;
                }
            }
        } else {
            heliVy += GRAVITY;
        }

        if (heliVy < -0.90f) heliVy = -0.90f;
        if (heliVy > 0.90f) heliVy = 0.90f;
        heliY += heliVy;

        speed = 0.75f + fminf(0.55f, scrollX * 0.0002f);
        scrollX += speed;
        score = (uint32_t)(scrollX * 0.25f);

        for (uint8_t i = 0; i < 8; ++i) {
            if (puffs[i].life > 0) {
                puffs[i].x -= speed * 0.8f;
                puffs[i].life--;
            }
        }

        // Check collision at helicopter nose, center, tail (gentle 3px half-height)
        bool hit = false;
        for (int16_t dx = -4; dx <= 5; dx += 4) {
            int16_t ty, by;
            caveBoundsAt(scrollX + HELI_X + dx, ty, by);
            if ((int16_t)heliY - 3 <= ty || (int16_t)heliY + 3 >= by) {
                hit = true;
                break;
            }
        }

        if (hit) {
            state = ST_OVER;
            if (score > bestScore) bestScore = score;
            sfxPlay(SFX_EXPLODE, 4);
            break;
        }
    }
}

static void drawHeli(int16_t cx, int16_t cy, uint8_t rPhase) {
    // Cabin body
    display.drawRoundRect(cx - 4, cy - 3, 9, 6, 2, SH110X_WHITE);
    display.drawPixel(cx + 2, cy - 1, SH110X_WHITE);
    // Tail boom & tail rotor
    display.drawFastHLine(cx - 9, cy, 5, SH110X_WHITE);
    display.drawFastVLine(cx - 10, cy - 2, 5, SH110X_WHITE);
    // Skids
    display.drawFastHLine(cx - 4, cy + 4, 8, SH110X_WHITE);
    display.drawPixel(cx - 2, cy + 3, SH110X_WHITE);
    display.drawPixel(cx + 2, cy + 3, SH110X_WHITE);
    // Rotor mast + spinning rotor bar
    display.drawFastVLine(cx, cy - 5, 2, SH110X_WHITE);
    int16_t rw = (rPhase == 0) ? 8 : (rPhase == 1 || rPhase == 3) ? 5 : 2;
    display.drawFastHLine(cx - rw, cy - 5, rw * 2 + 1, SH110X_WHITE);
}

static void render(uint32_t now) {
    (void)now;
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    // HUD
    display.setCursor(0, 0);
    display.printf("DIST:%lu", (unsigned long)score);
    display.setCursor(74, 0);
    display.printf("BEST:%lu", (unsigned long)bestScore);
    display.drawFastHLine(0, HUD_H - 1, 128, SH110X_WHITE);

    // Cave walls (step 2px for crisp speed, filled or outlined)
    for (int16_t x = 0; x < 128; x += 2) {
        int16_t ty, by;
        caveBoundsAt(scrollX + x, ty, by);
        display.fillRect(x, HUD_H, 2, ty - HUD_H, SH110X_WHITE);
        display.fillRect(x, by, 2, 64 - by, SH110X_WHITE);
    }

    // Smoke puffs
    for (uint8_t i = 0; i < 8; ++i) {
        if (puffs[i].life > 0) {
            display.drawPixel((int16_t)puffs[i].x, (int16_t)puffs[i].y, SH110X_WHITE);
        }
    }

    // Helicopter
    drawHeli((int16_t)HELI_X, (int16_t)heliY, rotorPhase);

    if (state == ST_READY) {
        display.fillRect(14, 18, 100, 26, SH110X_BLACK);
        display.drawRect(14, 18, 100, 26, SH110X_WHITE);
        display.setCursor(34, 22);
        display.print("HELI CAVE");
        display.setCursor(20, 33);
        display.print("HOLD UP/CTR L:MNU");
    } else if (state == ST_OVER) {
        drawHabreGameOver("CRASHED!", score);
    }

    display.display();
}

} // namespace GameHeliCave

// ============================================================================
// 3. TINY WINGS / SLOPE ROLL ("TINY WINGS", "RUNNER")
// ============================================================================
namespace GameTinyWings {

enum State : uint8_t { ST_READY, ST_PLAY, ST_OVER };

static constexpr int16_t HUD_H = 10;
static constexpr float BALL_SCREEN_X = 28.0f;
static constexpr float BALL_R = 3.0f;
static constexpr float GRAVITY = 0.115f;
static constexpr float DIVE_GRAV = 0.34f;
static constexpr uint32_t ROUND_MS = 45000;

static State state;
static float worldX;
static float ballY;
static float ballVx;
static float ballVy;
static bool onSlope;
static float phase1, phase2;
static uint32_t score;
static uint32_t bestScore = 0;
static uint32_t airTicks;
static uint32_t timeLeftMs;
static uint32_t lastTick;

static float hillY(float wx) {
    return 44.0f + 12.0f * sinf(wx * 0.032f + phase1) + 4.5f * sinf(wx * 0.071f + phase2);
}

static float hillSlope(float wx) {
    // Analytical derivative dy/dx
    return 12.0f * 0.032f * cosf(wx * 0.032f + phase1) + 4.5f * 0.071f * cosf(wx * 0.071f + phase2);
}

static uint32_t lastGroundedMs = 0;
static uint32_t jumpBufferUntilMs = 0;

static void resetGame() {
    state = ST_READY;
    worldX = 0.0f;
    phase1 = (esp_random() % 628) * 0.01f;
    phase2 = (esp_random() % 628) * 0.01f;
    ballY = hillY(BALL_SCREEN_X) - BALL_R;
    ballVx = 1.4f;
    ballVy = 0.0f;
    onSlope = true;
    score = 0;
    airTicks = 0;
    timeLeftMs = ROUND_MS;
    lastTick = millis();
}

static void start() {
    resetGame();
}

static void update(uint32_t now) {
    if (state == ST_READY) {
        if (btnJustPressed(B_LEFT)) {
            sfxPlay(SFX_UI_CLICK, 3);
            habreReturnToMenu = true;
            return;
        }
        if (btnJustPressed(B_CENTER) || btnJustPressed(B_DOWN)) {
            state = ST_PLAY;
            lastTick = now;
            sfxPlay(SFX_UI_START, 3);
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

    while (now - lastTick >= 16) {
        lastTick += 16;

        if (timeLeftMs <= 16) {
            timeLeftMs = 0;
            state = ST_OVER;
            if (score > bestScore) bestScore = score;
            sfxPlay(SFX_FANFARE, 4);
            break;
        }
        timeLeftMs -= 16;

        bool diving = btnHeld(B_DOWN) || btnHeld(B_CENTER) ||
                      (habreImu().connected && habreImu().pitchDeg > 16.0f);
        float g = diving ? DIVE_GRAV : GRAVITY;

        ballVy += g;
        worldX += ballVx;
        ballY += ballVy;

        float bx = worldX + BALL_SCREEN_X;
        float groundY = hillY(bx) - BALL_R;
        float dydx = hillSlope(bx);

        if (ballY >= groundY) {
            // Landing / riding on slope
            if (!onSlope && airTicks > 20) {
                // Airtime bonus
                uint16_t bonus = (uint16_t)(airTicks / 5);
                score += bonus;
                if (airTicks > 45) {
                    timeLeftMs += 1500; // Great jump time bonus
                    sfxPlay(SFX_GOOD, 2);
                }
            }
            airTicks = 0;
            ballY = groundY;
            onSlope = true;

            // Project velocity along tangent using analytical slope dy/dx
            float invLen = 1.0f / sqrtf(1.0f + dydx * dydx);
            float tx = invLen;
            float ty = dydx * invLen;

            // Convert downward dive energy into forward speed on downslopes (dydx > 0)
            float speedMag = ballVx * tx + ballVy * ty;
            if (diving && dydx > 0.05f) {
                speedMag += dydx * 0.28f;
            } else if (diving && dydx < -0.05f) {
                // Diving into upslope slows you down
                speedMag -= 0.09f;
            } else {
                // Gentle natural downhill acceleration / uphill drag
                speedMag += dydx * 0.08f;
            }

            // Minimum & maximum forward cruise speed
            if (speedMag < 1.05f) speedMag = 1.05f;
            if (speedMag > 4.6f) speedMag = 4.6f;

            ballVx = speedMag * tx;
            ballVy = speedMag * ty;
        } else {
            onSlope = false;
            airTicks++;
            if ((airTicks % 18) == 0) {
                score += 2;
            }
        }

        // Distance score
        score = (uint32_t)(worldX * 0.12f) + (airTicks / 10);
        if (ballY < -10.0f) {
            // Cloud height bonus
            if ((airTicks % 10) == 0) score += 3;
        }
    }
}

static void render(uint32_t now) {
    (void)now;
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    // HUD
    display.setCursor(0, 0);
    display.printf("S:%lu", (unsigned long)score);
    display.setCursor(46, 0);
    display.printf("T:%lus", (unsigned long)((timeLeftMs + 999) / 1000));
    display.setCursor(86, 0);
    display.printf("B:%lu", (unsigned long)bestScore);
    display.drawFastHLine(0, HUD_H - 1, 128, SH110X_WHITE);

    // Smooth sine-wave hills drawn as filled columns
    for (int16_t x = 0; x < 128; ++x) {
        int16_t hy = (int16_t)hillY(worldX + (float)x);
        if (hy < HUD_H) hy = HUD_H;
        if (hy < 64) {
            display.drawFastVLine(x, hy, 64 - hy, SH110X_WHITE);
            // Subtle contour stripe 4px below surface
            if (hy + 4 < 64 && ((x + (int16_t)worldX) % 6 < 3)) {
                display.drawPixel(x, hy + 4, SH110X_BLACK);
            }
        }
    }

    // Ball (clamped indicator if high in sky)
    int16_t by = (int16_t)ballY;
    if (by < HUD_H + 3) {
        // Off-screen sky arrow
        display.fillTriangle((int16_t)BALL_SCREEN_X, HUD_H + 1,
                             (int16_t)BALL_SCREEN_X - 3, HUD_H + 5,
                             (int16_t)BALL_SCREEN_X + 3, HUD_H + 5, SH110X_WHITE);
    } else {
        display.fillCircle((int16_t)BALL_SCREEN_X, by, (int16_t)BALL_R, SH110X_WHITE);
        display.drawCircle((int16_t)BALL_SCREEN_X, by, (int16_t)BALL_R + 1, SH110X_BLACK);
        // Tiny wing line
        display.drawLine((int16_t)BALL_SCREEN_X - 3, by - 1, (int16_t)BALL_SCREEN_X - 6, by - 3, SH110X_WHITE);
    }

    if (state == ST_READY) {
        display.fillRect(12, 16, 104, 26, SH110X_BLACK);
        display.drawRect(12, 16, 104, 26, SH110X_WHITE);
        display.setCursor(32, 20);
        display.print("TINY WINGS");
        display.setCursor(16, 31);
        display.print("HOLD DWN/CTR L:MN");
    } else if (state == ST_OVER) {
        drawHabreGameOver("TIME UP!", score);
    }

    display.display();
}

} // namespace GameTinyWings

// ============================================================================
// 4. CROSSY ROAD / FROGGER ("CROSSY ROAD", "ARCADE")
// ============================================================================
namespace GameCrossyRoad {

enum State : uint8_t { ST_READY, ST_PLAY, ST_OVER };
enum LaneType : uint8_t { LANE_BANK, LANE_ROAD, LANE_RIVER };

static constexpr uint8_t NUM_LANES = 9; // Lane 0 = top bank, Lane 8 = bottom start bank
static constexpr int16_t HUD_H = 10;
static constexpr int16_t LANE_H = 6; // 9 * 6 = 54px -> 10..64

struct Lane {
    LaneType type;
    float speed;     // signed px/tick
    uint8_t objW;    // car or log width
    uint8_t count;   // 1..3 objects
    float objX[3];
};

static State state;
static Lane lanes[NUM_LANES];
static float frogX;
static int8_t frogLane;
static uint8_t lives;
static uint16_t score;
static uint16_t bestScore = 0;
static uint16_t wave;
static uint32_t lastTick;
static uint32_t invulnUntil;

static void buildWave() {
    float waveBoost = 1.0f + (wave - 1) * 0.14f;
    for (uint8_t i = 0; i < NUM_LANES; ++i) {
        if (i == 0 || i == 4 || i == 8) {
            lanes[i].type = LANE_BANK;
            lanes[i].speed = 0.0f;
            lanes[i].count = 0;
        } else if (i >= 1 && i <= 3) {
            // River lanes
            lanes[i].type = LANE_RIVER;
            int8_t dir = (i % 2 == 1) ? 1 : -1;
            lanes[i].speed = dir * (0.45f + (esp_random() % 45) * 0.01f) * waveBoost;
            lanes[i].objW = 22 + (esp_random() % 12);
            lanes[i].count = 2 + (esp_random() % 2);
            float spacing = 128.0f / lanes[i].count;
            float offset = (float)(esp_random() % 30);
            for (uint8_t k = 0; k < lanes[i].count; ++k) {
                lanes[i].objX[k] = fmodf(offset + k * spacing, 144.0f);
            }
        } else {
            // Road lanes (5, 6, 7)
            lanes[i].type = LANE_ROAD;
            int8_t dir = (i % 2 == 0) ? 1 : -1;
            lanes[i].speed = dir * (0.55f + (esp_random() % 55) * 0.01f) * waveBoost;
            lanes[i].objW = 12 + (esp_random() % 7);
            lanes[i].count = 2 + (esp_random() % 2);
            float spacing = 128.0f / lanes[i].count;
            float offset = (float)(esp_random() % 32);
            for (uint8_t k = 0; k < lanes[i].count; ++k) {
                lanes[i].objX[k] = fmodf(offset + k * spacing, 144.0f);
            }
        }
    }
}

static void resetFrog() {
    frogX = 62.0f;
    frogLane = NUM_LANES - 1;
}

static uint32_t lastGroundedMs = 0;
static uint32_t jumpBufferUntilMs = 0;

static void resetGame() {
    state = ST_READY;
    lives = 3;
    score = 0;
    wave = 1;
    invulnUntil = 0;
    lastTick = millis();
    buildWave();
    resetFrog();
}

static void start() {
    resetGame();
}

static void loseLife(uint32_t now) {
    if (now < invulnUntil) return;
    if (lives > 1) {
        lives--;
        sfxPlay(SFX_EXPLODE, 3);
        resetFrog();
        invulnUntil = now + 900;
    } else {
        lives = 0;
        state = ST_OVER;
        if (score > bestScore) bestScore = score;
        sfxPlay(SFX_EXPLODE, 4);
    }
}

static void update(uint32_t now) {
    if (state == ST_READY) {
        if (btnJustPressed(B_LEFT)) {
            sfxPlay(SFX_UI_CLICK, 3);
            habreReturnToMenu = true;
            return;
        }
        if (btnJustPressed(B_CENTER) || btnJustPressed(B_UP)) {
            state = ST_PLAY;
            lastTick = now;
            sfxPlay(SFX_UI_START, 3);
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

    // Hop controls
    if (btnJustPressed(B_UP)) {
        if (frogLane > 0) {
            frogLane--;
            score += 2;
            sfxBeep(12, 1);
        }
    } else if (btnJustPressed(B_DOWN)) {
        if (frogLane < NUM_LANES - 1) {
            frogLane++;
            sfxBeep(10, 1);
        }
    } else if (btnJustPressed(B_LEFT)) {
        frogX -= 7.0f;
        if (frogX < 3.0f) frogX = 3.0f;
        sfxBeep(10, 1);
    } else if (btnJustPressed(B_RIGHT)) {
        frogX += 7.0f;
        if (frogX > 124.0f) frogX = 124.0f;
        sfxBeep(10, 1);
    }

    // Reached top bank!
    if (frogLane == 0) {
        score += 25 + wave * 5;
        wave++;
        sfxPlay(SFX_FANFARE, 3);
        buildWave();
        resetFrog();
        return;
    }

    while (now - lastTick >= 16) {
        lastTick += 16;

        for (uint8_t i = 0; i < NUM_LANES; ++i) {
            if (lanes[i].type == LANE_BANK) continue;
            for (uint8_t k = 0; k < lanes[i].count; ++k) {
                lanes[i].objX[k] += lanes[i].speed;
                if (lanes[i].speed > 0 && lanes[i].objX[k] > 132.0f) {
                    lanes[i].objX[k] = -(float)lanes[i].objW - 4.0f;
                } else if (lanes[i].speed < 0 && lanes[i].objX[k] + lanes[i].objW < -4.0f) {
                    lanes[i].objX[k] = 132.0f;
                }
            }
        }

        Lane& cur = lanes[frogLane];
        if (cur.type == LANE_ROAD) {
            bool hit = false;
            for (uint8_t k = 0; k < cur.count; ++k) {
                if (frogX + 2.0f >= cur.objX[k] && frogX - 2.0f <= cur.objX[k] + cur.objW) {
                    hit = true;
                    break;
                }
            }
            if (hit) {
                loseLife(now);
                break;
            }
        } else if (cur.type == LANE_RIVER) {
            bool onLog = false;
            for (uint8_t k = 0; k < cur.count; ++k) {
                if (frogX >= cur.objX[k] - 1.0f && frogX <= cur.objX[k] + cur.objW + 1.0f) {
                    onLog = true;
                    break;
                }
            }
            if (!onLog) {
                loseLife(now);
                break;
            }
            frogX += cur.speed;
            if (frogX < 2.0f || frogX > 125.0f) {
                loseLife(now);
                break;
            }
        }
    }
}

static void render(uint32_t now) {
    (void)now;
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    // HUD
    display.setCursor(0, 0);
    display.printf("S:%u", score);
    display.setCursor(44, 0);
    display.printf("W:%u", wave);
    display.setCursor(74, 0);
    display.print("L:");
    for (uint8_t i = 0; i < lives; ++i) {
        display.fillRect(86 + i * 6, 1, 4, 5, SH110X_WHITE);
    }
    display.drawFastHLine(0, HUD_H - 1, 128, SH110X_WHITE);

    for (uint8_t i = 0; i < NUM_LANES; ++i) {
        int16_t ly = HUD_H + i * LANE_H;
        if (lanes[i].type == LANE_BANK) {
            // Subtle grass ticks on safe banks
            for (int16_t gx = 4; gx < 126; gx += 12) {
                display.drawPixel(gx, ly + 4, SH110X_WHITE);
            }
            if (i == 0) {
                // Goal flags on top bank
                for (int16_t gx = 16; gx < 120; gx += 32) {
                    display.drawFastVLine(gx, ly + 1, 4, SH110X_WHITE);
                    display.fillRect(gx, ly + 1, 3, 2, SH110X_WHITE);
                }
            }
        } else if (lanes[i].type == LANE_ROAD) {
            // Dashed lane divider
            if (i < NUM_LANES - 1 && lanes[i + 1].type == LANE_ROAD) {
                for (int16_t dx = 2; dx < 128; dx += 8) {
                    display.drawFastHLine(dx, ly + LANE_H - 1, 3, SH110X_WHITE);
                }
            }
            for (uint8_t k = 0; k < lanes[i].count; ++k) {
                int16_t cx = (int16_t)lanes[i].objX[k];
                display.fillRect(cx, ly + 1, lanes[i].objW, 4, SH110X_WHITE);
                // Windshield detail
                int16_t wx = (lanes[i].speed > 0) ? (cx + lanes[i].objW - 4) : (cx + 2);
                display.drawFastVLine(wx, ly + 2, 2, SH110X_BLACK);
            }
        } else if (lanes[i].type == LANE_RIVER) {
            // Water ripples
            for (int16_t rx = (i * 5) % 10; rx < 128; rx += 14) {
                display.drawPixel(rx, ly + 3, SH110X_WHITE);
            }
            for (uint8_t k = 0; k < lanes[i].count; ++k) {
                int16_t lx = (int16_t)lanes[i].objX[k];
                display.drawRect(lx, ly + 1, lanes[i].objW, 4, SH110X_WHITE);
                display.drawFastHLine(lx + 2, ly + 3, lanes[i].objW - 4, SH110X_WHITE);
            }
        }
    }

    // Habre Red Panda hopping across lanes
    if (now >= invulnUntil || ((now / 70) % 2 == 0)) {
        int16_t fx = (int16_t)frogX;
        int16_t fy = HUD_H + frogLane * LANE_H + 3;
        bool onLog = (lanes[frogLane].type == LANE_RIVER);
        if (onLog) {
            display.fillRect(fx - 4, fy - 3, 9, 7, SH110X_BLACK);
        }
        drawMiniHabre(fx, fy, false);
    }

    if (state == ST_READY) {
        display.fillRect(14, 17, 100, 26, SH110X_BLACK);
        display.drawRect(14, 17, 100, 26, SH110X_WHITE);
        display.setCursor(28, 21);
        display.print("CROSSY ROAD");
        display.setCursor(20, 32);
        display.print("CTR:GO  L:MENU");
    } else if (state == ST_OVER) {
        drawHabreGameOver("GAME OVER", score);
    }

    display.display();
}

} // namespace GameCrossyRoad

// ============================================================================
// 5. 5-LANE RHYTHM HERO ("RHYTHM HERO", "BRAIN")
// ============================================================================
namespace GameRhythmHero {

enum State : uint8_t { ST_READY, ST_PLAY, ST_OVER };

static constexpr uint8_t NUM_LANES = 5;
static constexpr int16_t HUD_H = 10;
static constexpr int16_t HIT_Y = 53;
static constexpr int16_t LANE_X[NUM_LANES] = { 14, 39, 64, 89, 114 };
static constexpr BtnIdx LANE_BTN[NUM_LANES] = { B_LEFT, B_UP, B_CENTER, B_RIGHT, B_DOWN };
static constexpr char LANE_LBL[NUM_LANES] = { 'L', 'U', 'C', 'R', 'D' };
static constexpr uint16_t TOTAL_BEATS = 72;

struct Note {
    float y;
    uint8_t lane;
    bool active;
};

static constexpr uint8_t MAX_NOTES = 20;

static State state;
static Note notes[MAX_NOTES];
static uint16_t score;
static uint16_t bestScore = 0;
static uint16_t combo;
static uint16_t maxCombo;
static uint8_t health; // 0..10
static uint16_t beatIndex;
static uint32_t lastBeatAt;
static uint32_t lastTick;
static uint32_t judgeUntil;
static char judgeText[10];
static bool songCleared;
static uint32_t laneFlashUntil[NUM_LANES];

static void setJudge(const char* txt, uint32_t now) {
    uint8_t i = 0;
    while (txt[i] && i < 9) {
        judgeText[i] = txt[i];
        ++i;
    }
    judgeText[i] = '\0';
    judgeUntil = now + 450;
}

static void spawnBeatNotes(uint16_t beat) {
    // Algorithmic beat pattern: steady pulse + melodic arpeggios + occasional double hits
    uint8_t primary = (beat * 3 + (beat / 4)) % NUM_LANES;
    if ((beat % 8) == 0) primary = 2; // Center downbeat
    for (uint8_t i = 0; i < MAX_NOTES; ++i) {
        if (!notes[i].active) {
            notes[i] = { (float)HUD_H, primary, true };
            break;
        }
    }

    // Occasional chord on every 8th beat after beat 16
    if (beat >= 16 && (beat % 8) == 4) {
        uint8_t secondary = (primary + 2) % NUM_LANES;
        for (uint8_t i = 0; i < MAX_NOTES; ++i) {
            if (!notes[i].active) {
                notes[i] = { (float)HUD_H, secondary, true };
                break;
            }
        }
    }
}

static uint32_t lastGroundedMs = 0;
static uint32_t jumpBufferUntilMs = 0;

static void resetGame() {
    state = ST_READY;
    score = 0;
    combo = 0;
    maxCombo = 0;
    health = 8;
    beatIndex = 0;
    songCleared = false;
    judgeText[0] = '\0';
    judgeUntil = 0;
    lastTick = millis();
    lastBeatAt = millis();
    for (uint8_t i = 0; i < MAX_NOTES; ++i) notes[i].active = false;
    for (uint8_t i = 0; i < NUM_LANES; ++i) laneFlashUntil[i] = 0;
}

static void start() {
    resetGame();
}

static void update(uint32_t now) {
    if (state == ST_READY) {
        if (btnJustPressed(B_LEFT)) {
            sfxPlay(SFX_UI_CLICK, 3);
            habreReturnToMenu = true;
            return;
        }
        if (btnJustPressed(B_CENTER)) {
            state = ST_PLAY;
            lastTick = now;
            lastBeatAt = now;
            sfxPlay(SFX_UI_START, 3);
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

    // Check lane button presses
    for (uint8_t l = 0; l < NUM_LANES; ++l) {
        if (btnJustPressed(LANE_BTN[l])) {
            laneFlashUntil[l] = now + 90;
            int16_t bestIdx = -1;
            float bestDist = 999.0f;
            for (uint8_t i = 0; i < MAX_NOTES; ++i) {
                if (notes[i].active && notes[i].lane == l) {
                    float d = fabsf(notes[i].y - (float)HIT_Y);
                    if (d < bestDist) {
                        bestDist = d;
                        bestIdx = i;
                    }
                }
            }

            if (bestIdx >= 0 && bestDist <= 7.5f) {
                notes[bestIdx].active = false;
                combo++;
                if (combo > maxCombo) maxCombo = combo;
                if (bestDist <= 3.0f) {
                    score += 30 + combo * 2;
                    if (health < 10) health++;
                    setJudge("PERFECT", now);
                    sfxBeep(22, 2);
                } else {
                    score += 15 + combo;
                    setJudge("GOOD", now);
                    sfxBeep(14, 1);
                }
            } else {
                // Mistimed tap
                combo = 0;
                if (health > 0) health--;
                setJudge("BAD", now);
                sfxBeep(6, 1);
            }
        }
    }

    // Spawn beats (tempo accelerates slightly)
    uint32_t beatInterval = 420 - (beatIndex * 2);
    if (beatInterval < 270) beatInterval = 270;
    if (beatIndex < TOTAL_BEATS && (now - lastBeatAt >= beatInterval)) {
        lastBeatAt = now;
        spawnBeatNotes(beatIndex);
        beatIndex++;
    }

    float fallSpeed = 0.85f + (beatIndex * 0.005f);
    while (now - lastTick >= 16) {
        lastTick += 16;

        bool anyActive = false;
        for (uint8_t i = 0; i < MAX_NOTES; ++i) {
            if (!notes[i].active) continue;
            anyActive = true;
            notes[i].y += fallSpeed;
            if (notes[i].y > (float)(HIT_Y + 8)) {
                notes[i].active = false;
                combo = 0;
                if (health > 0) health--;
                setJudge("MISS", now);
            }
        }

        if (health == 0) {
            state = ST_OVER;
            songCleared = false;
            if (score > bestScore) bestScore = score;
            sfxPlay(SFX_EXPLODE, 4);
            break;
        }

        if (beatIndex >= TOTAL_BEATS && !anyActive) {
            state = ST_OVER;
            songCleared = true;
            if (score > bestScore) bestScore = score;
            sfxPlay(SFX_FANFARE, 4);
            break;
        }
    }
}

static void render(uint32_t now) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    // HUD
    display.setCursor(0, 0);
    display.printf("S:%u", score);
    display.setCursor(44, 0);
    display.printf("x%u", combo);
    // Health bar
    display.drawRect(84, 1, 42, 6, SH110X_WHITE);
    if (health > 0) {
        display.fillRect(86, 3, health * 3 + (health > 5 ? 8 : 0), 2, SH110X_WHITE);
    }
    display.drawFastHLine(0, HUD_H - 1, 128, SH110X_WHITE);

    // 5 vertical lanes + hit targets
    for (uint8_t l = 0; l < NUM_LANES; ++l) {
        int16_t lx = LANE_X[l];
        display.drawFastVLine(lx, HUD_H, HIT_Y - HUD_H, SH110X_WHITE);
        if (now < laneFlashUntil[l]) {
            display.fillCircle(lx, HIT_Y, 5, SH110X_WHITE);
        } else {
            display.drawCircle(lx, HIT_Y, 4, SH110X_WHITE);
        }
        display.setCursor(lx - 2, HIT_Y + 4);
        display.print(LANE_LBL[l]);
    }
    display.drawFastHLine(0, HIT_Y, 128, SH110X_WHITE);

    // Falling notes
    for (uint8_t i = 0; i < MAX_NOTES; ++i) {
        if (!notes[i].active) continue;
        int16_t nx = LANE_X[notes[i].lane];
        int16_t ny = (int16_t)notes[i].y;
        display.fillRect(nx - 5, ny - 2, 11, 5, SH110X_WHITE);
        display.drawFastHLine(nx - 3, ny, 7, SH110X_BLACK);
    }

    // Judgement popup
    if (now < judgeUntil && judgeText[0] != '\0') {
        display.fillRect(40, 12, 48, 10, SH110X_BLACK);
        display.setCursor(43, 13);
        display.print(judgeText);
    }

    if (state == ST_READY) {
        display.fillRect(14, 16, 100, 26, SH110X_BLACK);
        display.drawRect(14, 16, 100, 26, SH110X_WHITE);
        display.setCursor(28, 20);
        display.print("RHYTHM HERO");
        display.setCursor(20, 31);
        display.print("CTR:GO  L:MENU");
    } else if (state == ST_OVER) {
        drawHabreGameOver(songCleared ? "SONG CLEAR!" : "GAME OVER", score, maxCombo);
    }

    display.display();
}

} // namespace GameRhythmHero

// ============================================================================
// MODULE REGISTRATION
// ============================================================================
static const GameEntry EXTRA2_GAMES[] = {
    { "MICRO MARIO", "RUNNER", GameMicroMario::start, GameMicroMario::update, GameMicroMario::render },
    { "HELI CAVE",   "RUNNER", GameHeliCave::start,   GameHeliCave::update,   GameHeliCave::render },
    { "TINY WINGS",  "RUNNER", GameTinyWings::start,  GameTinyWings::update,  GameTinyWings::render },
    { "CROSSY ROAD", "ARCADE", GameCrossyRoad::start, GameCrossyRoad::update, GameCrossyRoad::render },
    { "RHYTHM HERO", "BRAIN",  GameRhythmHero::start, GameRhythmHero::update, GameRhythmHero::render }
};

void registerExtra2Games(const GameEntry*& list, size_t& count) {
    list = EXTRA2_GAMES;
    count = sizeof(EXTRA2_GAMES) / sizeof(EXTRA2_GAMES[0]);
}
