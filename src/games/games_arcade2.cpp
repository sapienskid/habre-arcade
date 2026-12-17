#include "habre_engine.h"
#include "habre_games.h"
#include <math.h>
#include <string.h>

// ============================================================================
// 1. ASTEROIDS ("ASTEROIDS", "ARCADE")
// ============================================================================
namespace GameAsteroids {

static constexpr int MAX_ROCKS   = 24;
static constexpr int MAX_BULLETS = 6;
static constexpr int ROCK_VERTS  = 8;
static constexpr float PI_F      = 3.14159265f;
static constexpr float PLAY_TOP  = 8.0f;
static constexpr float PLAY_H    = 56.0f;

struct Ship {
    float x, y;
    float vx, vy;
    float angle;
    uint32_t invulnUntil;
};

struct Bullet {
    bool active;
    float x, y;
    float vx, vy;
    uint32_t expireAt;
};

struct Rock {
    bool active;
    uint8_t size; // 3 = large, 2 = medium, 1 = small
    float x, y;
    float vx, vy;
    float angle;
    float spin;
    float baseR;
    int8_t noise[ROCK_VERTS]; // radial offset in tenths of baseR
};

static Ship ship;
static Bullet bullets[MAX_BULLETS];
static Rock rocks[MAX_ROCKS];
static int score = 0;
static int lives = 3;
static int wave = 1;
static bool gameOver = false;
static uint32_t lastMs = 0;
static uint32_t hyperCooldownUntil = 0;

static float wrapX(float x) {
    while (x < 0.0f) x += 128.0f;
    while (x >= 128.0f) x -= 128.0f;
    return x;
}

static float wrapY(float y) {
    while (y < PLAY_TOP) y += PLAY_H;
    while (y >= 64.0f) y -= PLAY_H;
    return y;
}

static void spawnRock(uint8_t size, float x, float y, float vx, float vy) {
    for (int i = 0; i < MAX_ROCKS; i++) {
        if (!rocks[i].active) {
            Rock& r = rocks[i];
            r.active = true;
            r.size = size;
            r.x = wrapX(x);
            r.y = wrapY(y);
            r.vx = vx;
            r.vy = vy;
            r.angle = (random(0, 628)) * 0.01f;
            r.spin = (random(-180, 181)) * 0.01f;
            r.baseR = (size == 3) ? 9.5f : ((size == 2) ? 5.5f : 3.0f);
            for (int v = 0; v < ROCK_VERTS; v++) {
                r.noise[v] = (int8_t)random(-3, 4);
            }
            return;
        }
    }
}

static void spawnWave(int w) {
    for (int i = 0; i < MAX_ROCKS; i++) rocks[i].active = false;
    int count = 3 + w;
    if (count > 8) count = 8;
    for (int i = 0; i < count; i++) {
        float x, y;
        do {
            x = (float)random(0, 128);
            y = PLAY_TOP + (float)random(0, (int)PLAY_H);
        } while (fabsf(x - ship.x) < 22.0f && fabsf(y - ship.y) < 18.0f);
        float ang = random(0, 628) * 0.01f;
        float spd = 10.0f + w * 2.5f + random(0, 10);
        spawnRock(3, x, y, cosf(ang) * spd, sinf(ang) * spd);
    }
}

static void resetShip(uint32_t now) {
    ship.x = 64.0f;
    ship.y = PLAY_TOP + PLAY_H * 0.5f;
    ship.vx = 0.0f;
    ship.vy = 0.0f;
    ship.angle = -PI_F * 0.5f;
    ship.invulnUntil = now + 2000;
}

static void start() {
    uint32_t now = millis();
    score = 0;
    lives = 3;
    wave = 1;
    gameOver = false;
    hyperCooldownUntil = 0;
    for (int i = 0; i < MAX_BULLETS; i++) bullets[i].active = false;
    resetShip(now);
    spawnWave(wave);
    lastMs = now;
    sfxPlay(SFX_UI_START, 3);
}

static void update(uint32_t now) {
    float dt = (now - lastMs) * 0.001f;
    lastMs = now;
    if (dt > 0.05f) dt = 0.05f;

    if (gameOver) {
        if (btnJustPressed(B_CENTER)) {
            start();
        } else if (btnJustPressed(B_LEFT)) {
            habreReturnToMenu = true;
        }
        return;
    }

    // Ship controls
    if (btnHeld(B_LEFT))  ship.angle -= 3.8f * dt;
    if (btnHeld(B_RIGHT)) ship.angle += 3.8f * dt;

    if (btnHeld(B_UP)) {
        ship.vx += cosf(ship.angle) * 62.0f * dt;
        ship.vy += sinf(ship.angle) * 62.0f * dt;
        float spd = sqrtf(ship.vx * ship.vx + ship.vy * ship.vy);
        if (spd > 68.0f) {
            ship.vx = (ship.vx / spd) * 68.0f;
            ship.vy = (ship.vy / spd) * 68.0f;
        }
    }

    // Light space drag
    ship.vx *= (1.0f - 0.35f * dt);
    ship.vy *= (1.0f - 0.35f * dt);

    ship.x = wrapX(ship.x + ship.vx * dt);
    ship.y = wrapY(ship.y + ship.vy * dt);

    // Hyperspace
    if (btnJustPressed(B_DOWN) && now >= hyperCooldownUntil) {
        ship.x = (float)random(8, 120);
        ship.y = PLAY_TOP + (float)random(6, (int)PLAY_H - 6);
        ship.vx = 0.0f;
        ship.vy = 0.0f;
        ship.invulnUntil = now + 700;
        hyperCooldownUntil = now + 1200;
        sfxBeep(25, 2);
    }

    // Fire bullet
    if (btnJustPressed(B_CENTER)) {
        for (int i = 0; i < MAX_BULLETS; i++) {
            if (!bullets[i].active) {
                bullets[i].active = true;
                bullets[i].x = wrapX(ship.x + cosf(ship.angle) * 4.5f);
                bullets[i].y = wrapY(ship.y + sinf(ship.angle) * 4.5f);
                bullets[i].vx = ship.vx * 0.35f + cosf(ship.angle) * 95.0f;
                bullets[i].vy = ship.vy * 0.35f + sinf(ship.angle) * 95.0f;
                bullets[i].expireAt = now + 950;
                sfxBeep(12, 1);
                break;
            }
        }
    }

    // Update bullets
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (!bullets[i].active) continue;
        if (now >= bullets[i].expireAt) {
            bullets[i].active = false;
            continue;
        }
        bullets[i].x = wrapX(bullets[i].x + bullets[i].vx * dt);
        bullets[i].y = wrapY(bullets[i].y + bullets[i].vy * dt);
    }

