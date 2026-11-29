#include "habre_engine.h"
#include "habre_games.h"
#include <stdlib.h>

// ============================================================================
// 1. MISSILE COMMAND
// ============================================================================
namespace GameMissileCmd {

constexpr uint8_t NUM_CITIES = 4;
constexpr uint8_t MAX_INTERCEPTORS = 6;
constexpr uint8_t MAX_ENEMIES = 12;
constexpr uint8_t MAX_BLASTS = 14;
constexpr int16_t BATTERY_X = 64;
constexpr int16_t BATTERY_Y = 58;
constexpr int16_t GROUND_Y = 61;

static const int16_t CITY_X[NUM_CITIES] = {15, 35, 93, 113};

enum State : uint8_t {
    PLAYING,
    WAVE_CLEAR,
    GAME_OVER
};

struct Interceptor {
    bool active;
    float x, y;
    float vx, vy;
    int16_t tx, ty;
};

struct EnemyMissile {
    bool active;
    int16_t sx, sy;
    float x, y;
    float vx, vy;
    int8_t targetCity;
};

struct Blast {
    bool active;
    int16_t x, y;
    uint32_t startMs;
    uint16_t durationMs;
    int16_t maxRadius;
};

static State state = PLAYING;
static float crossX = 64.0f;
static float crossY = 30.0f;
static bool cityAlive[NUM_CITIES];
static Interceptor interceptors[MAX_INTERCEPTORS];
static EnemyMissile enemies[MAX_ENEMIES];
static Blast blasts[MAX_BLASTS];

static uint16_t score = 0;
static uint8_t wave = 1;
static uint8_t ammo = 14;
static uint8_t enemiesToSpawn = 0;
static uint32_t lastUpdateMs = 0;
static uint32_t lastSpawnMs = 0;
static uint32_t stateTimerMs = 0;

static void spawnBlast(int16_t x, int16_t y, int16_t maxR, uint16_t durMs, uint32_t now) {
    for (uint8_t i = 0; i < MAX_BLASTS; i++) {
        if (!blasts[i].active) {
            blasts[i].active = true;
            blasts[i].x = x;
            blasts[i].y = y;
            blasts[i].startMs = now;
            blasts[i].durationMs = durMs;
            blasts[i].maxRadius = maxR;
            return;
        }
    }
}

static uint8_t countAliveCities() {
    uint8_t c = 0;
    for (uint8_t i = 0; i < NUM_CITIES; i++) {
        if (cityAlive[i]) c++;
    }
    return c;
}

static void startWave(uint8_t w, uint32_t now) {
    wave = w;
    ammo = 12 + w * 2;
    if (ammo > 30) ammo = 30;
    enemiesToSpawn = 6 + w * 2;
    if (enemiesToSpawn > 24) enemiesToSpawn = 24;

    for (uint8_t i = 0; i < MAX_INTERCEPTORS; i++) interceptors[i].active = false;
    for (uint8_t i = 0; i < MAX_ENEMIES; i++) enemies[i].active = false;
    for (uint8_t i = 0; i < MAX_BLASTS; i++) blasts[i].active = false;

    lastSpawnMs = now;
    state = PLAYING;
}

static void spawnEnemy() {
    if (enemiesToSpawn == 0) return;

    uint8_t aliveIdx[NUM_CITIES];
    uint8_t aliveCount = 0;
    for (uint8_t i = 0; i < NUM_CITIES; i++) {
        if (cityAlive[i]) aliveIdx[aliveCount++] = i;
    }
    if (aliveCount == 0) return;

    for (uint8_t i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].active) {
            int8_t cIdx = static_cast<int8_t>(aliveIdx[random(aliveCount)]);
            int16_t sx = static_cast<int16_t>(random(6, OLED_WIDTH - 6));
            int16_t sy = 9;
            int16_t tx = CITY_X[cIdx];
            int16_t ty = GROUND_Y - 2;

            float dx = static_cast<float>(tx - sx);
            float dy = static_cast<float>(ty - sy);
            float dist = sqrtf(dx * dx + dy * dy);
            float speed = 13.0f + static_cast<float>(wave) * 2.5f;
            if (speed > 34.0f) speed = 34.0f;

            enemies[i].active = true;
            enemies[i].sx = sx;
            enemies[i].sy = sy;
            enemies[i].x = static_cast<float>(sx);
            enemies[i].y = static_cast<float>(sy);
            enemies[i].vx = (dx / dist) * speed;
            enemies[i].vy = (dy / dist) * speed;
            enemies[i].targetCity = cIdx;
            enemiesToSpawn--;
            return;
        }
    }
}

void start() {
    score = 0;
    crossX = 64.0f;
    crossY = 30.0f;
    for (uint8_t i = 0; i < NUM_CITIES; i++) cityAlive[i] = true;
    uint32_t now = millis();
    lastUpdateMs = now;
    startWave(1, now);
    sfxPlay(SFX_UI_START, 3);
}

void update(uint32_t now) {
    float dt = static_cast<float>(now - lastUpdateMs) / 1000.0f;
    if (dt > 0.1f) dt = 0.1f;
    lastUpdateMs = now;

    if (state == GAME_OVER) {
        if (btnJustPressed(B_CENTER)) {
            start();
        } else if (btnJustPressed(B_LEFT)) {
            habreReturnToMenu = true;
        }
        return;
    }

    if (state == WAVE_CLEAR) {
        if (now - stateTimerMs >= 1500) {
            startWave(wave + 1, now);
        }
        return;
    }

    // Crosshair movement
    constexpr float CROSS_SPEED = 78.0f;
    if (btnHeld(B_LEFT))  crossX -= CROSS_SPEED * dt;
    if (btnHeld(B_RIGHT)) crossX += CROSS_SPEED * dt;
    if (btnHeld(B_UP))    crossY -= CROSS_SPEED * dt;
    if (btnHeld(B_DOWN))  crossY += CROSS_SPEED * dt;
    if (crossX < 4.0f) crossX = 4.0f;
    if (crossX > OLED_WIDTH - 5.0f) crossX = OLED_WIDTH - 5.0f;
    if (crossY < 11.0f) crossY = 11.0f;
    if (crossY > BATTERY_Y - 6.0f) crossY = BATTERY_Y - 6.0f;

    // Fire interceptor
    if (btnJustPressed(B_CENTER) && ammo > 0) {
        for (uint8_t i = 0; i < MAX_INTERCEPTORS; i++) {
            if (!interceptors[i].active) {
                int16_t tx = static_cast<int16_t>(crossX + 0.5f);
                int16_t ty = static_cast<int16_t>(crossY + 0.5f);
                float dx = static_cast<float>(tx - BATTERY_X);
                float dy = static_cast<float>(ty - BATTERY_Y);
                float dist = sqrtf(dx * dx + dy * dy);
                if (dist < 1.0f) dist = 1.0f;
                constexpr float INT_SPEED = 135.0f;

                interceptors[i].active = true;
                interceptors[i].x = static_cast<float>(BATTERY_X);
                interceptors[i].y = static_cast<float>(BATTERY_Y);
                interceptors[i].vx = (dx / dist) * INT_SPEED;
                interceptors[i].vy = (dy / dist) * INT_SPEED;
                interceptors[i].tx = tx;
                interceptors[i].ty = ty;
                ammo--;
                sfxBeep(18, 2);
                break;
            }
        }
    }

    // Spawn incoming warheads
    uint32_t spawnInterval = (wave < 7) ? (1250 - wave * 120) : 450;
    if (enemiesToSpawn > 0 && now - lastSpawnMs >= spawnInterval) {
        lastSpawnMs = now;
        spawnEnemy();
    }

    // Update interceptors
    for (uint8_t i = 0; i < MAX_INTERCEPTORS; i++) {
        if (!interceptors[i].active) continue;
        float prevDx = static_cast<float>(interceptors[i].tx) - interceptors[i].x;
        float prevDy = static_cast<float>(interceptors[i].ty) - interceptors[i].y;
        interceptors[i].x += interceptors[i].vx * dt;
        interceptors[i].y += interceptors[i].vy * dt;
        float newDx = static_cast<float>(interceptors[i].tx) - interceptors[i].x;
        float newDy = static_cast<float>(interceptors[i].ty) - interceptors[i].y;

        if ((prevDx * newDx + prevDy * newDy) <= 0.0f ||
            (newDx * newDx + newDy * newDy) < 9.0f) {
            interceptors[i].active = false;
            spawnBlast(interceptors[i].tx, interceptors[i].ty, 13, 680, now);
            sfxBeep(30, 2);
        }
    }

    // Update blasts and check collisions with incoming warheads
    for (uint8_t b = 0; b < MAX_BLASTS; b++) {
        if (!blasts[b].active) continue;
        uint32_t elapsed = now - blasts[b].startMs;
        if (elapsed >= blasts[b].durationMs) {
            blasts[b].active = false;
            continue;
        }
        float half = static_cast<float>(blasts[b].durationMs) * 0.5f;
        float frac = (elapsed < half)
            ? (static_cast<float>(elapsed) / half)
            : (1.0f - static_cast<float>(elapsed - half) / half);
        int16_t r = static_cast<int16_t>(frac * blasts[b].maxRadius) + 1;
        int32_t r2 = static_cast<int32_t>(r + 1) * (r + 1);

        for (uint8_t e = 0; e < MAX_ENEMIES; e++) {
            if (!enemies[e].active) continue;
            int32_t dx = static_cast<int32_t>(enemies[e].x) - blasts[b].x;
            int32_t dy = static_cast<int32_t>(enemies[e].y) - blasts[b].y;
            if (dx * dx + dy * dy <= r2) {
                enemies[e].active = false;
                score += 25 * wave;
                spawnBlast(static_cast<int16_t>(enemies[e].x),
                           static_cast<int16_t>(enemies[e].y), 9, 450, now);
                sfxPlay(SFX_GOOD, 3);
            }
        }
    }

    // Update enemy warheads
    uint8_t activeEnemies = 0;
    for (uint8_t e = 0; e < MAX_ENEMIES; e++) {
        if (!enemies[e].active) continue;
        activeEnemies++;
        enemies[e].x += enemies[e].vx * dt;
        enemies[e].y += enemies[e].vy * dt;

        if (enemies[e].y >= GROUND_Y - 2) {
            enemies[e].active = false;
            activeEnemies--;
            int8_t cIdx = enemies[e].targetCity;
            if (cIdx >= 0 && cIdx < NUM_CITIES && cityAlive[cIdx]) {
                cityAlive[cIdx] = false;
            }
            spawnBlast(static_cast<int16_t>(enemies[e].x), GROUND_Y - 3, 11, 550, now);
            sfxPlay(SFX_EXPLODE, 4);
        }
    }

    if (countAliveCities() == 0) {
        state = GAME_OVER;
        sfxPlay(SFX_EXPLODE, 5);
        return;
    }

    if (enemiesToSpawn == 0 && activeEnemies == 0) {
        score += countAliveCities() * 50 + ammo * 5;
        state = WAVE_CLEAR;
        stateTimerMs = now;
        sfxPlay(SFX_FANFARE, 4);
    }
}

