#include "habre_engine.h"
#include "habre_games.h"

namespace {

// ============================================================================
// 1. AEROPLANE SHOOTER ("AERO SHOOTER")
// ============================================================================
namespace AeroShooter {

struct Bullet {
    bool active;
    float x, y;
    float vx, vy;
};

struct Enemy {
    bool active;
    uint8_t type; // 0 = scout, 1 = zigzag, 2 = heavy/boss
    float x, y;
    float vx, vy;
    int8_t hp;
    uint16_t phase;
    uint32_t lastShot;
};

struct Spark {
    bool active;
    float x, y;
    float vx, vy;
    uint8_t life;
};

struct Star {
    float x, y;
    uint8_t speed;
};

constexpr size_t MAX_PBULLETS = 14;
constexpr size_t MAX_EBULLETS = 10;
constexpr size_t MAX_ENEMIES  = 10;
constexpr size_t MAX_SPARKS   = 24;
constexpr size_t MAX_STARS    = 18;

static Bullet pBullets[MAX_PBULLETS];
static Bullet eBullets[MAX_EBULLETS];
static Enemy  enemies[MAX_ENEMIES];
static Spark  sparks[MAX_SPARKS];
static Star   stars[MAX_STARS];

static float px, py;
static uint32_t score;
static uint8_t lives;
static uint8_t wave;
static uint16_t kills;
static bool gameOver;
static bool bossActive;

static uint32_t lastTick;
static uint32_t lastFire;
static uint32_t lastSpawn;
static uint32_t invulnUntil;

static void spawnSpark(float x, float y, uint8_t count) {
    for (uint8_t c = 0; c < count; ++c) {
        for (size_t i = 0; i < MAX_SPARKS; ++i) {
            if (!sparks[i].active) {
                float ang = (float)random(0, 628) / 100.0f;
                float spd = 0.6f + (float)random(0, 18) / 10.0f;
                sparks[i] = {true, x, y, cosf(ang) * spd, sinf(ang) * spd, (uint8_t)random(7, 15)};
                break;
            }
        }
    }
}

static void spawnEnemy(uint8_t type, uint32_t now) {
    for (size_t i = 0; i < MAX_ENEMIES; ++i) {
        if (!enemies[i].active) {
            Enemy& e = enemies[i];
            e.active = true;
            e.type = type;
            e.phase = (uint16_t)random(0, 628);
            e.lastShot = now + (uint32_t)random(400, 1200);
            if (type == 2) {
                e.x = 64.0f;
                e.y = 14.0f;
                e.vx = 0.75f + wave * 0.08f;
                e.vy = 0.08f;
                e.hp = (int8_t)(5 + wave * 2);
                bossActive = true;
            } else if (type == 1) {
                e.x = (float)random(14, 114);
                e.y = 9.0f;
                e.vx = (random(0, 2) == 0 ? 1.0f : -1.0f) * (0.9f + wave * 0.06f);
                e.vy = 0.65f + wave * 0.05f;
                e.hp = 1;
            } else {
                e.x = (float)random(10, 118);
                e.y = 9.0f;
                e.vx = 0.0f;
                e.vy = 0.85f + wave * 0.07f;
                e.hp = 1;
            }
            break;
        }
    }
}

static void firePlayer(uint32_t now) {
    int8_t slots[2] = {-1, -1};
    uint8_t found = 0;
    for (size_t i = 0; i < MAX_PBULLETS && found < 2; ++i) {
        if (!pBullets[i].active) {
            slots[found++] = (int8_t)i;
        }
    }
    if (found == 2) {
        pBullets[slots[0]] = {true, px - 4.0f, py - 4.0f, 0.0f, -3.4f};
        pBullets[slots[1]] = {true, px + 4.0f, py - 4.0f, 0.0f, -3.4f};
        lastFire = now;
        sfxBeep(16, 1);
    } else if (found == 1) {
        pBullets[slots[0]] = {true, px, py - 5.0f, 0.0f, -3.4f};
        lastFire = now;
        sfxBeep(16, 1);
    }
}

static void fireEnemy(float x, float y, float vx, float vy) {
    for (size_t i = 0; i < MAX_EBULLETS; ++i) {
        if (!eBullets[i].active) {
            eBullets[i] = {true, x, y, vx, vy};
            break;
        }
    }
}

static void hitPlayer(uint32_t now) {
    if (now < invulnUntil) return;
    spawnSpark(px, py, 10);
    sfxPlay(SFX_EXPLODE, 4);
    if (lives > 0) lives--;
    invulnUntil = now + 1500;
    if (lives == 0) {
        gameOver = true;
    }
}

void start() {
    px = 64.0f;
    py = 54.0f;
    score = 0;
    lives = 3;
    wave = 1;
    kills = 0;
    gameOver = false;
    bossActive = false;
    uint32_t now = millis();
    lastTick = now;
    lastFire = 0;
    lastSpawn = now;
    invulnUntil = 0;

    for (auto& b : pBullets) b.active = false;
    for (auto& b : eBullets) b.active = false;
    for (auto& e : enemies)  e.active = false;
    for (auto& s : sparks)   s.active = false;
    for (size_t i = 0; i < MAX_STARS; ++i) {
        stars[i] = {(float)random(0, 128), (float)random(10, 64), (uint8_t)random(1, 3)};
    }
    sfxPlay(SFX_UI_START, 3);
}

void update(uint32_t now) {
    if (gameOver) {
        if (btnJustPressed(B_CENTER)) {
            start();
        } else if (btnJustPressed(B_LEFT)) {
            habreReturnToMenu = true;
        }
        return;
    }

    if (now - lastTick < 32) return; // ~31 Hz simulation
    lastTick = now;

    // 4-way movement (Buttons + MPU-6050 tilt)
    const float spd = 2.0f;
    if (btnHeld(B_LEFT))  px -= spd;
    if (btnHeld(B_RIGHT)) px += spd;
    if (btnHeld(B_UP))    py -= spd;
    if (btnHeld(B_DOWN))  py += spd;
    const HabreImuData& imu = habreImu();
    if (imu.connected) {
        if (fabsf(imu.rollDeg) > 9.0f)  px += constrain(imu.rollDeg / 22.0f, -1.0f, 1.0f) * spd;
        if (fabsf(imu.pitchDeg) > 9.0f) py += constrain(imu.pitchDeg / 22.0f, -1.0f, 1.0f) * spd;
    }
    if (px < 7.0f)   px = 7.0f;
    if (px > 120.0f) px = 120.0f;
    if (py < 16.0f)  py = 16.0f;
    if (py > 57.0f)  py = 57.0f;

    // Rapid twin fire
    if ((btnJustPressed(B_CENTER) || btnHeld(B_CENTER)) && (now - lastFire >= 135)) {
        firePlayer(now);
    }

    // Starfield
    for (auto& st : stars) {
        st.y += st.speed * 0.7f;
        if (st.y >= 64.0f) {
            st.y = 10.0f;
            st.x = (float)random(0, 128);
        }
    }

    // Spawn enemies / waves
    uint32_t spawnInterval = (wave >= 6) ? 520 : (uint32_t)(1050 - wave * 85);
    if (!bossActive && (now - lastSpawn >= spawnInterval)) {
        lastSpawn = now;
        if (kills > 0 && (kills % 12 == 0)) {
            spawnEnemy(2, now);
        } else {
            uint8_t t = (random(0, 100) < (30 + wave * 6)) ? 1 : 0;
            spawnEnemy(t, now);
        }
    }

    // Player bullets
    for (auto& b : pBullets) {
        if (!b.active) continue;
        b.x += b.vx;
        b.y += b.vy;
        if (b.y < 9.0f) b.active = false;
    }

    // Enemy bullets
    for (auto& b : eBullets) {
        if (!b.active) continue;
        b.x += b.vx;
        b.y += b.vy;
        if (b.y >= 64.0f || b.x < 0.0f || b.x >= 128.0f) {
            b.active = false;
            continue;
        }
        if (fabsf(b.x - px) < 5.0f && fabsf(b.y - py) < 5.0f) {
            b.active = false;
            hitPlayer(now);
        }
    }

    // Enemies
    bossActive = false;
    for (auto& e : enemies) {
        if (!e.active) continue;
        if (e.type == 2) {
            bossActive = true;
            e.x += e.vx;
            if (e.x < 14.0f || e.x > 114.0f) e.vx = -e.vx;
            if (e.y < 20.0f) e.y += e.vy;
            if (now - e.lastShot >= 850) {
                e.lastShot = now;
                fireEnemy(e.x - 4.0f, e.y + 5.0f, -0.35f, 1.7f);
                fireEnemy(e.x + 4.0f, e.y + 5.0f,  0.35f, 1.7f);
            }
        } else if (e.type == 1) {
            e.x += e.vx;
            e.y += e.vy;
            if (e.x < 8.0f || e.x > 119.0f) e.vx = -e.vx;
            if (now - e.lastShot >= 1450) {
                e.lastShot = now;
                fireEnemy(e.x, e.y + 4.0f, 0.0f, 1.8f);
            }
        } else {
            e.y += e.vy;
        }

        if (e.y > 67.0f) {
            e.active = false;
            continue;
        }

        // Check player bullets vs enemy
        float hitW = (e.type == 2) ? 9.0f : 5.5f;
        float hitH = (e.type == 2) ? 5.5f : 4.5f;
        for (auto& b : pBullets) {
            if (!b.active) continue;
            if (fabsf(b.x - e.x) <= hitW && fabsf(b.y - e.y) <= hitH) {
                b.active = false;
                e.hp--;
                spawnSpark(b.x, b.y, 2);
                if (e.hp <= 0) {
                    e.active = false;
                    spawnSpark(e.x, e.y, (e.type == 2) ? 14 : 6);
                    if (e.type == 2) {
                        score += 100 * wave;
                        wave++;
                        sfxPlay(SFX_FANFARE, 4);
                    } else {
                        score += (e.type == 1) ? 20 : 10;
                        sfxPlay(SFX_EXPLODE, 2);
                    }
                    kills++;
                    break;
                } else {
                    sfxBeep(15, 1);
                }
            }
        }

        if (e.active && fabsf(e.x - px) < (hitW + 3.0f) && fabsf(e.y - py) < (hitH + 3.0f)) {
            if (e.type != 2) e.active = false;
            hitPlayer(now);
        }
    }

    // Sparks
    for (auto& s : sparks) {
        if (!s.active) continue;
        s.x += s.vx;
        s.y += s.vy;
        if (--s.life == 0) s.active = false;
    }
}

void render(uint32_t now) {
    display.clearDisplay();
    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);