    // Update rocks & collisions
    int activeRocks = 0;
    for (int i = 0; i < MAX_ROCKS; i++) {
        Rock& r = rocks[i];
        if (!r.active) continue;
        activeRocks++;
        r.x = wrapX(r.x + r.vx * dt);
        r.y = wrapY(r.y + r.vy * dt);
        r.angle += r.spin * dt;

        // Bullet vs rock
        bool hit = false;
        for (int b = 0; b < MAX_BULLETS; b++) {
            if (!bullets[b].active) continue;
            float dx = bullets[b].x - r.x;
            float dy = bullets[b].y - r.y;
            if (dx * dx + dy * dy <= (r.baseR + 1.5f) * (r.baseR + 1.5f)) {
                bullets[b].active = false;
                hit = true;
                break;
            }
        }

        if (hit) {
            r.active = false;
            if (r.size == 3) score += 20;
            else if (r.size == 2) score += 50;
            else score += 100;

            if (r.size > 1) {
                uint8_t ns = r.size - 1;
                float a1 = r.angle + 0.8f;
                float a2 = r.angle - 0.8f;
                float spd = 16.0f + (3 - ns) * 8.0f + wave * 1.5f;
                spawnRock(ns, r.x, r.y, cosf(a1) * spd, sinf(a1) * spd);
                spawnRock(ns, r.x, r.y, cosf(a2) * spd, sinf(a2) * spd);
            }
            sfxPlay(SFX_GOOD, 2);
            continue;
        }

        // Ship vs rock
        if (now >= ship.invulnUntil) {
            float dx = ship.x - r.x;
            float dy = ship.y - r.y;
            float hitR = r.baseR + 2.5f;
            if (dx * dx + dy * dy <= hitR * hitR) {
                lives--;
                sfxPlay(SFX_EXPLODE, 4);
                if (lives <= 0) {
                    gameOver = true;
                } else {
                    resetShip(now);
                }
            }
        }
    }

    if (activeRocks == 0 && !gameOver) {
        wave++;
        spawnWave(wave);
        ship.invulnUntil = now + 1200;
        sfxPlay(SFX_FANFARE, 3);
    }
}