void render(uint32_t now) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    // HUD
    display.setCursor(1, 0);
    display.printf("S:%u", score);
    display.setCursor(52, 0);
    display.printf("W:%u", wave);
    display.setCursor(90, 0);
    display.printf("A:%u", ammo);
    display.drawFastHLine(0, 8, OLED_WIDTH, SH110X_WHITE);

    // Ground
    display.drawFastHLine(0, GROUND_Y, OLED_WIDTH, SH110X_WHITE);

    // Center battery
    display.fillTriangle(BATTERY_X - 5, GROUND_Y, BATTERY_X, BATTERY_Y - 2, BATTERY_X + 5, GROUND_Y, SH110X_WHITE);

    // 4 Triangle city bases
    for (uint8_t i = 0; i < NUM_CITIES; i++) {
        int16_t cx = CITY_X[i];
        if (cityAlive[i]) {
            display.fillTriangle(cx - 7, GROUND_Y, cx - 2, GROUND_Y - 7, cx + 2, GROUND_Y, SH110X_WHITE);
            display.fillTriangle(cx - 1, GROUND_Y, cx + 3, GROUND_Y - 5, cx + 7, GROUND_Y, SH110X_WHITE);
        } else {
            display.drawLine(cx - 5, GROUND_Y - 2, cx + 5, GROUND_Y - 1, SH110X_WHITE);
        }
    }

    // Enemy warhead trails
    for (uint8_t e = 0; e < MAX_ENEMIES; e++) {
        if (!enemies[e].active) continue;
        int16_t ex = static_cast<int16_t>(enemies[e].x);
        int16_t ey = static_cast<int16_t>(enemies[e].y);
        display.drawLine(enemies[e].sx, enemies[e].sy, ex, ey, SH110X_WHITE);
        display.fillRect(ex - 1, ey - 1, 2, 2, SH110X_WHITE);
    }

    // Interceptors
    for (uint8_t i = 0; i < MAX_INTERCEPTORS; i++) {
        if (!interceptors[i].active) continue;
        int16_t ix = static_cast<int16_t>(interceptors[i].x);
        int16_t iy = static_cast<int16_t>(interceptors[i].y);
        display.drawLine(BATTERY_X, BATTERY_Y, ix, iy, SH110X_WHITE);
        display.drawPixel(interceptors[i].tx, interceptors[i].ty, SH110X_WHITE);
    }

    // Expanding blast rings
    for (uint8_t b = 0; b < MAX_BLASTS; b++) {
        if (!blasts[b].active) continue;
        uint32_t elapsed = now - blasts[b].startMs;
        float half = static_cast<float>(blasts[b].durationMs) * 0.5f;
        float frac = (elapsed < half)
            ? (static_cast<float>(elapsed) / half)
            : (1.0f - static_cast<float>(elapsed - half) / half);
        int16_t r = static_cast<int16_t>(frac * blasts[b].maxRadius) + 1;
        display.drawCircle(blasts[b].x, blasts[b].y, r, SH110X_WHITE);
        if (r > 4) {
            display.drawCircle(blasts[b].x, blasts[b].y, r - 3, SH110X_WHITE);
        }
    }

    // Crosshair
    if (state == PLAYING) {
        int16_t cx = static_cast<int16_t>(crossX + 0.5f);
        int16_t cy = static_cast<int16_t>(crossY + 0.5f);
        display.drawFastHLine(cx - 4, cy, 3, SH110X_WHITE);
        display.drawFastHLine(cx + 2, cy, 3, SH110X_WHITE);
        display.drawFastVLine(cx, cy - 4, 3, SH110X_WHITE);
        display.drawFastVLine(cx, cy + 2, 3, SH110X_WHITE);
    }

    if (state == WAVE_CLEAR) {
        display.fillRect(24, 22, 80, 18, SH110X_BLACK);
        display.drawRect(24, 22, 80, 18, SH110X_WHITE);
        display.setCursor(32, 27);
        display.printf("WAVE %u CLR!", wave);
    } else if (state == GAME_OVER) {
        drawHabreGameOver("GAME OVER", score);
    }

    display.display();
}

} // namespace GameMissileCmd