    // HUD
    display.setCursor(0, 0);
    display.printf("S:%04lu W:%u", (unsigned long)score, wave);
    for (uint8_t i = 0; i < lives; ++i) {
        int16_t lx = 122 - i * 8;
        display.drawTriangle(lx, 1, lx - 3, 6, lx + 3, 6, SH110X_WHITE);
    }
    display.drawFastHLine(0, 8, 128, SH110X_WHITE);

    // Stars
    for (const auto& st : stars) {
        display.drawPixel((int16_t)st.x, (int16_t)st.y, SH110X_WHITE);
    }

    // Player bullets
    for (const auto& b : pBullets) {
        if (b.active) {
            display.drawFastVLine((int16_t)b.x, (int16_t)b.y - 2, 4, SH110X_WHITE);
        }
    }

    // Enemy bullets
    for (const auto& b : eBullets) {
        if (b.active) {
            display.fillRect((int16_t)b.x - 1, (int16_t)b.y - 1, 2, 3, SH110X_WHITE);
        }
    }

    // Enemies
    for (const auto& e : enemies) {
        if (!e.active) continue;
        int16_t ex = (int16_t)e.x;
        int16_t ey = (int16_t)e.y;
        if (e.type == 2) {
            // Heavy boss ship
            display.drawFastHLine(ex - 9, ey - 2, 19, SH110X_WHITE);
            display.drawLine(ex - 9, ey - 2, ex - 4, ey + 4, SH110X_WHITE);
            display.drawLine(ex + 9, ey - 2, ex + 4, ey + 4, SH110X_WHITE);
            display.fillRect(ex - 3, ey - 4, 7, 6, SH110X_WHITE);
            display.drawFastHLine(ex - 4, ey + 4, 9, SH110X_WHITE);
        } else if (e.type == 1) {
            // Zig-zag interceptor
            display.drawLine(ex - 5, ey - 2, ex, ey + 4, SH110X_WHITE);
            display.drawLine(ex + 5, ey - 2, ex, ey + 4, SH110X_WHITE);
            display.drawFastHLine(ex - 4, ey - 2, 9, SH110X_WHITE);
            display.drawPixel(ex, ey - 3, SH110X_WHITE);
        } else {
            // Scout
            display.drawTriangle(ex, ey + 4, ex - 4, ey - 3, ex + 4, ey - 3, SH110X_WHITE);
            display.drawFastVLine(ex, ey - 4, 4, SH110X_WHITE);
        }
    }