static void render(uint32_t now) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    // HUD
    display.setCursor(0, 0);
    display.printf("%05d", score);
    display.setCursor(46, 0);
    display.printf("W%d", wave);

    // Lives icons
    for (int i = 0; i < lives; i++) {
        int lx = 118 - i * 8;
        display.drawTriangle(lx, 1, lx - 3, 6, lx + 3, 6, SH110X_WHITE);
    }
    display.drawFastHLine(0, 7, 128, SH110X_WHITE);

    // Rocks
    for (int i = 0; i < MAX_ROCKS; i++) {
        const Rock& r = rocks[i];
        if (!r.active) continue;
        int16_t px[ROCK_VERTS], py[ROCK_VERTS];
        for (int v = 0; v < ROCK_VERTS; v++) {
            float a = r.angle + (2.0f * PI_F * v) / ROCK_VERTS;
            float rad = r.baseR * (1.0f + r.noise[v] * 0.08f);
            px[v] = (int16_t)roundf(r.x + cosf(a) * rad);
            py[v] = (int16_t)roundf(r.y + sinf(a) * rad);
        }
        for (int v = 0; v < ROCK_VERTS; v++) {
            int n = (v + 1) % ROCK_VERTS;
            display.drawLine(px[v], py[v], px[n], py[n], SH110X_WHITE);
        }
    }

    // Bullets
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (!bullets[i].active) continue;
        display.fillRect((int16_t)bullets[i].x, (int16_t)bullets[i].y, 2, 2, SH110X_WHITE);
    }

    // Ship
    if (!gameOver && (now >= ship.invulnUntil || ((now / 90) & 1))) {
        float c = cosf(ship.angle), s = sinf(ship.angle);
        float cL = cosf(ship.angle + 2.45f), sL = sinf(ship.angle + 2.45f);
        float cR = cosf(ship.angle - 2.45f), sR = sinf(ship.angle - 2.45f);

        int16_t x0 = (int16_t)roundf(ship.x + c * 4.5f);
        int16_t y0 = (int16_t)roundf(ship.y + s * 4.5f);
        int16_t x1 = (int16_t)roundf(ship.x + cL * 4.0f);
        int16_t y1 = (int16_t)roundf(ship.y + sL * 4.0f);
        int16_t x2 = (int16_t)roundf(ship.x + cR * 4.0f);
        int16_t y2 = (int16_t)roundf(ship.y + sR * 4.0f);
        display.drawTriangle(x0, y0, x1, y1, x2, y2, SH110X_WHITE);

        if (btnHeld(B_UP) && ((now / 50) & 1)) {
            int16_t fx = (int16_t)roundf(ship.x - c * 6.5f);
            int16_t fy = (int16_t)roundf(ship.y - s * 6.5f);
            display.drawLine((x1 + x2) / 2, (y1 + y2) / 2, fx, fy, SH110X_WHITE);
        }
    }

    if (gameOver) {
        drawHabreGameOver("GAME OVER", score);
    }

    display.display();
}

} // namespace GameAsteroids