// ============================================================================
// 2. DIAMOND RUSH / BOULDER DASH
// ============================================================================
namespace GameDiamondRush {

constexpr int8_t GRID_W = 21;
constexpr int8_t GRID_H = 11;
constexpr int8_t TILE = 5;
constexpr int8_t OX = 11;
constexpr int8_t OY = 9;

enum Tile : uint8_t {
    T_EMPTY = 0,
    T_DIRT,
    T_WALL,
    T_BOULDER,
    T_DIAMOND,
    T_KEY,
    T_GATE,
    T_SWITCH,
    T_TRAP,
    T_EXIT
};

enum State : uint8_t {
    PLAYING,
    LEVEL_CLEAR,
    GAME_OVER
};

struct Snake {
    int8_t x, y, dx, dy;
    bool alive;
};

static constexpr uint8_t NUM_CHAMBERS = 4;
static const char* CHAMBERS[NUM_CHAMBERS][GRID_H] = {
    { // Chamber 1: Angkor Leaves & Boulders
        "#####################",
        "#P..B.D.#...#D..B..D#",
        "#...#...#.#.#...#...#",
        "###.###.#.#.###.###.#",
        "#D..B...#K#...B....D#",
        "#.#####.###.#####.###",
        "#.....#..G..#.....#.#",
        "#.###.#.###.#.###.#.#",
        "#D..#...M...#...B..D#",
        "#...#.......#......E#",
        "#####################"
    },
    { // Chamber 2: Switch & Fire Traps
        "#####################",
        "#P..#D..B...#..D..K.#",
        "#.#.#.###.#.#.###.#.#",
        "#.#...^...#...^...#.#",
        "#.#####.###.#####.#.#",
        "#D..B...S.#...G...D.#",
        "###.###.###.###.###.#",
        "#...M...#...B...M...#",
        "#.#####.#.#####.###.#",
        "#D......#......D...E#",
        "#####################"
    },
    { // Chamber 3: Twin Gates & Boulder Crush
        "#####################",
        "#P.B..D.#K..#D..B..D#",
        "#..##.#.#.#.#.#.##..#",
        "#..D..#...^...#..D..#",
        "#.#####.##G##.#####.#",
        "#...M.....#.....M...#",
        "#.###.###.#.###.###.#",
        "#D..B...S.#...B....D#",
        "#.#.###.#.#.###.###.#",
        "#.#.....#...D......E#",
        "#####################"
    },
    { // Chamber 4: Temple Sanctum
        "#####################",
        "#P..B.D..^..D.B....K#",
        "#.###.#######.###.#.#",
        "#D..#...M...#...#D#.#",
        "#.#.###.#.###.#.#.#.#",
        "#.#...B.#.S...#G#...#",
        "#.#####.#.#####.###.#",
        "#...^...#...M.....D.#",
        "#.###.#####.###.###.#",
        "#D........#........E#",
        "#####################"
    }
};

static uint8_t grid[GRID_H][GRID_W];
static bool falling[GRID_H][GRID_W];
static Snake snakes[4];
static uint8_t numSnakes = 0;
static int8_t playerX = 1;
static int8_t playerY = 1;
static bool facingLeft = false;
static int8_t exitX = GRID_W - 2;
static int8_t exitY = GRID_H - 2;
static bool exitOpen = false;
static bool trapActive = false;
static uint8_t keysHeld = 0;
static uint8_t diamondsLeft = 0;
static uint8_t level = 1;
static uint16_t score = 0;
static State state = PLAYING;
static uint32_t lastMoveMs = 0;
static uint32_t lastPhysicsMs = 0;
static uint32_t lastTrapMs = 0;

static void generateLevel(uint8_t lvl) {
    uint8_t ch = (lvl - 1) % NUM_CHAMBERS;
    diamondsLeft = 0;
    numSnakes = 0;
    keysHeld = 0;
    exitOpen = false;
    trapActive = false;

    for (int8_t y = 0; y < GRID_H; y++) {
        for (int8_t x = 0; x < GRID_W; x++) {
            falling[y][x] = false;
            char c = CHAMBERS[ch][y][x];
            switch (c) {
                case '#': grid[y][x] = T_WALL; break;
                case '.': grid[y][x] = T_DIRT; break;
                case 'B': grid[y][x] = T_BOULDER; break;
                case 'D': grid[y][x] = T_DIAMOND; diamondsLeft++; break;
                case 'K': grid[y][x] = T_KEY; break;
                case 'G': grid[y][x] = T_GATE; break;
                case 'S': grid[y][x] = T_SWITCH; break;
                case '^': grid[y][x] = T_TRAP; break;
                case 'E': grid[y][x] = T_EXIT; exitX = x; exitY = y; break;
                case 'P': grid[y][x] = T_EMPTY; playerX = x; playerY = y; break;
                case 'M':
                    grid[y][x] = T_EMPTY;
                    if (numSnakes < 4) snakes[numSnakes++] = {x, y, 1, 0, true};
                    break;
                default: grid[y][x] = T_EMPTY; break;
            }
        }
    }
    facingLeft = false;
    state = PLAYING;
}

void start() {
    level = 1;
    score = 0;
    uint32_t now = millis();
    lastMoveMs = now;
    lastPhysicsMs = now;
    lastTrapMs = now;
    generateLevel(level);
    sfxPlay(SFX_UI_START, 3);
}

static void openAllGates() {
    for (int8_t y = 0; y < GRID_H; y++) {
        for (int8_t x = 0; x < GRID_W; x++) {
            if (grid[y][x] == T_GATE) grid[y][x] = T_EMPTY;
        }
    }
}

static bool isFreeForBoulder(int8_t x, int8_t y) {
    if (x <= 0 || x >= GRID_W - 1 || y <= 0 || y >= GRID_H - 1) return false;
    if (x == playerX && y == playerY) return false;
    return grid[y][x] == T_EMPTY;
}

static void stepPhysics() {
    // Move boulders
    for (int8_t y = GRID_H - 2; y >= 1; y--) {
        for (int8_t x = 1; x < GRID_W - 1; x++) {
            if (grid[y][x] != T_BOULDER) continue;

            if (falling[y][x] && x == playerX && (y + 1) == playerY) {
                grid[y][x] = T_EMPTY;
                grid[y + 1][x] = T_BOULDER;
                falling[y][x] = false;
                state = GAME_OVER;
                sfxPlay(SFX_EXPLODE, 5);
                return;
            }

            // Crush snake if falling onto it
            if (falling[y][x]) {
                for (uint8_t s = 0; s < numSnakes; s++) {
                    if (snakes[s].alive && snakes[s].x == x && snakes[s].y == y + 1) {
                        snakes[s].alive = false;
                        score += 100;
                        sfxPlay(SFX_GOOD, 3);
                    }
                }
            }

            if (isFreeForBoulder(x, y + 1)) {
                grid[y][x] = T_EMPTY;
                grid[y + 1][x] = T_BOULDER;
                falling[y][x] = false;
                falling[y + 1][x] = true;
            } else if (grid[y + 1][x] == T_BOULDER || grid[y + 1][x] == T_WALL) {
                if (isFreeForBoulder(x - 1, y) && isFreeForBoulder(x - 1, y + 1)) {
                    grid[y][x] = T_EMPTY;
                    grid[y][x - 1] = T_BOULDER;
                    falling[y][x] = false;
                    falling[y][x - 1] = true;
                } else if (isFreeForBoulder(x + 1, y) && isFreeForBoulder(x + 1, y + 1)) {
                    grid[y][x] = T_EMPTY;
                    grid[y][x + 1] = T_BOULDER;
                    falling[y][x] = false;
                    falling[y][x + 1] = true;
                } else {
                    falling[y][x] = false;
                }
            } else {
                falling[y][x] = false;
            }
        }
    }

    // Move temple snakes
    for (uint8_t s = 0; s < numSnakes; s++) {
        if (!snakes[s].alive) continue;
        int8_t nx = snakes[s].x + snakes[s].dx;
        int8_t ny = snakes[s].y + snakes[s].dy;
        if (nx > 0 && nx < GRID_W - 1 && grid[ny][nx] == T_EMPTY) {
            snakes[s].x = nx;
            snakes[s].y = ny;
        } else {
            snakes[s].dx = -snakes[s].dx;
            snakes[s].dy = -snakes[s].dy;
        }
        if (snakes[s].x == playerX && snakes[s].y == playerY) {
            state = GAME_OVER;
            sfxPlay(SFX_EXPLODE, 5);
            return;
        }
    }
}

void update(uint32_t now) {
    if (state == GAME_OVER) {
        if (btnJustPressed(B_CENTER)) {
            generateLevel(level);
            sfxPlay(SFX_UI_START, 3);
        } else if (btnJustPressed(B_LEFT)) {
            habreReturnToMenu = true;
        }
        return;
    }

    if (state == LEVEL_CLEAR) {
        if (btnJustPressed(B_CENTER)) {
            level++;
            generateLevel(level);
            sfxPlay(SFX_UI_START, 3);
        } else if (btnJustPressed(B_LEFT)) {
            habreReturnToMenu = true;
        }
        return;
    }

    if (btnJustPressed(B_CENTER)) {
        generateLevel(level);
        sfxPlay(SFX_UI_CLICK, 2);
        return;
    }

    if (now - lastTrapMs >= 1300) {
        lastTrapMs = now;
        trapActive = !trapActive;
        if (trapActive && grid[playerY][playerX] == T_TRAP) {
            state = GAME_OVER;
            sfxPlay(SFX_EXPLODE, 5);
            return;
        }
    }

    int8_t dx = 0, dy = 0;
    bool allowRepeat = (now - lastMoveMs) >= 135;
    if (btnJustPressed(B_LEFT)  || (allowRepeat && btnHeld(B_LEFT)))  { dx = -1; facingLeft = true; }
    else if (btnJustPressed(B_RIGHT) || (allowRepeat && btnHeld(B_RIGHT))) { dx = 1; facingLeft = false; }
    else if (btnJustPressed(B_UP)    || (allowRepeat && btnHeld(B_UP)))    dy = -1;
    else if (btnJustPressed(B_DOWN)  || (allowRepeat && btnHeld(B_DOWN)))  dy = 1;

    if (dx != 0 || dy != 0) {
        lastMoveMs = now;
        int8_t nx = playerX + dx;
        int8_t ny = playerY + dy;
        if (nx > 0 && nx < GRID_W - 1 && ny > 0 && ny < GRID_H - 1) {
            uint8_t target = grid[ny][nx];
            if (target == T_EMPTY || target == T_DIRT || target == T_SWITCH || target == T_TRAP || target == T_EXIT) {
                if (target == T_DIRT) grid[ny][nx] = T_EMPTY;
                if (target == T_SWITCH) {
                    grid[ny][nx] = T_EMPTY;
                    openAllGates();
                    sfxPlay(SFX_GOOD, 3);
                }
                playerX = nx;
                playerY = ny;
                if (target == T_TRAP && trapActive) {
                    state = GAME_OVER;
                    sfxPlay(SFX_EXPLODE, 5);
                    return;
                }
                sfxBeep(10, 1);
            } else if (target == T_KEY) {
                grid[ny][nx] = T_EMPTY;
                keysHeld++;
                score += 40;
                playerX = nx;
                playerY = ny;
                sfxPlay(SFX_GOOD, 3);
            } else if (target == T_GATE && keysHeld > 0) {
                keysHeld--;
                grid[ny][nx] = T_EMPTY;
                playerX = nx;
                playerY = ny;
                sfxPlay(SFX_GOOD, 3);
            } else if (target == T_DIAMOND) {
                grid[ny][nx] = T_EMPTY;
                playerX = nx;
                playerY = ny;
                if (diamondsLeft > 0) diamondsLeft--;
                score += 50;
                if (diamondsLeft == 0 && !exitOpen) {
                    exitOpen = true;
                    sfxPlay(SFX_FANFARE, 4);
                } else {
                    sfxPlay(SFX_GOOD, 2);
                }
            } else if (target == T_BOULDER && dy == 0 && !falling[ny][nx]) {
                int8_t bx = nx + dx;
                if (bx > 0 && bx < GRID_W - 1 && (grid[ny][bx] == T_EMPTY || grid[ny][bx] == T_SWITCH)) {
                    if (grid[ny][bx] == T_SWITCH) openAllGates();
                    grid[ny][bx] = T_BOULDER;
                    grid[ny][nx] = T_EMPTY;
                    playerX = nx;
                    playerY = ny;
                    sfxBeep(15, 1);
                }
            }

            for (uint8_t s = 0; s < numSnakes; s++) {
                if (snakes[s].alive && snakes[s].x == playerX && snakes[s].y == playerY) {
                    state = GAME_OVER;
                    sfxPlay(SFX_EXPLODE, 5);
                    return;
                }
            }

            if (exitOpen && playerX == exitX && playerY == exitY) {
                score += 200;
                state = LEVEL_CLEAR;
                sfxPlay(SFX_FANFARE, 5);
                return;
            }
        }
    }

    if (now - lastPhysicsMs >= 200) {
        lastPhysicsMs = now;
        stepPhysics();
    }
}

void render(uint32_t now) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    display.setCursor(1, 0);
    display.printf("CH:%u D:%u K:%u", level, diamondsLeft, keysHeld);
    display.setCursor(86, 0);
    display.printf("S:%u", score);