    // Player jet (blink when invulnerable)
    if (!gameOver && (now >= invulnUntil || ((now / 80) & 1))) {
        int16_t x = (int16_t)px;
        int16_t y = (int16_t)py;
        // Fuselage
        display.drawFastVLine(x, y - 5, 10, SH110X_WHITE);
        display.drawFastVLine(x - 1, y - 2, 6, SH110X_WHITE);
        display.drawFastVLine(x + 1, y - 2, 6, SH110X_WHITE);
        // Swept wings
        display.drawLine(x - 1, y - 1, x - 6, y + 3, SH110X_WHITE);
        display.drawLine(x + 1, y - 1, x + 6, y + 3, SH110X_WHITE);
        display.drawFastHLine(x - 6, y + 3, 13, SH110X_WHITE);
        // Tail
        display.drawFastHLine(x - 3, y + 5, 7, SH110X_WHITE);
        // Thruster flicker
        if ((now / 60) & 1) {
            display.drawPixel(x, y + 6, SH110X_WHITE);
        }
    }

    // Sparks
    for (const auto& s : sparks) {
        if (s.active) {
            display.drawPixel((int16_t)s.x, (int16_t)s.y, SH110X_WHITE);
        }
    }

    if (gameOver) {
        drawHabreGameOver("GAME OVER", score);
    }

    display.display();
}

} // namespace AeroShooter