// ============================================================================
// 2. LUNAR LANDER ("LUNAR LANDER", "ARCADE")
// ============================================================================
namespace GameLunarLander {

static constexpr float GRAVITY     = 19.0f;
static constexpr float THRUST_ACC  = 46.0f;
static constexpr float MAX_SAFE_VY = 18.0f;
static constexpr float MAX_SAFE_VX = 12.0f;
static constexpr float MAX_SAFE_ANG = 0.28f; // ~16 deg

enum State : uint8_t { PLAYING, LANDED, CRASHED };

static uint8_t terrainY[128];
static int padX1 = 50;
static int padX2 = 68;
static int padY  = 54;

static float lx, ly, vx, vy, angle;
static float fuel = 100.0f;
static int score = 0;
static int level = 1;
static State state = PLAYING;
static uint32_t lastMs = 0;
static const char* endReason = "";

static void midpointDisplace(int i0, int i1, int disp) {
    if (i1 - i0 <= 1) return;
    int mid = (i0 + i1) / 2;
    int avg = (terrainY[i0] + terrainY[i1]) / 2;
    int y = avg + random(-disp, disp + 1);
    if (y < 28) y = 28;
    if (y > 61) y = 61;
    terrainY[mid] = (uint8_t)y;
    int nextDisp = (disp * 6) / 10;
    if (nextDisp < 1) nextDisp = 1;
    midpointDisplace(i0, mid, nextDisp);
    midpointDisplace(mid, i1, nextDisp);
}

static void generateTerrain() {
    int padW = 20 - (level - 1) * 2;
    if (padW < 12) padW = 12;
    padX1 = random(16, 112 - padW);
    padX2 = padX1 + padW;
    padY  = random(44, 59);

    terrainY[0] = (uint8_t)random(34, 52);
    terrainY[127] = (uint8_t)random(34, 52);
    terrainY[padX1] = (uint8_t)padY;
    terrainY[padX2] = (uint8_t)padY;

    midpointDisplace(0, padX1, 14);
    midpointDisplace(padX2, 127, 14);
    for (int x = padX1; x <= padX2; x++) {
        terrainY[x] = (uint8_t)padY;
    }
}

static void initRound(bool resetAll) {
    if (resetAll) {
        score = 0;
        level = 1;
    }
    generateTerrain();
    lx = (float)random(18, 110);
    ly = 13.0f;
    vx = (float)random(-8, 9);
    vy = 2.0f;
    angle = 0.0f;
    fuel = 100.0f;
    state = PLAYING;
    endReason = "";
    lastMs = millis();
}

static void start() {
    initRound(true);
    sfxPlay(SFX_UI_START, 3);
}

static void update(uint32_t now) {
    float dt = (now - lastMs) * 0.001f;
    lastMs = now;
    if (dt > 0.05f) dt = 0.05f;

    if (state != PLAYING) {
        if (btnJustPressed(B_CENTER)) {
            if (state == LANDED) {
                level++;
                initRound(false);
                sfxPlay(SFX_UI_START, 3);
            } else {
                start();
            }
        } else if (btnJustPressed(B_LEFT)) {
            habreReturnToMenu = true;
        }
        return;
    }

    if (btnHeld(B_LEFT))  angle -= 2.4f * dt;
    if (btnHeld(B_RIGHT)) angle += 2.4f * dt;
    const HabreImuData& imu = habreImu();
    if (imu.connected && fabsf(imu.rollDeg) > 10.0f) {
        angle += constrain(imu.rollDeg / 25.0f, -1.0f, 1.0f) * 2.4f * dt;
    }
    if (angle < -1.3f) angle = -1.3f;
    if (angle > 1.3f)  angle = 1.3f;

    bool thrusting = (btnHeld(B_UP) || btnHeld(B_CENTER)) && (fuel > 0.0f);
    if (thrusting) {
        vx += sinf(angle) * THRUST_ACC * dt;
        vy -= cosf(angle) * THRUST_ACC * dt;
        fuel -= 16.0f * dt;
        if (fuel < 0.0f) fuel = 0.0f;
        if ((now % 60) < 20) sfxBeep(10, 1);
    }

    vy += GRAVITY * dt;
    lx += vx * dt;
    ly += vy * dt;

    if (lx < 4.0f) { lx = 4.0f; vx = 0.0f; }
    if (lx > 123.0f) { lx = 123.0f; vx = 0.0f; }
    if (ly < 10.0f) { ly = 10.0f; if (vy < 0.0f) vy = 0.0f; }

    // Check terrain contact at lander feet
    int xL = (int)roundf(lx - 3.0f);
    int xR = (int)roundf(lx + 3.0f);
    if (xL < 0) xL = 0;
    if (xR > 127) xR = 127;

    int minGround = 63;
    for (int x = xL; x <= xR; x++) {
        if (terrainY[x] < minGround) minGround = terrainY[x];
    }

    if (ly + 4.0f >= (float)minGround) {
        bool onPad = (lx - 2.0f >= (float)padX1) && (lx + 2.0f <= (float)padX2);
        bool speedOk = (vy <= MAX_SAFE_VY) && (fabsf(vx) <= MAX_SAFE_VX);
        bool angleOk = (fabsf(angle) <= MAX_SAFE_ANG);

        if (onPad && speedOk && angleOk) {
            state = LANDED;
            ly = (float)padY - 4.0f;
            score += 100 + (int)(fuel * 2.0f);
            endReason = "SAFE LANDING!";
            sfxPlay(SFX_FANFARE, 4);
        } else {
            state = CRASHED;
            if (!onPad) endReason = "MISSED PAD";
            else if (!angleOk) endReason = "BAD ANGLE";
            else endReason = "TOO FAST!";
            sfxPlay(SFX_EXPLODE, 4);
        }
    }
}

static void render(uint32_t now) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    // HUD: Score, Fuel bar, VY
    display.setCursor(0, 0);
    display.printf("L%d %04d", level, score);
    display.drawRect(52, 1, 36, 5, SH110X_WHITE);
    int fw = (int)((fuel / 100.0f) * 34.0f);
    if (fw > 0) display.fillRect(53, 2, fw, 3, SH110X_WHITE);
    display.setCursor(92, 0);
    display.printf("V%2d", (int)vy);

    // Terrain
    for (int x = 0; x < 127; x++) {
        display.drawLine(x, terrainY[x], x + 1, terrainY[x + 1], SH110X_WHITE);
    }
    // Highlight landing pad
    display.drawFastHLine(padX1, padY + 1, padX2 - padX1 + 1, SH110X_WHITE);
    display.drawFastVLine(padX1, padY - 2, 3, SH110X_WHITE);
    display.drawFastVLine(padX2, padY - 2, 3, SH110X_WHITE);

    // Lander
    if (state != CRASHED) {
        float s = sinf(angle), c = cosf(angle);
        auto rotX = [&](float px, float py) -> int16_t {
            return (int16_t)roundf(lx + px * c - py * s);
        };
        auto rotY = [&](float px, float py) -> int16_t {
            return (int16_t)roundf(ly + px * s + py * c);
        };

        int16_t nx = rotX(0, -4), ny = rotY(0, -4);
        int16_t blx = rotX(-3, 2), bly = rotY(-3, 2);
        int16_t brx = rotX(3, 2), bry = rotY(3, 2);
        display.drawTriangle(nx, ny, blx, bly, brx, bry, SH110X_WHITE);

        // Landing legs
        display.drawLine(blx, bly, rotX(-4, 4), rotY(-4, 4), SH110X_WHITE);
        display.drawLine(brx, bry, rotX(4, 4), rotY(4, 4), SH110X_WHITE);

        // Thrust flame
        if (state == PLAYING && (btnHeld(B_UP) || btnHeld(B_CENTER)) && fuel > 0.0f && ((now / 45) & 1)) {
            int16_t fx = rotX(0, 6 + (now % 3));
            int16_t fy = rotY(0, 6 + (now % 3));
            display.drawLine(rotX(-1, 2), rotY(-1, 2), fx, fy, SH110X_WHITE);
            display.drawLine(rotX(1, 2), rotY(1, 2), fx, fy, SH110X_WHITE);
        }
    } else {
        // Crash debris
        for (int i = 0; i < 6; i++) {
            float a = i * 1.047f;
            display.drawLine((int16_t)lx, (int16_t)ly,
                             (int16_t)(lx + cosf(a) * 6), (int16_t)(ly + sinf(a) * 6), SH110X_WHITE);
        }
    }