    display.drawRect(OX - 1, OY - 1, GRID_W * TILE + 2, GRID_H * TILE + 2, SH110X_WHITE);

    for (int8_t y = 0; y < GRID_H; y++) {
        for (int8_t x = 0; x < GRID_W; x++) {
            int16_t px = OX + x * TILE;
            int16_t py = OY + y * TILE;
            uint8_t t = grid[y][x];

            if (t == T_WALL) {
                display.fillRect(px, py, TILE, TILE, SH110X_WHITE);
            } else if (t == T_DIRT) {
                for (int8_t dy = 0; dy < TILE; dy++) {
                    for (int8_t dx = 0; dx < TILE; dx++) {
                        if (((px + dx + py + dy) & 1) == 0) display.drawPixel(px + dx, py + dy, SH110X_WHITE);
                    }
                }
            } else if (t == T_BOULDER) {
                display.drawCircle(px + 2, py + 2, 2, SH110X_WHITE);
                display.drawPixel(px + 2, py + 2, SH110X_WHITE);
            } else if (t == T_DIAMOND) {
                display.drawLine(px + 2, py, px + 4, py + 2, SH110X_WHITE);
                display.drawLine(px + 4, py + 2, px + 2, py + 4, SH110X_WHITE);
                display.drawLine(px + 2, py + 4, px, py + 2, SH110X_WHITE);
                display.drawLine(px, py + 2, px + 2, py, SH110X_WHITE);
            } else if (t == T_KEY) {
                display.drawCircle(px + 1, py + 2, 1, SH110X_WHITE);
                display.drawFastHLine(px + 2, py + 2, 3, SH110X_WHITE);
                display.drawPixel(px + 4, py + 3, SH110X_WHITE);
            } else if (t == T_GATE) {
                display.drawRect(px, py, TILE, TILE, SH110X_WHITE);
                display.drawFastVLine(px + 2, py, TILE, SH110X_WHITE);
            } else if (t == T_SWITCH) {
                display.drawFastHLine(px + 1, py + 3, 3, SH110X_WHITE);
                display.drawPixel(px + 2, py + 2, SH110X_WHITE);
            } else if (t == T_TRAP) {
                if (trapActive) {
                    display.drawLine(px, py + 4, px + 2, py, SH110X_WHITE);
                    display.drawLine(px + 2, py, px + 4, py + 4, SH110X_WHITE);
                } else {
                    display.drawFastHLine(px + 1, py + 4, 3, SH110X_WHITE);
                }
            } else if (t == T_EXIT) {
                if (exitOpen && ((now / 220) & 1) == 0) {
                    display.fillRect(px, py, TILE, TILE, SH110X_WHITE);
                } else {
                    display.drawRect(px, py, TILE, TILE, SH110X_WHITE);
                }
            }
        }
    }

    // Temple snakes
    for (uint8_t s = 0; s < numSnakes; s++) {
        if (!snakes[s].alive) continue;
        int16_t sx = OX + snakes[s].x * TILE;
        int16_t sy = OY + snakes[s].y * TILE;
        display.drawFastHLine(sx, sy + 2, 4, SH110X_WHITE);
        display.drawPixel(sx + 1, sy + 1, SH110X_WHITE);
        display.drawPixel(sx + 3, sy + 3, SH110X_WHITE);
    }

    // Habre Red Panda Explorer
    drawMiniHabre(OX + playerX * TILE + 2, OY + playerY * TILE + 2, facingLeft);

    if (state == GAME_OVER || state == LEVEL_CLEAR) {
        drawHabreGameOver(state == LEVEL_CLEAR ? "CHAMBER CLR" : "TRAPPED!", score);
    }

    display.display();
}

} // namespace GameDiamondRush