// ============================================================================
// 2. TETRIS ("TETRIS")
// ============================================================================
namespace TetrisGame {

constexpr uint8_t COLS = 10;
constexpr uint8_t ROWS = 20;
constexpr uint8_t CELL = 3;
constexpr int16_t BX  = 49;
constexpr int16_t BY  = 2;

static const uint16_t SHAPES[7][4] = {
    {0x0F00, 0x2222, 0x00F0, 0x4444}, // I
    {0x6600, 0x6600, 0x6600, 0x6600}, // O
    {0x4E00, 0x4640, 0x0E40, 0x4C40}, // T
    {0x6C00, 0x4620, 0x06C0, 0x8C40}, // S
    {0xC600, 0x2640, 0x0C60, 0x4C80}, // Z
    {0x8E00, 0x6440, 0x0E20, 0x44C0}, // J
    {0x2E00, 0x4460, 0x0E80, 0xC440}  // L
};

static uint8_t board[ROWS][COLS];
static uint8_t curType, curRot;
static int8_t  curX, curY;
static uint8_t nextType;
static uint32_t score;
static uint16_t linesCleared;
static uint8_t level;
static bool gameOver;

static uint32_t lastDrop;
static uint32_t lastMoveX;
static uint32_t lastSoft;

static inline bool maskBit(uint16_t mask, uint8_t r, uint8_t c) {
    return (mask & (0x8000 >> (r * 4 + c))) != 0;
}

static bool fits(uint8_t type, uint8_t rot, int8_t px, int8_t py) {
    uint16_t m = SHAPES[type][rot];
    for (uint8_t r = 0; r < 4; ++r) {
        for (uint8_t c = 0; c < 4; ++c) {
            if (!maskBit(m, r, c)) continue;
            int8_t gx = px + (int8_t)c;
            int8_t gy = py + (int8_t)r;
            if (gx < 0 || gx >= COLS || gy >= ROWS) return false;
            if (gy >= 0 && board[gy][gx] != 0) return false;
        }
    }
    return true;
}

static void spawnPiece() {
    curType = nextType;
    nextType = (uint8_t)random(0, 7);
    curRot = 0;
    curX = 3;
    curY = 0;
    if (!fits(curType, curRot, curX, curY)) {
        gameOver = true;
        sfxPlay(SFX_EXPLODE, 4);
    }
}

static void lockAndClear() {
    uint16_t m = SHAPES[curType][curRot];
    for (uint8_t r = 0; r < 4; ++r) {
        for (uint8_t c = 0; c < 4; ++c) {
            if (!maskBit(m, r, c)) continue;
            int8_t gx = curX + (int8_t)c;
            int8_t gy = curY + (int8_t)r;
            if (gy < 0) {
                gameOver = true;
                sfxPlay(SFX_EXPLODE, 4);
                return;
            }
            if (gx >= 0 && gx < COLS && gy < ROWS) {
                board[gy][gx] = 1;
            }
        }
    }

    uint8_t cleared = 0;
    for (int8_t r = ROWS - 1; r >= 0; --r) {
        bool full = true;
        for (uint8_t c = 0; c < COLS; ++c) {
            if (board[r][c] == 0) { full = false; break; }
        }
        if (full) {
            cleared++;
            for (int8_t rr = r; rr > 0; --rr) {
                for (uint8_t c = 0; c < COLS; ++c) {
                    board[rr][c] = board[rr - 1][c];
                }
            }
            for (uint8_t c = 0; c < COLS; ++c) board[0][c] = 0;
            r++; // re-check shifted row
        }
    }

    if (cleared > 0) {
        static const uint16_t pts[5] = {0, 100, 300, 500, 800};
        score += (uint32_t)pts[cleared] * level;
        linesCleared += cleared;
        level = (uint8_t)(1 + linesCleared / 10);
        if (cleared == 4) sfxPlay(SFX_FANFARE, 4);
        else              sfxPlay(SFX_GOOD, 3);
    } else {
        sfxBeep(15, 1);
    }

    spawnPiece();
}

void start() {
    for (uint8_t r = 0; r < ROWS; ++r)
        for (uint8_t c = 0; c < COLS; ++c)
            board[r][c] = 0;

    score = 0;
    linesCleared = 0;
    level = 1;
    gameOver = false;
    nextType = (uint8_t)random(0, 7);
    spawnPiece();
    uint32_t now = millis();
    lastDrop = now;
    lastMoveX = now;
    lastSoft = now;
    sfxPlay(SFX_UI_START, 3);
}

void update(uint32_t now) {
    if (gameOver) {
        if (btnJustPressed(B_CENTER)) {
            start();
        } else if (btnJustPressed(B_LEFT)) {
            habreReturnToMenu = true;
        }
        return;
    }

    // Horizontal movement
    if (btnJustPressed(B_LEFT)) {
        if (fits(curType, curRot, curX - 1, curY)) { curX--; sfxBeep(10, 1); }
        lastMoveX = now + 110;
    } else if (btnJustPressed(B_RIGHT)) {
        if (fits(curType, curRot, curX + 1, curY)) { curX++; sfxBeep(10, 1); }
        lastMoveX = now + 110;
    } else if (now >= lastMoveX && (now - lastMoveX >= 75)) {
        if (btnHeld(B_LEFT) && fits(curType, curRot, curX - 1, curY)) {
            curX--;
            lastMoveX = now;
        } else if (btnHeld(B_RIGHT) && fits(curType, curRot, curX + 1, curY)) {
            curX++;
            lastMoveX = now;
        }
    }

    // Rotate (UP) with wall kick
    if (btnJustPressed(B_UP)) {
        uint8_t nr = (uint8_t)((curRot + 1) & 3);
        static const int8_t kicks[5] = {0, -1, 1, -2, 2};
        for (int8_t k : kicks) {
            if (fits(curType, nr, curX + k, curY)) {
                curRot = nr;
                curX += k;
                sfxBeep(18, 1);
                break;
            }
        }
    }

    // Hard drop (CENTER)
    if (btnJustPressed(B_CENTER)) {
        while (fits(curType, curRot, curX, curY + 1)) {
            curY++;
        }
        lockAndClear();
        lastDrop = now;
        return;
    }

    // Soft drop (DOWN)
    if (btnHeld(B_DOWN) && (now - lastSoft >= 55)) {
        lastSoft = now;
        if (fits(curType, curRot, curX, curY + 1)) {
            curY++;
            lastDrop = now;
        } else {
            lockAndClear();
            lastDrop = now;
            return;
        }
    }

    // Gravity
    int32_t interval = 560 - (int32_t)(level - 1) * 45;
    if (interval < 95) interval = 95;
    if (now - lastDrop >= (uint32_t)interval) {
        lastDrop = now;
        if (fits(curType, curRot, curX, curY + 1)) {
            curY++;
        } else {
            lockAndClear();
        }
    }
}

void render(uint32_t /*now*/) {
    display.clearDisplay();
    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);

    // Left HUD
    display.setCursor(2, 2);
    display.print("TETRIS");
    display.setCursor(2, 16);
    display.print("SCORE");
    display.setCursor(2, 25);
    display.printf("%lu", (unsigned long)score);
    display.setCursor(2, 38);
    display.printf("LN:%u", linesCleared);
    display.setCursor(2, 50);
    display.printf("LV:%u", level);

    // Board frame
    display.drawRect(BX - 2, BY - 1, COLS * CELL + 4, ROWS * CELL + 2, SH110X_WHITE);

    // Placed blocks
    for (uint8_t r = 0; r < ROWS; ++r) {
        for (uint8_t c = 0; c < COLS; ++c) {
            if (board[r][c]) {
                display.fillRect(BX + c * CELL, BY + r * CELL, CELL - 1, CELL - 1, SH110X_WHITE);
            }
        }
    }

    if (!gameOver) {
        // Ghost piece
        int8_t gy = curY;
        while (fits(curType, curRot, curX, gy + 1)) gy++;
        uint16_t m = SHAPES[curType][curRot];
        for (uint8_t r = 0; r < 4; ++r) {
            for (uint8_t c = 0; c < 4; ++c) {
                if (!maskBit(m, r, c)) continue;
                int8_t py = gy + (int8_t)r;
                int8_t px = curX + (int8_t)c;
                if (py >= 0) {
                    display.drawPixel(BX + px * CELL + 1, BY + py * CELL + 1, SH110X_WHITE);
                }
            }
        }

        // Active piece
        for (uint8_t r = 0; r < 4; ++r) {
            for (uint8_t c = 0; c < 4; ++c) {
                if (!maskBit(m, r, c)) continue;
                int8_t py = curY + (int8_t)r;
                int8_t px = curX + (int8_t)c;
                if (py >= 0) {
                    display.fillRect(BX + px * CELL, BY + py * CELL, CELL - 1, CELL - 1, SH110X_WHITE);
                }
            }
        }
    }