    if (state != PLAYING) {
        drawHabreGameOver(endReason, score);
    }

    display.display();
}

} // namespace GameLunarLander


// ============================================================================
// 3. TRON LIGHT CYCLES ("TRON CYCLES", "ARCADE")
// ============================================================================
namespace GameTronCycles {

static constexpr int ARENA_W = 128;
static constexpr int ARENA_H = 56;
static constexpr int ARENA_Y = 8;

// 128x56 bitmask = 896 bytes
static uint8_t grid[ARENA_H][ARENA_W / 8];

static const int8_t DX[4] = {1, 0, -1, 0}; // 0:R, 1:D, 2:L, 3:U
static const int8_t DY[4] = {0, 1, 0, -1};

struct Cycle {
    int16_t x, y;
    uint8_t dir;
    bool alive;
};

static Cycle player, ai;
static int pScore = 0, aiScore = 0;
static bool roundOver = false;
static const char* resultMsg = "";
static uint32_t lastStepMs = 0;
static uint32_t stepCounter = 0;

static inline bool getCell(int x, int y) {
    if (x < 0 || x >= ARENA_W || y < 0 || y >= ARENA_H) return true;
    return (grid[y][x >> 3] & (1 << (x & 7))) != 0;
}

static inline void setCell(int x, int y) {
    if (x < 0 || x >= ARENA_W || y < 0 || y >= ARENA_H) return;
    grid[y][x >> 3] |= (1 << (x & 7));
}

static void clearArena() {
    memset(grid, 0, sizeof(grid));
    for (int x = 0; x < ARENA_W; x++) {
        setCell(x, 0);
        setCell(x, ARENA_H - 1);
    }
    for (int y = 0; y < ARENA_H; y++) {
        setCell(0, y);
        setCell(ARENA_W - 1, y);
    }
}

static int rayDist(int x, int y, uint8_t dir) {
    int d = 0;
    while (d < 24) {
        x += DX[dir];
        y += DY[dir];
        if (getCell(x, y)) break;
        d++;
    }
    return d;
}

static void chooseAiDir() {
    int fwd = rayDist(ai.x, ai.y, ai.dir);
    if (fwd >= 4 && random(0, 100) < 92) return;

    uint8_t leftDir = (ai.dir + 3) & 3;
    uint8_t rightDir = (ai.dir + 1) & 3;
    int dL = rayDist(ai.x, ai.y, leftDir);
    int dR = rayDist(ai.x, ai.y, rightDir);

    if (fwd >= dL && fwd >= dR && fwd > 0) return;
    if (dL > dR) ai.dir = leftDir;
    else if (dR > dL) ai.dir = rightDir;
    else if (dL > 0) ai.dir = (random(0, 2) == 0) ? leftDir : rightDir;
}

static void initRound() {
    clearArena();
    player = {24, ARENA_H / 2, 0, true};
    ai     = {ARENA_W - 25, ARENA_H / 2, 2, true};
    setCell(player.x, player.y);
    setCell(ai.x, ai.y);
    roundOver = false;
    resultMsg = "";
    stepCounter = 0;
    lastStepMs = millis();
}

static void start() {
    pScore = 0;
    aiScore = 0;
    initRound();
    sfxPlay(SFX_UI_START, 3);
}

static void stepCycles(bool movePlayer, bool moveAi) {
    int16_t pnx = player.x, pny = player.y;
    int16_t anx = ai.x, any = ai.y;

    if (movePlayer) {
        pnx += DX[player.dir];
        pny += DY[player.dir];
    }
    if (moveAi) {
        chooseAiDir();
        anx += DX[ai.dir];
        any += DY[ai.dir];
    }

    bool pCrash = movePlayer && getCell(pnx, pny);
    bool aCrash = moveAi && getCell(anx, any);
    if (movePlayer && moveAi && pnx == anx && pny == any) {
        pCrash = true;
        aCrash = true;
    }

    if (pCrash || aCrash) {
        roundOver = true;
        if (pCrash && aCrash) {
            resultMsg = "DRAW!";
            sfxPlay(SFX_EXPLODE, 3);
        } else if (pCrash) {
            aiScore++;
            resultMsg = "AI WINS!";
            sfxPlay(SFX_EXPLODE, 4);
        } else {
            pScore++;
            resultMsg = "YOU WIN!";
            sfxPlay(SFX_FANFARE, 4);
        }
        return;
    }

    if (movePlayer) {
        player.x = pnx;
        player.y = pny;
        setCell(player.x, player.y);
    }
    if (moveAi) {
        ai.x = anx;
        ai.y = any;
        setCell(ai.x, ai.y);
    }
}

static void update(uint32_t now) {
    if (roundOver) {
        if (btnJustPressed(B_CENTER)) {
            initRound();
            sfxPlay(SFX_UI_START, 3);
        } else if (btnJustPressed(B_LEFT)) {
            habreReturnToMenu = true;
        }
        return;
    }

    // Prevent 180-degree self-reversal
    if (btnJustPressed(B_RIGHT) && player.dir != 2) player.dir = 0;
    else if (btnJustPressed(B_DOWN) && player.dir != 3) player.dir = 1;
    else if (btnJustPressed(B_LEFT) && player.dir != 0) player.dir = 2;
    else if (btnJustPressed(B_UP) && player.dir != 1) player.dir = 3;

    // Tick every 35ms; boost moves player twice per tick or halves interval
    uint32_t interval = 65;
    if (now - lastStepMs >= interval) {
        lastStepMs = now;
        stepCounter++;
        stepCycles(true, true);
        if (!roundOver && btnHeld(B_CENTER)) {
            stepCycles(true, false);
        }
    }
}

static void render(uint32_t now) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    // HUD
    display.setCursor(0, 0);
    display.printf("YOU:%d", pScore);
    display.setCursor(48, 0);
    display.print(btnHeld(B_CENTER) ? "BOOST" : "TRON ");
    display.setCursor(92, 0);
    display.printf("AI:%d", aiScore);