// ============================================================================
// 3. BOMBERMAN
// ============================================================================
namespace GameBomberman {

constexpr int8_t GRID_W = 15;
constexpr int8_t GRID_H = 9;
constexpr int8_t TILE = 6;
constexpr int8_t OX = 19;
constexpr int8_t OY = 9;
constexpr uint8_t MAX_BOMBS = 2;
constexpr uint8_t NUM_ENEMIES = 3;
constexpr uint8_t MAX_BLASTS = 24;

enum Tile : uint8_t {
    T_EMPTY = 0,
    T_WALL = 1,
    T_SOFT = 2
};

enum State : uint8_t {
    PLAYING,
    LEVEL_CLEAR,
    GAME_OVER
};

struct Bomb {
    bool active;
    int8_t x, y;
    uint32_t plantedMs;
};

struct BlastCell {
    bool active;
    int8_t x, y;
    uint32_t startMs;
};

struct Enemy {
    bool alive;
    int8_t x, y;
    int8_t dx, dy;
};

static uint8_t grid[GRID_H][GRID_W];
static Bomb bombs[MAX_BOMBS];
static BlastCell blasts[MAX_BLASTS];
static Enemy enemies[NUM_ENEMIES];

static int8_t playerX = 1;
static int8_t playerY = 1;
static uint8_t level = 1;
static uint16_t score = 0;
static State state = PLAYING;
static uint32_t lastMoveMs = 0;
static uint32_t lastEnemyMs = 0;

static bool hasBombAt(int8_t x, int8_t y) {
    for (uint8_t i = 0; i < MAX_BOMBS; i++) {
        if (bombs[i].active && bombs[i].x == x && bombs[i].y == y) return true;
    }
    return false;
}

static void addBlastCell(int8_t x, int8_t y, uint32_t now) {
    for (uint8_t i = 0; i < MAX_BLASTS; i++) {
        if (!blasts[i].active) {
            blasts[i].active = true;
            blasts[i].x = x;
            blasts[i].y = y;
            blasts[i].startMs = now;
            return;
        }
    }
}

static void generateLevel(uint8_t lvl) {
    srand(static_cast<unsigned int>(lvl) * 37U + 7U);

    for (int8_t y = 0; y < GRID_H; y++) {
        for (int8_t x = 0; x < GRID_W; x++) {
            if (x == 0 || x == GRID_W - 1 || y == 0 || y == GRID_H - 1 ||
                ((x % 2 == 0) && (y % 2 == 0))) {
                grid[y][x] = T_WALL;
            } else {
                grid[y][x] = ((rand() % 100) < 42) ? T_SOFT : T_EMPTY;
            }
        }
    }

    // Clear spawn corner
    playerX = 1;
    playerY = 1;
    grid[1][1] = T_EMPTY;
    grid[1][2] = T_EMPTY;
    grid[2][1] = T_EMPTY;

    // Place 3 patrolling enemies
    const int8_t spawnX[NUM_ENEMIES] = {GRID_W - 2, 1, GRID_W - 2};
    const int8_t spawnY[NUM_ENEMIES] = {1, GRID_H - 2, GRID_H - 2};
    const int8_t initDx[NUM_ENEMIES] = {0, 1, -1};
    const int8_t initDy[NUM_ENEMIES] = {1, 0, 0};

    for (uint8_t i = 0; i < NUM_ENEMIES; i++) {
        enemies[i].alive = true;
        enemies[i].x = spawnX[i];
        enemies[i].y = spawnY[i];
        enemies[i].dx = initDx[i];
        enemies[i].dy = initDy[i];
        grid[enemies[i].y][enemies[i].x] = T_EMPTY;
        if (enemies[i].x > 1 && grid[enemies[i].y][enemies[i].x - 1] == T_SOFT) {
            grid[enemies[i].y][enemies[i].x - 1] = T_EMPTY;
        }
        if (enemies[i].y > 1 && grid[enemies[i].y - 1][enemies[i].x] == T_SOFT) {
            grid[enemies[i].y - 1][enemies[i].x] = T_EMPTY;
        }
    }

    for (uint8_t i = 0; i < MAX_BOMBS; i++) bombs[i].active = false;
    for (uint8_t i = 0; i < MAX_BLASTS; i++) blasts[i].active = false;
    state = PLAYING;
}

static void detonateBomb(uint8_t idx, uint32_t now) {
    bombs[idx].active = false;
    int8_t bx = bombs[idx].x;
    int8_t by = bombs[idx].y;
    sfxPlay(SFX_EXPLODE, 3);

    const int8_t dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    int8_t range = 2;

    auto hitCell = [&](int8_t cx, int8_t cy) {
        addBlastCell(cx, cy, now);
        if (cx == playerX && cy == playerY) {
            state = GAME_OVER;
        }
        for (uint8_t e = 0; e < NUM_ENEMIES; e++) {
            if (enemies[e].alive && enemies[e].x == cx && enemies[e].y == cy) {
                enemies[e].alive = false;
                score += 100;
                sfxPlay(SFX_GOOD, 3);
            }
        }
        for (uint8_t b = 0; b < MAX_BOMBS; b++) {
            if (bombs[b].active && bombs[b].x == cx && bombs[b].y == cy) {
                detonateBomb(b, now);
            }
        }
    };

    hitCell(bx, by);
    for (uint8_t d = 0; d < 4; d++) {
        for (int8_t step = 1; step <= range; step++) {
            int8_t nx = bx + dirs[d][0] * step;
            int8_t ny = by + dirs[d][1] * step;
            if (nx < 0 || nx >= GRID_W || ny < 0 || ny >= GRID_H) break;
            if (grid[ny][nx] == T_WALL) break;
            if (grid[ny][nx] == T_SOFT) {
                grid[ny][nx] = T_EMPTY;
                score += 10;
                hitCell(nx, ny);
                break;
            }
            hitCell(nx, ny);
        }
    }
}

void start() {
    level = 1;
    score = 0;
    uint32_t now = millis();
    lastMoveMs = now;
    lastEnemyMs = now;
    generateLevel(level);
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

    if (state == LEVEL_CLEAR) {
        if (btnJustPressed(B_CENTER)) {
            level++;
            generateLevel(level);
            sfxPlay(SFX_UI_START, 3);
        } else if (btnJustPressed(B_LEFT)) {
            habreReturnToMenu = true;
        }
        return;
    }

    // Expire old blasts
    for (uint8_t i = 0; i < MAX_BLASTS; i++) {
        if (blasts[i].active && (now - blasts[i].startMs) >= 350) {
            blasts[i].active = false;
        }
    }

    // Check bomb fuses
    for (uint8_t i = 0; i < MAX_BOMBS; i++) {
        if (bombs[i].active && (now - bombs[i].plantedMs) >= 1900) {
            detonateBomb(i, now);
        }
    }

    if (state == GAME_OVER) {
        sfxPlay(SFX_EXPLODE, 5);
        return;
    }

    // Drop bomb
    if (btnJustPressed(B_CENTER) && !hasBombAt(playerX, playerY)) {
        for (uint8_t i = 0; i < MAX_BOMBS; i++) {
            if (!bombs[i].active) {
                bombs[i].active = true;
                bombs[i].x = playerX;
                bombs[i].y = playerY;
                bombs[i].plantedMs = now;
                sfxBeep(20, 2);
                break;
            }
        }
    }

    // Player movement
    int8_t dx = 0, dy = 0;
    bool allowRepeat = (now - lastMoveMs) >= 140;
    if (btnJustPressed(B_LEFT)  || (allowRepeat && btnHeld(B_LEFT)))  dx = -1;
    else if (btnJustPressed(B_RIGHT) || (allowRepeat && btnHeld(B_RIGHT))) dx = 1;
    else if (btnJustPressed(B_UP)    || (allowRepeat && btnHeld(B_UP)))    dy = -1;
    else if (btnJustPressed(B_DOWN)  || (allowRepeat && btnHeld(B_DOWN)))  dy = 1;

    if (dx != 0 || dy != 0) {
        lastMoveMs = now;
        int8_t nx = playerX + dx;
        int8_t ny = playerY + dy;
        if (nx > 0 && nx < GRID_W - 1 && ny > 0 && ny < GRID_H - 1 &&
            grid[ny][nx] == T_EMPTY && !hasBombAt(nx, ny)) {
            playerX = nx;
            playerY = ny;
        }
    }

    // Move enemies
    uint32_t enemyPeriod = (level < 6) ? (460 - (level - 1) * 40) : 250;
    if (now - lastEnemyMs >= enemyPeriod) {
        lastEnemyMs = now;
        const int8_t dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

        for (uint8_t i = 0; i < NUM_ENEMIES; i++) {
            if (!enemies[i].alive) continue;
            int8_t nx = enemies[i].x + enemies[i].dx;
            int8_t ny = enemies[i].y + enemies[i].dy;

            if (nx > 0 && nx < GRID_W - 1 && ny > 0 && ny < GRID_H - 1 &&
                grid[ny][nx] == T_EMPTY && !hasBombAt(nx, ny)) {
                enemies[i].x = nx;
                enemies[i].y = ny;
            } else {
                uint8_t valid[4];
                uint8_t vc = 0;
                for (uint8_t d = 0; d < 4; d++) {
                    int8_t tx = enemies[i].x + dirs[d][0];
                    int8_t ty = enemies[i].y + dirs[d][1];
                    if (tx > 0 && tx < GRID_W - 1 && ty > 0 && ty < GRID_H - 1 &&
                        grid[ty][tx] == T_EMPTY && !hasBombAt(tx, ty)) {
                        valid[vc++] = d;
                    }
                }
                if (vc > 0) {
                    uint8_t pick = valid[random(vc)];
                    enemies[i].dx = dirs[pick][0];
                    enemies[i].dy = dirs[pick][1];
                    enemies[i].x += enemies[i].dx;
                    enemies[i].y += enemies[i].dy;
                }
            }
        }
    }

    // Check enemy collision & win condition
    uint8_t aliveCount = 0;
    for (uint8_t i = 0; i < NUM_ENEMIES; i++) {
        if (!enemies[i].alive) continue;
        aliveCount++;
        if (enemies[i].x == playerX && enemies[i].y == playerY) {
            state = GAME_OVER;
            sfxPlay(SFX_EXPLODE, 5);
            return;
        }
    }

    if (aliveCount == 0) {
        score += 200;
        state = LEVEL_CLEAR;
        sfxPlay(SFX_FANFARE, 5);
    }
}

void render(uint32_t now) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    uint8_t aliveCount = 0;
    for (uint8_t i = 0; i < NUM_ENEMIES; i++) {
        if (enemies[i].alive) aliveCount++;
    }