    // Next piece preview (right side)
    display.setCursor(88, 4);
    display.print("NEXT");
    display.drawRect(88, 15, 22, 22, SH110X_WHITE);
    uint16_t nm = SHAPES[nextType][0];
    for (uint8_t r = 0; r < 4; ++r) {
        for (uint8_t c = 0; c < 4; ++c) {
            if (maskBit(nm, r, c)) {
                display.fillRect(91 + c * 4, 18 + r * 4, 3, 3, SH110X_WHITE);
            }
        }
    }

    if (gameOver) {
        drawHabreGameOver("GAME OVER", score);
    }

    display.display();
}

} // namespace TetrisGame

// ============================================================================
// 3. PONG ("PONG")
// ============================================================================
namespace PongGame {

enum State : uint8_t { SERVE, PLAY, PAUSE, GAME_OVER };

constexpr int16_t PAD_W = 3;
constexpr int16_t PAD_H = 14;
constexpr float   P_X   = 4.0f;
constexpr float   AI_X  = 121.0f;
constexpr uint8_t WIN_SCORE = 7;

static State state;
static float pY, aiY;
static float bx, by, bvx, bvy;
static uint8_t pScore, aiScore;
static int8_t serveDir;
static uint8_t pauseSel; // 0 = RESUME, 1 = MENU
static uint32_t lastTick;

static void resetBall(int8_t dir) {
    bx = 64.0f;
    by = 32.0f;
    bvx = (float)dir * 2.1f;
    bvy = (random(0, 2) == 0 ? 1.0f : -1.0f) * 1.1f;
    serveDir = dir;
    state = SERVE;
}

void start() {
    pY = 25.0f;
    aiY = 25.0f;
    pScore = 0;
    aiScore = 0;
    pauseSel = 0;
    lastTick = millis();
    resetBall(1);
    sfxPlay(SFX_UI_START, 3);
}

void update(uint32_t now) {
    if (state == GAME_OVER) {
        if (btnJustPressed(B_CENTER)) {
            start();
        } else if (btnJustPressed(B_LEFT)) {
            habreReturnToMenu = true;
        }
        return;
    }

    if (state == PAUSE) {
        if (btnJustPressed(B_UP) || btnJustPressed(B_DOWN)) {
            pauseSel ^= 1;
            sfxPlay(SFX_UI_CLICK, 2);
        } else if (btnJustPressed(B_CENTER)) {
            if (pauseSel == 0) {
                state = PLAY;
                lastTick = now;
                sfxPlay(SFX_UI_CLICK, 2);
            } else {
                habreReturnToMenu = true;
            }
        }
        return;
    }

    if (state == SERVE) {
        if (btnHeld(B_UP))   pY -= 1.8f;
        if (btnHeld(B_DOWN)) pY += 1.8f;
        if (pY < 2.0f) pY = 2.0f;
        if (pY > 62.0f - PAD_H) pY = 62.0f - PAD_H;
        if (btnJustPressed(B_CENTER)) {
            state = PLAY;
            lastTick = now;
            sfxBeep(35, 2);
        }
        return;
    }

    // PLAY state
    if (btnJustPressed(B_CENTER)) {
        pauseSel = 0;
        state = PAUSE;
        sfxPlay(SFX_UI_CLICK, 2);
        return;
    }

    if (now - lastTick < 24) return; // ~42 Hz physics
    lastTick = now;

    // Player paddle (Buttons + MPU-6050 tilt)
    if (btnHeld(B_UP))   pY -= 2.0f;
    if (btnHeld(B_DOWN)) pY += 2.0f;
    const HabreImuData& imu = habreImu();
    if (imu.connected && fabsf(imu.pitchDeg) > 8.0f) {
        pY += constrain(imu.pitchDeg / 22.0f, -1.0f, 1.0f) * 2.2f;
    }
    if (pY < 2.0f) pY = 2.0f;
    if (pY > 62.0f - PAD_H) pY = 62.0f - PAD_H;

    // AI paddle
    float aiCenter = aiY + PAD_H * 0.5f;
    if (bvx > 0.0f) {
        if (by < aiCenter - 2.0f)      aiY -= 1.45f;
        else if (by > aiCenter + 2.0f) aiY += 1.45f;
    } else {
        if (aiCenter < 30.0f)      aiY += 0.6f;
        else if (aiCenter > 34.0f) aiY -= 0.6f;
    }
    if (aiY < 2.0f) aiY = 2.0f;
    if (aiY > 62.0f - PAD_H) aiY = 62.0f - PAD_H;

    // Ball motion
    bx += bvx;
    by += bvy;

    // Top & bottom bounce
    if (by <= 2.0f) {
        by = 2.0f;
        bvy = fabsf(bvy);
        sfxBeep(20, 1);
    } else if (by >= 61.0f) {
        by = 61.0f;
        bvy = -fabsf(bvy);
        sfxBeep(20, 1);
    }

    // Player paddle bounce
    if (bvx < 0.0f && bx <= P_X + PAD_W + 1.0f && bx >= P_X - 1.0f) {
        if (by >= pY - 1.5f && by <= pY + PAD_H + 1.5f) {
            float rel = (by - (pY + PAD_H * 0.5f)) / (PAD_H * 0.5f);
            if (rel < -1.0f) rel = -1.0f;
            if (rel >  1.0f) rel =  1.0f;
            float spd = sqrtf(bvx * bvx + bvy * bvy) * 1.05f;
            if (spd > 3.6f) spd = 3.6f;
            float ang = rel * 0.92f; // ~53 deg max
            bvx = cosf(ang) * spd;
            bvy = sinf(ang) * spd;
            bx = P_X + PAD_W + 1.5f;
            sfxBeep(35, 2);
        }
    }

    // AI paddle bounce
    if (bvx > 0.0f && bx >= AI_X - 1.5f && bx <= AI_X + PAD_W + 1.0f) {
        if (by >= aiY - 1.5f && by <= aiY + PAD_H + 1.5f) {
            float rel = (by - (aiY + PAD_H * 0.5f)) / (PAD_H * 0.5f);
            if (rel < -1.0f) rel = -1.0f;
            if (rel >  1.0f) rel =  1.0f;
            float spd = sqrtf(bvx * bvx + bvy * bvy) * 1.04f;
            if (spd > 3.6f) spd = 3.6f;
            float ang = rel * 0.92f;
            bvx = -cosf(ang) * spd;
            bvy = sinf(ang) * spd;
            bx = AI_X - 1.5f;
            sfxBeep(35, 2);
        }
    }

    // Scoring
    if (bx < 0.0f) {
        aiScore++;
        if (aiScore >= WIN_SCORE) {
            state = GAME_OVER;
            sfxPlay(SFX_EXPLODE, 4);
        } else {
            sfxPlay(SFX_EXPLODE, 2);
            resetBall(1);
        }
    } else if (bx >= 128.0f) {
        pScore++;
        if (pScore >= WIN_SCORE) {
            state = GAME_OVER;
            sfxPlay(SFX_FANFARE, 4);
        } else {
            sfxPlay(SFX_GOOD, 3);
            resetBall(-1);
        }
    }
}

void render(uint32_t /*now*/) {
    display.clearDisplay();
    display.setTextColor(SH110X_WHITE);

    // Court borders & dashed center net
    display.drawFastHLine(0, 0, 128, SH110X_WHITE);
    display.drawFastHLine(0, 63, 128, SH110X_WHITE);
    for (int16_t y = 3; y < 61; y += 6) {
        display.drawFastVLine(64, y, 3, SH110X_WHITE);
    }

    // Scores
    display.setTextSize(2);
    display.setCursor(42, 4);
    display.printf("%u", pScore);
    display.setCursor(74, 4);
    display.printf("%u", aiScore);

    // Paddles & ball
    display.fillRect((int16_t)P_X, (int16_t)pY, PAD_W, PAD_H, SH110X_WHITE);
    display.fillRect((int16_t)AI_X, (int16_t)aiY, PAD_W, PAD_H, SH110X_WHITE);
    display.fillRect((int16_t)bx - 1, (int16_t)by - 1, 3, 3, SH110X_WHITE);

    display.setTextSize(1);
    if (state == SERVE) {
        display.setCursor(36, 48);
        display.print("CTR: SERVE");
    } else if (state == PAUSE) {
        display.fillRect(30, 16, 68, 34, SH110X_BLACK);
        display.drawRect(30, 16, 68, 34, SH110X_WHITE);
        display.setCursor(46, 20);
        display.print("PAUSED");
        display.setCursor(40, 31);
        display.print(pauseSel == 0 ? "> RESUME" : "  RESUME");
        display.setCursor(40, 40);
        display.print(pauseSel == 1 ? "> MENU" : "  MENU");
    } else if (state == GAME_OVER) {
        drawHabreGameOver(pScore >= WIN_SCORE ? "YOU WIN!" : "CPU WINS!", pScore);
    }

    display.display();
}

} // namespace PongGame