    // Arena pixels
    for (int y = 0; y < ARENA_H; y++) {
        for (int x = 0; x < ARENA_W; x++) {
            if (getCell(x, y)) {
                display.drawPixel(x, ARENA_Y + y, SH110X_WHITE);
            }
        }
    }

    // Highlight cycle heads
    if ((now / 80) & 1) {
        display.fillRect(player.x - 1, ARENA_Y + player.y - 1, 3, 3, SH110X_WHITE);
    }
    display.drawRect(ai.x - 1, ARENA_Y + ai.y - 1, 3, 3, SH110X_WHITE);

    if (roundOver) {
        drawHabreGameOver(resultMsg, pScore);
    }

    display.display();
}

} // namespace GameTronCycles


// ============================================================================
// 4. SPACE INVADERS ("SPACE INVADERS", "ARCADE")
// ============================================================================
namespace GameSpaceInvaders {

static constexpr int ROWS = 3;
static constexpr int COLS = 8;
static constexpr int ALIEN_W = 8;
static constexpr int ALIEN_H = 5;
static constexpr int MAX_ABULLETS = 4;
static constexpr int BUNKER_COUNT = 3;
static constexpr int BUNKER_W = 12;
static constexpr int BUNKER_H = 5;

// 4-bit half-row patterns (mirrored to 8px wide), 3 alien types x 2 anim frames
static const uint8_t ALIEN_HALF[3][2][ALIEN_H] = {
    { {0x1, 0x3, 0x7, 0x5, 0x2}, {0x1, 0x3, 0x7, 0x5, 0x4} }, // Top
    { {0x2, 0x7, 0xD, 0xF, 0x5}, {0x2, 0x7, 0xD, 0xF, 0xA} }, // Mid
    { {0x3, 0x7, 0xD, 0xF, 0x6}, {0x3, 0x7, 0xD, 0xF, 0x9} }  // Bot
};

struct Bullet {
    bool active;
    float x, y;
};

static bool alive[ROWS][COLS];
static float fleetX, fleetY;
static int8_t fleetDir = 1;
static uint8_t animFrame = 0;
static uint32_t lastMarchMs = 0;

static float playerX = 64.0f;
static Bullet pBullet;
static Bullet aBullets[MAX_ABULLETS];
static uint16_t bunkers[BUNKER_COUNT][BUNKER_H]; // 12 bits per row

static int score = 0;
static int lives = 3;
static int wave = 1;
static bool gameOver = false;
static uint32_t lastMs = 0;
static uint32_t lastAlienFireMs = 0;

static void initBunkers() {
    static const uint16_t arch[BUNKER_H] = {
        0x3FC, // 001111111100
        0x7FE, // 011111111110
        0xFFF, // 111111111111
        0xF0F, // 111100001111
        0xE07  // 111000000111
    };
    for (int b = 0; b < BUNKER_COUNT; b++) {
        for (int r = 0; r < BUNKER_H; r++) {
            bunkers[b][r] = arch[r];
        }
    }
}

static int bunkerOriginX(int b) {
    return 18 + b * 40;
}
static constexpr int BUNKER_Y = 49;

static bool hitBunker(int px, int py) {
    if (py < BUNKER_Y || py >= BUNKER_Y + BUNKER_H) return false;
    for (int b = 0; b < BUNKER_COUNT; b++) {
        int bx = bunkerOriginX(b);
        if (px >= bx && px < bx + BUNKER_W) {
            int col = px - bx;
            int row = py - BUNKER_Y;
            uint16_t mask = 1u << (BUNKER_W - 1 - col);
            if (bunkers[b][row] & mask) {
                // Erode 3x2 neighborhood
                for (int dr = -1; dr <= 1; dr++) {
                    int rr = row + dr;
                    if (rr < 0 || rr >= BUNKER_H) continue;
                    for (int dc = -1; dc <= 1; dc++) {
                        int cc = col + dc;
                        if (cc >= 0 && cc < BUNKER_W) {
                            bunkers[b][rr] &= ~(1u << (BUNKER_W - 1 - cc));
                        }
                    }
                }
                return true;
            }
        }
    }
    return false;
}

static void initWave() {
    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) alive[r][c] = true;
    }
    fleetX = 10.0f;
    fleetY = 10.0f + (wave - 1) * 2.0f;
    if (fleetY > 18.0f) fleetY = 18.0f;
    fleetDir = 1;
    animFrame = 0;
    pBullet.active = false;
    for (int i = 0; i < MAX_ABULLETS; i++) aBullets[i].active = false;
    lastMarchMs = millis();
    lastAlienFireMs = millis();
}