    display.setCursor(1, 0);
    display.printf("L:%u", level);
    display.setCursor(38, 0);
    display.printf("E:%u", aliveCount);
    display.setCursor(78, 0);
    display.printf("S:%u", score);

    display.drawRect(OX - 1, OY - 1, GRID_W * TILE + 2, GRID_H * TILE + 2, SH110X_WHITE);

    for (int8_t y = 0; y < GRID_H; y++) {
        for (int8_t x = 0; x < GRID_W; x++) {
            int16_t px = OX + x * TILE;
            int16_t py = OY + y * TILE;
            if (grid[y][x] == T_WALL) {
                display.fillRect(px, py, TILE, TILE, SH110X_WHITE);
            } else if (grid[y][x] == T_SOFT) {
                display.drawRect(px, py, TILE, TILE, SH110X_WHITE);
                display.drawLine(px + 1, py + 1, px + TILE - 2, py + TILE - 2, SH110X_WHITE);
            }
        }
    }

    // Bombs
    for (uint8_t i = 0; i < MAX_BOMBS; i++) {
        if (!bombs[i].active) continue;
        int16_t px = OX + bombs[i].x * TILE;
        int16_t py = OY + bombs[i].y * TILE;
        uint32_t elapsed = now - bombs[i].plantedMs;
        uint16_t blink = (elapsed > 1200) ? 90 : 220;
        if (((now / blink) & 1) == 0) {
            display.fillCircle(px + 3, py + 3, 2, SH110X_WHITE);
        } else {
            display.drawCircle(px + 3, py + 3, 2, SH110X_WHITE);
        }
        display.drawPixel(px + 4, py, SH110X_WHITE);
    }

    // Expanding cross-shaped fillRect blast beams
    for (uint8_t i = 0; i < MAX_BLASTS; i++) {
        if (!blasts[i].active) continue;
        int16_t px = OX + blasts[i].x * TILE;
        int16_t py = OY + blasts[i].y * TILE;
        uint32_t elapsed = now - blasts[i].startMs;
        if (elapsed < 175) {
            display.fillRect(px, py, TILE, TILE, SH110X_WHITE);
        } else {
            display.fillRect(px + 1, py + 1, TILE - 2, TILE - 2, SH110X_WHITE);
        }
    }

    // Enemies
    for (uint8_t i = 0; i < NUM_ENEMIES; i++) {
        if (!enemies[i].alive) continue;
        int16_t px = OX + enemies[i].x * TILE;
        int16_t py = OY + enemies[i].y * TILE;
        display.drawTriangle(px + 2, py, px, py + 5, px + 5, py + 5, SH110X_WHITE);
        display.drawPixel(px + 2, py + 3, SH110X_WHITE);
    }

    // Player
    {
        int16_t px = OX + playerX * TILE;
        int16_t py = OY + playerY * TILE;
        display.fillCircle(px + 2, py + 2, 2, SH110X_WHITE);
        display.drawPixel(px + 2, py + 2, SH110X_BLACK);
    }

    if (state == GAME_OVER || state == LEVEL_CLEAR) {
        drawHabreGameOver(state == LEVEL_CLEAR ? "STAGE CLR!" : "GAME OVER", score);
    }

    display.display();
}

} // namespace GameBomberman

// ============================================================================
// 4. ROGUE / DUNGEON CRAWLER
// ============================================================================
namespace GameRogue {

constexpr int8_t GRID_W = 25;
constexpr int8_t GRID_H = 11;
constexpr int8_t TILE = 5;
constexpr int8_t OX = 1;
constexpr int8_t OY = 9;
constexpr uint8_t MAX_ROOMS = 5;
constexpr uint8_t MAX_ENEMIES = 6;
constexpr uint8_t MAX_CHESTS = 4;

enum State : uint8_t {
    PLAYING,
    GAME_OVER
};

struct Room {
    int8_t x, y, w, h;
    int8_t cx, cy;
};

struct Enemy {
    bool alive;
    int8_t x, y;
    int8_t hp;
};

struct Chest {
    bool active;
    int8_t x, y;
};

static char mapGrid[GRID_H][GRID_W];
static Room rooms[MAX_ROOMS];
static uint8_t numRooms = 0;
static Enemy enemies[MAX_ENEMIES];
static Chest chests[MAX_CHESTS];

static int8_t playerX = 1;
static int8_t playerY = 1;
static int8_t stairsX = 1;
static int8_t stairsY = 1;
static int8_t hp = 10;
static int8_t maxHp = 10;
static uint8_t floorNum = 1;
static uint16_t score = 0;
static State state = PLAYING;
static uint32_t lastMoveMs = 0;

static void carveCorridor(int8_t x1, int8_t y1, int8_t x2, int8_t y2) {
    int8_t x = x1;
    int8_t y = y1;
    while (x != x2) {
        mapGrid[y][x] = '.';
        x += (x2 > x) ? 1 : -1;
    }
    while (y != y2) {
        mapGrid[y][x] = '.';
        y += (y2 > y) ? 1 : -1;
    }
    mapGrid[y2][x2] = '.';
}

static int8_t enemyAt(int8_t x, int8_t y) {
    for (uint8_t i = 0; i < MAX_ENEMIES; i++) {
        if (enemies[i].alive && enemies[i].x == x && enemies[i].y == y) {
            return static_cast<int8_t>(i);
        }
    }
    return -1;
}

static void generateFloor() {
    for (int8_t y = 0; y < GRID_H; y++) {
        for (int8_t x = 0; x < GRID_W; x++) {
            mapGrid[y][x] = '#';
        }
    }

    // Divide horizontally into 4-5 zones so rooms connect cleanly
    numRooms = 4;
    int8_t zoneW = (GRID_W - 2) / numRooms;
    for (uint8_t r = 0; r < numRooms; r++) {
        int8_t zx = 1 + r * zoneW;
        int8_t rw = 3 + static_cast<int8_t>(random(0, 3));
        if (rw > zoneW) rw = zoneW;
        int8_t rh = 3 + static_cast<int8_t>(random(0, 4));
        int8_t rx = zx + static_cast<int8_t>(random(0, zoneW - rw + 1));
        int8_t ry = 1 + static_cast<int8_t>(random(0, GRID_H - 2 - rh + 1));

        rooms[r].x = rx;
        rooms[r].y = ry;
        rooms[r].w = rw;
        rooms[r].h = rh;
        rooms[r].cx = rx + rw / 2;
        rooms[r].cy = ry + rh / 2;

        for (int8_t y = ry; y < ry + rh; y++) {
            for (int8_t x = rx; x < rx + rw; x++) {
                mapGrid[y][x] = '.';
            }
        }
        if (r > 0) {
            carveCorridor(rooms[r - 1].cx, rooms[r - 1].cy, rooms[r].cx, rooms[r].cy);
        }
    }

    playerX = rooms[0].cx;
    playerY = rooms[0].cy;
    stairsX = rooms[numRooms - 1].cx;
    stairsY = rooms[numRooms - 1].cy;

    // Place chests
    for (uint8_t i = 0; i < MAX_CHESTS; i++) chests[i].active = false;
    uint8_t chestTarget = 2 + (floorNum % 2);
    for (uint8_t i = 0; i < chestTarget && i < MAX_CHESTS; i++) {
        uint8_t r = static_cast<uint8_t>(random(numRooms));
        int8_t cx = rooms[r].x + static_cast<int8_t>(random(rooms[r].w));
        int8_t cy = rooms[r].y + static_cast<int8_t>(random(rooms[r].h));
        if ((cx == playerX && cy == playerY) || (cx == stairsX && cy == stairsY)) continue;
        chests[i].active = true;
        chests[i].x = cx;
        chests[i].y = cy;
    }

    // Place enemies
    for (uint8_t i = 0; i < MAX_ENEMIES; i++) enemies[i].alive = false;
    uint8_t enemyCount = 2 + (floorNum > 4 ? 4 : floorNum);
    for (uint8_t i = 0; i < enemyCount && i < MAX_ENEMIES; i++) {
        uint8_t r = 1 + static_cast<uint8_t>(random(numRooms - 1));
        int8_t ex = rooms[r].x + static_cast<int8_t>(random(rooms[r].w));
        int8_t ey = rooms[r].y + static_cast<int8_t>(random(rooms[r].h));
        if ((ex == playerX && ey == playerY) || (ex == stairsX && ey == stairsY)) continue;
        if (enemyAt(ex, ey) >= 0) continue;
        enemies[i].alive = true;
        enemies[i].x = ex;
        enemies[i].y = ey;
        enemies[i].hp = 2 + static_cast<int8_t>(floorNum / 2);
    }
}

static void stepEnemies() {
    for (uint8_t i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].alive) continue;
        int8_t dx = playerX - enemies[i].x;
        int8_t dy = playerY - enemies[i].y;
        int8_t dist = abs(dx) + abs(dy);