// ============================================================================
// 4. BREAKOUT ("BREAKOUT")
// ============================================================================
namespace BreakoutGame {

enum State : uint8_t { ATTACHED, PLAY, PAUSE, GAME_OVER };

constexpr uint8_t B_ROWS = 4;
constexpr uint8_t B_COLS = 10;
constexpr int16_t PAD_W  = 22;
constexpr int16_t PAD_H  = 3;
constexpr int16_t PAD_Y  = 59;

static uint8_t bricks[B_ROWS][B_COLS];
static State state;
static float padX;
static float bx, by, bvx, bvy;
static uint32_t score;
static uint8_t lives;
static uint8_t combo;
static uint8_t level;
static uint8_t pauseSel;
static uint32_t lastTick;

static void initBricks() {
    for (uint8_t r = 0; r < B_ROWS; ++r) {
        for (uint8_t c = 0; c < B_COLS; ++c) {
            bricks[r][c] = (r < 2) ? 2 : 1; // Top 2 rows = 2-hit (filled)
        }
    }
}

static void attachBall() {
    state = ATTACHED;
    bx = padX + PAD_W * 0.5f;
    by = (float)(PAD_Y - 2);
    combo = 1;
}

void start() {
    padX = 53.0f;
    score = 0;
    lives = 3;
    level = 1;
    pauseSel = 0;
    lastTick = millis();
    initBricks();
    attachBall();
    sfxPlay(SFX_UI_START, 3);
}

void update(uint32_t now) {
    if (state == GAME_OVER) {
        if (btnJustPressed(B_CENTER)) {
            start();
        } else if (btnJustPressed(B_LEFT)) {
            habreReturnToMenu = true;
        }
        return;
    }

    if (state == PAUSE) {
        if (btnJustPressed(B_UP) || btnJustPressed(B_DOWN)) {
            pauseSel ^= 1;
            sfxPlay(SFX_UI_CLICK, 2);
        } else if (btnJustPressed(B_CENTER)) {
            if (pauseSel == 0) {
                state = PLAY;
                lastTick = now;
                sfxPlay(SFX_UI_CLICK, 2);
            } else {
                habreReturnToMenu = true;
            }
        }
        return;
    }

    if (now - lastTick < 26) return;
    lastTick = now;

    // Paddle movement (Buttons + MPU-6050 tilt)
    if (btnHeld(B_LEFT))  padX -= 2.4f;
    if (btnHeld(B_RIGHT)) padX += 2.4f;
    const HabreImuData& imu = habreImu();
    if (imu.connected && fabsf(imu.rollDeg) > 8.0f) {
        padX += constrain(imu.rollDeg / 20.0f, -1.0f, 1.0f) * 2.6f;
    }
    if (padX < 1.0f) padX = 1.0f;
    if (padX > 127.0f - PAD_W) padX = 127.0f - PAD_W;

    if (state == ATTACHED) {
        bx = padX + PAD_W * 0.5f;
        by = (float)(PAD_Y - 2);
        if (btnJustPressed(B_CENTER)) {
            float spd = 1.85f + (level - 1) * 0.18f;
            if (spd > 2.8f) spd = 2.8f;
            bvx = (random(0, 2) == 0 ? -0.65f : 0.65f) * spd;
            bvy = -spd;
            state = PLAY;
            sfxBeep(35, 2);
        }
        return;
    }

    // PLAY state
    if (btnJustPressed(B_CENTER)) {
        pauseSel = 0;
        state = PAUSE;
        sfxPlay(SFX_UI_CLICK, 2);
        return;
    }

    bx += bvx;
    by += bvy;

    // Walls
    if (bx <= 1.0f) {
        bx = 1.0f;
        bvx = fabsf(bvx);
        sfxBeep(15, 1);
    } else if (bx >= 126.0f) {
        bx = 126.0f;
        bvx = -fabsf(bvx);
        sfxBeep(15, 1);
    }
    if (by <= 10.0f) {
        by = 10.0f;
        bvy = fabsf(bvy);
        sfxBeep(15, 1);
    }

    // Paddle collision
    if (bvy > 0.0f && by >= PAD_Y - 1.5f && by <= PAD_Y + PAD_H) {
        if (bx >= padX - 1.5f && bx <= padX + PAD_W + 1.5f) {
            float rel = (bx - (padX + PAD_W * 0.5f)) / (PAD_W * 0.5f);
            if (rel < -1.0f) rel = -1.0f;
            if (rel >  1.0f) rel =  1.0f;
            float spd = sqrtf(bvx * bvx + bvy * bvy);
            float ang = rel * 1.05f;
            bvx = sinf(ang) * spd;
            bvy = -cosf(ang) * spd;
            by = PAD_Y - 2.0f;
            combo = 1;
            sfxBeep(30, 2);
        }
    }

    // Brick collision
    uint16_t remaining = 0;
    bool hitBrick = false;
    for (uint8_t r = 0; r < B_ROWS; ++r) {
        for (uint8_t c = 0; c < B_COLS; ++c) {
            if (bricks[r][c] == 0) continue;
            remaining++;
            if (hitBrick) continue;

            int16_t rx = 4 + c * 12;
            int16_t ry = 12 + r * 5;
            if (bx >= rx - 1 && bx <= rx + 11 && by >= ry - 1 && by <= ry + 4) {
                bricks[r][c]--;
                if (bricks[r][c] == 0) remaining--;
                score += (uint32_t)10 * combo;
                if (combo < 8) combo++;
                // Determine bounce axis
                float cx = rx + 5.5f;
                float cy = ry + 2.0f;
                if (fabsf(bx - cx) / 5.5f > fabsf(by - cy) / 2.0f) {
                    bvx = -bvx;
                } else {
                    bvy = -bvy;
                }
                hitBrick = true;
                sfxPlay(SFX_GOOD, 2);
            }
        }
    }

    if (remaining == 0) {
        level++;
        initBricks();
        attachBall();
        sfxPlay(SFX_FANFARE, 4);
        return;
    }

    // Bottom miss
    if (by > 64.0f) {
        if (lives > 0) lives--;
        if (lives == 0) {
            state = GAME_OVER;
            sfxPlay(SFX_EXPLODE, 4);
        } else {
            sfxPlay(SFX_EXPLODE, 2);
            attachBall();
        }
    }
}

void render(uint32_t /*now*/) {
    display.clearDisplay();
    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);