static void start() {
    score = 0;
    lives = 3;
    wave = 1;
    gameOver = false;
    playerX = 64.0f;
    initBunkers();
    initWave();
    lastMs = millis();
    sfxPlay(SFX_UI_START, 3);
}

static void update(uint32_t now) {
    float dt = (now - lastMs) * 0.001f;
    lastMs = now;
    if (dt > 0.05f) dt = 0.05f;

    if (gameOver) {
        if (btnJustPressed(B_CENTER)) {
            start();
        } else if (btnJustPressed(B_LEFT)) {
            habreReturnToMenu = true;
        }
        return;
    }

    // Player move
    if (btnHeld(B_LEFT))  playerX -= 58.0f * dt;
    if (btnHeld(B_RIGHT)) playerX += 58.0f * dt;
    if (playerX < 5.0f) playerX = 5.0f;
    if (playerX > 122.0f) playerX = 122.0f;

    // Player shoot
    if (btnJustPressed(B_CENTER) && !pBullet.active) {
        pBullet.active = true;
        pBullet.x = playerX;
        pBullet.y = 56.0f;
        sfxBeep(12, 1);
    }

    // Update player bullet
    if (pBullet.active) {
        pBullet.y -= 92.0f * dt;
        if (pBullet.y < 8.0f) {
            pBullet.active = false;
        } else if (hitBunker((int)roundf(pBullet.x), (int)roundf(pBullet.y))) {
            pBullet.active = false;
        } else {
            for (int r = 0; r < ROWS && pBullet.active; r++) {
                for (int c = 0; c < COLS && pBullet.active; c++) {
                    if (!alive[r][c]) continue;
                    float ax = fleetX + c * 12.0f;
                    float ay = fleetY + r * 8.0f;
                    if (pBullet.x >= ax - 1.0f && pBullet.x <= ax + ALIEN_W &&
                        pBullet.y >= ay && pBullet.y <= ay + ALIEN_H) {
                        alive[r][c] = false;
                        pBullet.active = false;
                        score += (ROWS - r) * 10;
                        sfxPlay(SFX_GOOD, 2);
                    }
                }
            }
        }
    }

    // Count remaining aliens
    int rem = 0;
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++)
            if (alive[r][c]) rem++;

    if (rem == 0) {
        wave++;
        initWave();
        sfxPlay(SFX_FANFARE, 3);
        return;
    }

    // March fleet
    uint32_t marchInterval = (uint32_t)(70 + rem * 18 - (wave - 1) * 20);
    if (marchInterval < 60) marchInterval = 60;
    if (now - lastMarchMs >= marchInterval) {
        lastMarchMs = now;
        animFrame ^= 1;

        float minX = 128.0f, maxX = 0.0f, maxY = 0.0f;
        for (int r = 0; r < ROWS; r++) {
            for (int c = 0; c < COLS; c++) {
                if (!alive[r][c]) continue;
                float ax = fleetX + c * 12.0f;
                float ay = fleetY + r * 8.0f;
                if (ax < minX) minX = ax;
                if (ax + ALIEN_W > maxX) maxX = ax + ALIEN_W;
                if (ay + ALIEN_H > maxY) maxY = ay + ALIEN_H;
            }
        }

        if ((fleetDir > 0 && maxX + 3.0f >= 126.0f) || (fleetDir < 0 && minX - 3.0f <= 2.0f)) {
            fleetDir = -fleetDir;
            fleetY += 3.0f;
            if (maxY + 3.0f >= 56.0f) {
                gameOver = true;
                sfxPlay(SFX_EXPLODE, 4);
                return;
            }
        } else {
            fleetX += fleetDir * 3.0f;
        }
    }

    // Alien firing
    uint32_t fireCd = (uint32_t)(900 - wave * 80);
    if (fireCd < 350) fireCd = 350;
    if (now - lastAlienFireMs >= fireCd) {
        lastAlienFireMs = now;
        int col = random(0, COLS);
        for (int r = ROWS - 1; r >= 0; r--) {
            if (alive[r][col]) {
                for (int i = 0; i < MAX_ABULLETS; i++) {
                    if (!aBullets[i].active) {
                        aBullets[i].active = true;
                        aBullets[i].x = fleetX + col * 12.0f + 4.0f;
                        aBullets[i].y = fleetY + r * 8.0f + ALIEN_H;
                        break;
                    }
                }
                break;
            }
        }
    }

    // Update alien bullets
    for (int i = 0; i < MAX_ABULLETS; i++) {
        if (!aBullets[i].active) continue;
        aBullets[i].y += 46.0f * dt;
        if (aBullets[i].y >= 64.0f) {
            aBullets[i].active = false;
            continue;
        }
        if (hitBunker((int)roundf(aBullets[i].x), (int)roundf(aBullets[i].y))) {
            aBullets[i].active = false;
            continue;
        }
        if (aBullets[i].y >= 57.0f && fabsf(aBullets[i].x - playerX) <= 4.5f) {
            aBullets[i].active = false;
            lives--;
            sfxPlay(SFX_EXPLODE, 4);
            if (lives <= 0) {
                gameOver = true;
            }
        }
    }
}