        if (dist == 1) {
            hp--;
            sfxPlay(SFX_EXPLODE, 3);
            if (hp <= 0) {
                hp = 0;
                state = GAME_OVER;
                return;
            }
            continue;
        }

        int8_t stepX = 0, stepY = 0;
        if (dist <= 7) {
            if (abs(dx) >= abs(dy)) {
                stepX = (dx > 0) ? 1 : -1;
            } else {
                stepY = (dy > 0) ? 1 : -1;
            }
        } else {
            const int8_t dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            uint8_t d = static_cast<uint8_t>(random(4));
            stepX = dirs[d][0];
            stepY = dirs[d][1];
        }

        int8_t nx = enemies[i].x + stepX;
        int8_t ny = enemies[i].y + stepY;
        if (nx >= 0 && nx < GRID_W && ny >= 0 && ny < GRID_H &&
            mapGrid[ny][nx] == '.' && !(nx == playerX && ny == playerY) && enemyAt(nx, ny) < 0) {
            enemies[i].x = nx;
            enemies[i].y = ny;
        } else if (dist <= 7) {
            // Try alternate axis
            int8_t ax = (stepX == 0 && dx != 0) ? ((dx > 0) ? 1 : -1) : 0;
            int8_t ay = (stepY == 0 && dy != 0) ? ((dy > 0) ? 1 : -1) : 0;
            nx = enemies[i].x + ax;
            ny = enemies[i].y + ay;
            if ((ax != 0 || ay != 0) && nx >= 0 && nx < GRID_W && ny >= 0 && ny < GRID_H &&
                mapGrid[ny][nx] == '.' && !(nx == playerX && ny == playerY) && enemyAt(nx, ny) < 0) {
                enemies[i].x = nx;
                enemies[i].y = ny;
            }
        }
    }
}

void start() {
    floorNum = 1;
    maxHp = 10;
    hp = maxHp;
    score = 0;
    state = PLAYING;
    lastMoveMs = millis();
    generateFloor();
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

    if (btnJustPressed(B_CENTER)) {
        if (playerX == stairsX && playerY == stairsY) {
            floorNum++;
            score += 50;
            generateFloor();
            sfxPlay(SFX_FANFARE, 4);
        } else {
            sfxBeep(10, 1);
            stepEnemies();
        }
        return;
    }

    int8_t dx = 0, dy = 0;
    bool allowRepeat = (now - lastMoveMs) >= 165;
    if (btnJustPressed(B_LEFT)  || (allowRepeat && btnHeld(B_LEFT)))  dx = -1;
    else if (btnJustPressed(B_RIGHT) || (allowRepeat && btnHeld(B_RIGHT))) dx = 1;
    else if (btnJustPressed(B_UP)    || (allowRepeat && btnHeld(B_UP)))    dy = -1;
    else if (btnJustPressed(B_DOWN)  || (allowRepeat && btnHeld(B_DOWN)))  dy = 1;

    if (dx != 0 || dy != 0) {
        lastMoveMs = now;
        int8_t nx = playerX + dx;
        int8_t ny = playerY + dy;
        if (nx < 0 || nx >= GRID_W || ny < 0 || ny >= GRID_H) return;

        int8_t eIdx = enemyAt(nx, ny);
        if (eIdx >= 0) {
            int8_t dmg = 1 + static_cast<int8_t>(floorNum / 3);
            enemies[eIdx].hp -= dmg;
            if (enemies[eIdx].hp <= 0) {
                enemies[eIdx].alive = false;
                score += 30;
                sfxPlay(SFX_GOOD, 3);
            } else {
                sfxBeep(25, 2);
            }
            stepEnemies();
        } else if (mapGrid[ny][nx] == '.') {
            playerX = nx;
            playerY = ny;
            for (uint8_t i = 0; i < MAX_CHESTS; i++) {
                if (chests[i].active && chests[i].x == playerX && chests[i].y == playerY) {
                    chests[i].active = false;
                    hp += 3;
                    if (hp > maxHp) hp = maxHp;
                    score += 25;
                    sfxPlay(SFX_GOOD, 3);
                }
            }
            stepEnemies();
        }
    }
}

void render(uint32_t now) {
    (void)now;
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    // HUD
    display.setCursor(1, 0);
    display.printf("F:%u", floorNum);
    display.setCursor(32, 0);
    display.printf("HP:%d/%d", hp, maxHp);
    display.setCursor(86, 0);
    display.printf("$:%u", score);
    display.drawFastHLine(0, 8, OLED_WIDTH, SH110X_WHITE);

    // Map
    for (int8_t y = 0; y < GRID_H; y++) {
        for (int8_t x = 0; x < GRID_W; x++) {
            int16_t px = OX + x * TILE;
            int16_t py = OY + y * TILE;
            if (mapGrid[y][x] == '#') {
                display.fillRect(px, py, TILE, TILE, SH110X_WHITE);
            } else {
                display.drawPixel(px + 2, py + 2, SH110X_WHITE);
            }
        }
    }

    // Stairs '>'
    {
        int16_t sx = OX + stairsX * TILE;
        int16_t sy = OY + stairsY * TILE;
        display.fillRect(sx, sy, TILE, TILE, SH110X_BLACK);
        display.drawLine(sx + 1, sy, sx + 3, sy + 2, SH110X_WHITE);
        display.drawLine(sx + 3, sy + 2, sx + 1, sy + 4, SH110X_WHITE);
    }

    // Chests '$'
    for (uint8_t i = 0; i < MAX_CHESTS; i++) {
        if (!chests[i].active) continue;
        int16_t cx = OX + chests[i].x * TILE;
        int16_t cy = OY + chests[i].y * TILE;
        display.fillRect(cx, cy, TILE, TILE, SH110X_BLACK);
        display.drawRect(cx, cy + 1, TILE, 4, SH110X_WHITE);
        display.drawPixel(cx + 2, cy + 2, SH110X_WHITE);
    }

    // Enemies 'E'
    for (uint8_t i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].alive) continue;
        int16_t ex = OX + enemies[i].x * TILE;
        int16_t ey = OY + enemies[i].y * TILE;
        display.fillRect(ex, ey, TILE, TILE, SH110X_BLACK);
        display.drawFastVLine(ex + 1, ey, 5, SH110X_WHITE);
        display.drawFastHLine(ex + 1, ey, 3, SH110X_WHITE);
        display.drawFastHLine(ex + 1, ey + 2, 2, SH110X_WHITE);
        display.drawFastHLine(ex + 1, ey + 4, 3, SH110X_WHITE);
    }

    // Player '@'
    {
        int16_t px = OX + playerX * TILE;
        int16_t py = OY + playerY * TILE;
        display.fillRect(px, py, TILE, TILE, SH110X_BLACK);
        display.drawCircle(px + 2, py + 2, 2, SH110X_WHITE);
        display.drawPixel(px + 2, py + 2, SH110X_WHITE);
    }

    if (state == GAME_OVER) {
        drawHabreGameOver("YOU DIED", score, floorNum);
    }

    display.display();
}

} // namespace GameRogue