    // HUD
    display.setCursor(0, 0);
    display.printf("S:%04lu", (unsigned long)score);
    if (combo > 1) {
        display.setCursor(48, 0);
        display.printf("x%u", combo);
    }
    display.setCursor(74, 0);
    display.printf("L%u", level);
    for (uint8_t i = 0; i < lives; ++i) {
        display.fillCircle(122 - i * 7, 4, 2, SH110X_WHITE);
    }
    display.drawFastHLine(0, 8, 128, SH110X_WHITE);

    // Bricks: 2-hit = filled, 1-hit = hollow
    for (uint8_t r = 0; r < B_ROWS; ++r) {
        for (uint8_t c = 0; c < B_COLS; ++c) {
            uint8_t hp = bricks[r][c];
            if (hp == 0) continue;
            int16_t rx = 4 + c * 12;
            int16_t ry = 12 + r * 5;
            if (hp >= 2) {
                display.fillRect(rx, ry, 11, 4, SH110X_WHITE);
            } else {
                display.drawRect(rx, ry, 11, 4, SH110X_WHITE);
            }
        }
    }

    // Paddle & ball
    display.fillRect((int16_t)padX, PAD_Y, PAD_W, PAD_H, SH110X_WHITE);
    display.fillRect((int16_t)bx - 1, (int16_t)by - 1, 3, 3, SH110X_WHITE);

    if (state == ATTACHED) {
        display.setCursor(32, 42);
        display.print("CTR: LAUNCH");
    } else if (state == PAUSE) {
        display.fillRect(30, 18, 68, 34, SH110X_BLACK);
        display.drawRect(30, 18, 68, 34, SH110X_WHITE);
        display.setCursor(46, 22);
        display.print("PAUSED");
        display.setCursor(40, 33);
        display.print(pauseSel == 0 ? "> RESUME" : "  RESUME");
        display.setCursor(40, 42);
        display.print(pauseSel == 1 ? "> MENU" : "  MENU");
    } else if (state == GAME_OVER) {
        drawHabreGameOver("GAME OVER", score);
    }

    display.display();
}

} // namespace BreakoutGame