static void drawAlien(int16_t x, int16_t y, uint8_t type, uint8_t frame) {
    for (int row = 0; row < ALIEN_H; row++) {
        uint8_t half = ALIEN_HALF[type][frame][row];
        for (int bit = 0; bit < 4; bit++) {
            if (half & (1 << (3 - bit))) {
                display.drawPixel(x + bit, y + row, SH110X_WHITE);
                display.drawPixel(x + (7 - bit), y + row, SH110X_WHITE);
            }
        }
    }
}

static void render(uint32_t /*now*/) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    // HUD
    display.setCursor(0, 0);
    display.printf("%05d", score);
    display.setCursor(48, 0);
    display.printf("W%d", wave);
    display.setCursor(92, 0);
    display.printf("L:%d", lives);
    display.drawFastHLine(0, 7, 128, SH110X_WHITE);

    // Aliens
    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) {
            if (!alive[r][c]) continue;
            drawAlien((int16_t)(fleetX + c * 12.0f), (int16_t)(fleetY + r * 8.0f), r, animFrame);
        }
    }

    // Bunkers
    for (int b = 0; b < BUNKER_COUNT; b++) {
        int bx = bunkerOriginX(b);
        for (int row = 0; row < BUNKER_H; row++) {
            uint16_t bits = bunkers[b][row];
            for (int col = 0; col < BUNKER_W; col++) {
                if (bits & (1u << (BUNKER_W - 1 - col))) {
                    display.drawPixel(bx + col, BUNKER_Y + row, SH110X_WHITE);
                }
            }
        }
    }

    // Player
    if (!gameOver) {
        int16_t px = (int16_t)roundf(playerX);
        display.fillRect(px - 4, 59, 9, 3, SH110X_WHITE);
        display.drawFastVLine(px, 57, 2, SH110X_WHITE);
    }

    // Bullets
    if (pBullet.active) {
        display.drawFastVLine((int16_t)pBullet.x, (int16_t)pBullet.y, 3, SH110X_WHITE);
    }
    for (int i = 0; i < MAX_ABULLETS; i++) {
        if (aBullets[i].active) {
            display.drawFastVLine((int16_t)aBullets[i].x, (int16_t)aBullets[i].y, 3, SH110X_WHITE);
        }
    }

    if (gameOver) {
        drawHabreGameOver("GAME OVER", score);
    }

    display.display();
}

} // namespace GameSpaceInvaders


// ============================================================================
// Registration
// ============================================================================
static const GameEntry ARCADE2_GAMES[] = {
    { "ASTEROIDS",      "ARCADE", GameAsteroids::start,     GameAsteroids::update,     GameAsteroids::render },
    { "LUNAR LANDER",   "ARCADE", GameLunarLander::start,   GameLunarLander::update,   GameLunarLander::render },
    { "TRON CYCLES",    "ARCADE", GameTronCycles::start,    GameTronCycles::update,    GameTronCycles::render },
    { "SPACE INVADERS", "ARCADE", GameSpaceInvaders::start, GameSpaceInvaders::update, GameSpaceInvaders::render },
};

void registerArcade2Games(const GameEntry*& list, size_t& count) {
    list = ARCADE2_GAMES;
    count = sizeof(ARCADE2_GAMES) / sizeof(ARCADE2_GAMES[0]);
}