// ============================================================================
// 5. SOKOBAN
// ============================================================================
namespace GameSokoban {

constexpr uint8_t NUM_LEVELS = 6;
constexpr int8_t MAX_W = 10;
constexpr int8_t MAX_H = 7;
constexpr int8_t TILE = 7;

static const char* const LEVELS[NUM_LEVELS][MAX_H] = {
    {
        "#######",
        "#     #",
        "# .$. #",
        "#  @  #",
        "#  $  #",
        "#     #",
        "#######"
    },
    {
        "########",
        "#  .#  #",
        "#  $#  #",
        "# .@$  #",
        "#  $   #",
        "#  .   #",
        "########"
    },
    {
        "########",
        "#   #  #",
        "# $  $ #",
        "# .# @ #",
        "#  $   #",
        "# ..   #",
        "########"
    },
    {
        "#########",
        "#   #   #",
        "# $ # $ #",
        "# . @ . #",
        "#  $#$  #",
        "# .   . #",
        "#########"
    },
    {
        "#########",
        "#  ...  #",
        "# #$ $# #",
        "#  $@$  #",
        "#   #   #",
        "#  .    #",
        "#########"
    },
    {
        "##########",
        "#   ##   #",
        "# $ .. $ #",
        "#  #..#  #",
        "# $ @  $ #",
        "#        #",
        "##########"
    }
};

enum State : uint8_t {
    PLAYING,
    LEVEL_CLEAR
};

static char board[MAX_H][MAX_W + 1];
static uint8_t levelIdx = 0;
static int8_t boardW = 7;
static int8_t boardH = 7;
static int8_t playerX = 1;
static int8_t playerY = 1;
static uint16_t moves = 0;
static State state = PLAYING;
static uint32_t lastMoveMs = 0;

static void loadLevel(uint8_t idx) {
    levelIdx = idx;
    moves = 0;
    state = PLAYING;
    boardH = MAX_H;
    boardW = 0;

    for (int8_t y = 0; y < MAX_H; y++) {
        const char* row = LEVELS[idx][y];
        int8_t len = 0;
        while (row[len] != '\0' && len < MAX_W) {
            char ch = row[len];
            board[y][len] = ch;
            if (ch == '@' || ch == '+') {
                playerX = len;
                playerY = y;
            }
            len++;
        }
        board[y][len] = '\0';
        if (len > boardW) boardW = len;
    }
}

static bool isSolved() {
    for (int8_t y = 0; y < boardH; y++) {
        for (int8_t x = 0; x < boardW; x++) {
            if (board[y][x] == '$') return false;
        }
    }
    return true;
}

void start() {
    lastMoveMs = millis();
    loadLevel(0);
    sfxPlay(SFX_UI_START, 3);
}

void update(uint32_t now) {
    if (state == LEVEL_CLEAR) {
        if (btnJustPressed(B_CENTER)) {
            if (levelIdx + 1 < NUM_LEVELS) {
                loadLevel(levelIdx + 1);
            } else {
                loadLevel(0);
            }
            sfxPlay(SFX_UI_START, 3);
        } else if (btnJustPressed(B_LEFT)) {
            habreReturnToMenu = true;
        }
        return;
    }

    if (btnJustPressed(B_CENTER)) {
        loadLevel(levelIdx);
        sfxPlay(SFX_UI_CLICK, 2);
        return;
    }

    int8_t dx = 0, dy = 0;
    bool allowRepeat = (now - lastMoveMs) >= 165;
    if (btnJustPressed(B_LEFT)  || (allowRepeat && btnHeld(B_LEFT)))  dx = -1;
    else if (btnJustPressed(B_RIGHT) || (allowRepeat && btnHeld(B_RIGHT))) dx = 1;
    else if (btnJustPressed(B_UP)    || (allowRepeat && btnHeld(B_UP)))    dy = -1;
    else if (btnJustPressed(B_DOWN)  || (allowRepeat && btnHeld(B_DOWN)))  dy = 1;

    if (dx == 0 && dy == 0) return;
    lastMoveMs = now;

    int8_t nx = playerX + dx;
    int8_t ny = playerY + dy;
    if (nx < 0 || nx >= boardW || ny < 0 || ny >= boardH) return;

    char dest = board[ny][nx];
    if (dest == '#') return;

    if (dest == '$' || dest == '*') {
        int8_t bx = nx + dx;
        int8_t by = ny + dy;
        if (bx < 0 || bx >= boardW || by < 0 || by >= boardH) return;
        char beyond = board[by][bx];
        if (beyond != ' ' && beyond != '.') return;

        board[by][bx] = (beyond == '.') ? '*' : '$';
        board[ny][nx] = (dest == '*') ? '.' : ' ';
        sfxBeep(20, 2);
    } else {
        sfxBeep(10, 1);
    }

    board[playerY][playerX] = (board[playerY][playerX] == '+') ? '.' : ' ';
    playerX = nx;
    playerY = ny;
    board[playerY][playerX] = (board[playerY][playerX] == '.') ? '+' : '@';
    moves++;

    if (isSolved()) {
        state = LEVEL_CLEAR;
        sfxPlay(SFX_FANFARE, 5);
    }
}

void render(uint32_t now) {
    (void)now;
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    display.setCursor(2, 0);
    display.printf("LVL:%u/%u", levelIdx + 1, NUM_LEVELS);
    display.setCursor(70, 0);
    display.printf("MV:%u", moves);
    display.drawFastHLine(0, 8, OLED_WIDTH, SH110X_WHITE);

    int16_t ox = (OLED_WIDTH - boardW * TILE) / 2;
    int16_t oy = 11;

    for (int8_t y = 0; y < boardH; y++) {
        for (int8_t x = 0; x < boardW; x++) {
            int16_t px = ox + x * TILE;
            int16_t py = oy + y * TILE;
            char ch = board[y][x];

            if (ch == '#') {
                display.fillRect(px, py, TILE, TILE, SH110X_WHITE);
                display.drawRect(px + 1, py + 1, TILE - 2, TILE - 2, SH110X_BLACK);
            } else if (ch == '.') {
                display.drawRect(px + 2, py + 2, 3, 3, SH110X_WHITE);
            } else if (ch == '$') {
                display.drawRect(px + 1, py + 1, TILE - 2, TILE - 2, SH110X_WHITE);
                display.drawLine(px + 1, py + 1, px + TILE - 2, py + TILE - 2, SH110X_WHITE);
                display.drawLine(px + TILE - 2, py + 1, px + 1, py + TILE - 2, SH110X_WHITE);
            } else if (ch == '*') {
                display.fillRect(px + 1, py + 1, TILE - 2, TILE - 2, SH110X_WHITE);
                display.drawLine(px + 1, py + 1, px + TILE - 2, py + TILE - 2, SH110X_BLACK);
                display.drawLine(px + TILE - 2, py + 1, px + 1, py + TILE - 2, SH110X_BLACK);
            } else if (ch == '@' || ch == '+') {
                if (ch == '+') {
                    display.drawRect(px + 1, py + 1, TILE - 2, TILE - 2, SH110X_WHITE);
                }
                display.fillCircle(px + 3, py + 3, 2, SH110X_WHITE);
            }
        }
    }

    if (state == LEVEL_CLEAR) {
        drawHabreGameOver(levelIdx + 1 < NUM_LEVELS ? "CLEARED!" : "ALL CLEAR!", moves);
    }

    display.display();
}

} // namespace GameSokoban

// ============================================================================
// MODULE REGISTRATION
// ============================================================================
static const GameEntry EXTRA1_GAMES[5] = {
    {"MISSILE CMD",  "ARCADE", GameMissileCmd::start,  GameMissileCmd::update,  GameMissileCmd::render},
    {"DIAMOND RUSH", "PUZZLE", GameDiamondRush::start, GameDiamondRush::update, GameDiamondRush::render},
    {"BOMBERMAN",    "PUZZLE", GameBomberman::start,   GameBomberman::update,   GameBomberman::render},
    {"ROGUE",        "PUZZLE", GameRogue::start,       GameRogue::update,       GameRogue::render},
    {"SOKOBAN",      "PUZZLE", GameSokoban::start,     GameSokoban::update,     GameSokoban::render}
};

void registerExtra1Games(const GameEntry*& list, size_t& count) {
    list = EXTRA1_GAMES;
    count = sizeof(EXTRA1_GAMES) / sizeof(EXTRA1_GAMES[0]);
}