// ============================================================================
// 5. SNAKE ("SNAKE")
// ============================================================================
namespace SnakeGame {

constexpr uint8_t G_COLS = 32;
constexpr uint8_t G_ROWS = 13;
constexpr uint8_t CELL   = 4;
constexpr int16_t GY_OFF = 12;
constexpr uint16_t MAX_LEN = G_COLS * G_ROWS;

struct Pt { int8_t x, y; };

static Pt body[MAX_LEN];
static uint16_t len;
static int8_t dirX, dirY;
static int8_t nextDirX, nextDirY;
static Pt food;
static uint32_t score;
static bool paused;
static bool gameOver;
static uint32_t lastStep;

static void spawnFood() {
    for (uint16_t tries = 0; tries < 256; ++tries) {
        int8_t fx = (int8_t)random(0, G_COLS);
        int8_t fy = (int8_t)random(0, G_ROWS);
        bool occ = false;
        for (uint16_t i = 0; i < len; ++i) {
            if (body[i].x == fx && body[i].y == fy) { occ = true; break; }
        }
        if (!occ) { food = {fx, fy}; return; }
    }
    food = {0, 0};
}

void start() {
    len = 4;
    for (uint16_t i = 0; i < len; ++i) {
        body[i] = {(int8_t)(10 - i), 6};
    }
    dirX = 1; dirY = 0;
    nextDirX = 1; nextDirY = 0;
    score = 0;
    paused = false;
    gameOver = false;
    lastStep = millis();
    spawnFood();
    sfxPlay(SFX_UI_START, 3);
}

void update(uint32_t now) {
    if (gameOver) {
        if (btnJustPressed(B_CENTER)) {
            start();
        } else if (btnJustPressed(B_LEFT)) {
            habreReturnToMenu = true;
        }
        return;
    }

    if (btnJustPressed(B_CENTER)) {
        paused = !paused;
        sfxPlay(SFX_UI_CLICK, 2);
        return;
    }

    if (paused) {
        if (btnJustPressed(B_LEFT)) {
            habreReturnToMenu = true;
        }
        return;
    }

    // Prevent 180-degree reverse against active direction
    if (btnJustPressed(B_UP) && dirY != 1)         { nextDirX = 0;  nextDirY = -1; }
    else if (btnJustPressed(B_DOWN) && dirY != -1) { nextDirX = 0;  nextDirY = 1;  }
    else if (btnJustPressed(B_LEFT) && dirX != 1)  { nextDirX = -1; nextDirY = 0;  }
    else if (btnJustPressed(B_RIGHT) && dirX != -1){ nextDirX = 1;  nextDirY = 0;  }

    int32_t interval = 140 - (int32_t)((len - 4) * 2);
    if (interval < 75) interval = 75;
    if (now - lastStep < (uint32_t)interval) return;
    lastStep = now;

    dirX = nextDirX;
    dirY = nextDirY;

    int8_t nx = body[0].x + dirX;
    int8_t ny = body[0].y + dirY;

    // Wall collision
    if (nx < 0 || nx >= G_COLS || ny < 0 || ny >= G_ROWS) {
        gameOver = true;
        sfxPlay(SFX_EXPLODE, 4);
        return;
    }

    bool ate = (nx == food.x && ny == food.y);
    uint16_t checkLen = ate ? len : (len - 1);
    for (uint16_t i = 0; i < checkLen; ++i) {
        if (body[i].x == nx && body[i].y == ny) {
            gameOver = true;
            sfxPlay(SFX_EXPLODE, 4);
            return;
        }
    }

    if (ate && len < MAX_LEN) {
        len++;
        score += 10;
        sfxPlay(SFX_GOOD, 3);
    }

    for (uint16_t i = len - 1; i > 0; --i) {
        body[i] = body[i - 1];
    }
    body[0] = {nx, ny};

    if (ate) spawnFood();
}

void render(uint32_t now) {
    display.clearDisplay();
    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);

    // HUD
    display.setCursor(0, 1);
    display.printf("SNAKE  S:%04lu", (unsigned long)score);
    display.setCursor(92, 1);
    display.printf("L:%u", len);
    display.drawFastHLine(0, 10, 128, SH110X_WHITE);

    // Blinking food
    if ((now / 200) & 1) {
        display.fillRect(food.x * CELL + 1, GY_OFF + food.y * CELL + 1, 2, 2, SH110X_WHITE);
    } else {
        display.drawRect(food.x * CELL, GY_OFF + food.y * CELL, CELL, CELL, SH110X_WHITE);
    }

    // Snake body
    for (uint16_t i = 0; i < len; ++i) {
        int16_t sx = body[i].x * CELL;
        int16_t sy = GY_OFF + body[i].y * CELL;
        if (i == 0) {
            display.fillRect(sx, sy, CELL, CELL, SH110X_WHITE);
        } else {
            display.fillRect(sx, sy, CELL - 1, CELL - 1, SH110X_WHITE);
        }
    }

    if (paused) {
        display.fillRect(20, 20, 88, 28, SH110X_BLACK);
        display.drawRect(20, 20, 88, 28, SH110X_WHITE);
        display.setCursor(46, 24);
        display.print("PAUSED");
        display.setCursor(25, 36);
        display.print("CTR:GO  L:MENU");
    } else if (gameOver) {
        drawHabreGameOver("GAME OVER", score);
    }

    display.display();
}

} // namespace SnakeGame

// ============================================================================
// REGISTRY
// ============================================================================
static const GameEntry ARCADE1_GAMES[] = {
    {"AERO SHOOTER", "ARCADE", AeroShooter::start,  AeroShooter::update,  AeroShooter::render},
    {"TETRIS",       "ARCADE", TetrisGame::start,   TetrisGame::update,   TetrisGame::render},
    {"PONG",         "ARCADE", PongGame::start,     PongGame::update,     PongGame::render},
    {"BREAKOUT",     "ARCADE", BreakoutGame::start, BreakoutGame::update, BreakoutGame::render},
    {"SNAKE",        "ARCADE", SnakeGame::start,    SnakeGame::update,    SnakeGame::render}
};

} // namespace

void registerArcade1Games(const GameEntry*& list, size_t& count) {
    list = ARCADE1_GAMES;
    count = sizeof(ARCADE1_GAMES) / sizeof(ARCADE1_GAMES[0]);
}
