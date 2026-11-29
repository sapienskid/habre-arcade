#include "habre_engine.h"
#include "habre_games.h"

// ============================================================================
// 1. PAC-MAN
// ============================================================================
namespace GamePacMan {

constexpr int8_t GRID_W = 25;
constexpr int8_t GRID_H = 11;
constexpr int8_t TILE = 5;
constexpr int8_t MAZE_X = 1;
constexpr int8_t MAZE_Y = 9;
constexpr uint8_t NUM_GHOSTS = 3;

enum Dir : int8_t {
    DIR_NONE = -1,
    DIR_RIGHT = 0,
    DIR_DOWN = 1,
    DIR_LEFT = 2,
    DIR_UP = 3
};

constexpr int8_t DX[4] = {1, 0, -1, 0};
constexpr int8_t DY[4] = {0, 1, 0, -1};

static const char* const MAZE_TEMPLATE[GRID_H] = {
    "#########################",
    "#o..........#..........o#",
    "#.##.######.#.######.##.#",
    "#....#.............#....#",
    "####.#.###..G..###.#.####",
    "........#.......#........",
    "####.#.###########.#.####",
    "#....#.............#....#",
    "#.##.######.#.######.##.#",
    "#o..........#..........o#",
    "#########################"
};

static const SoundStep SFX_PAC_INTRO[] = {
    {true, 75}, {false, 45}, {true, 75}, {false, 45},
    {true, 105}, {false, 45}, {true, 75}, {false, 90},
    {true, 75}, {false, 45}, {true, 75}, {false, 45},
    {true, 105}, {false, 45}, {true, 130}
};

static const SoundStep SFX_PAC_PELLET[] = {
    {true, 30}, {false, 25}, {true, 55}
};

static const SoundStep SFX_PAC_GHOST[] = {
    {true, 40}, {false, 20}, {true, 70}
};

enum State : uint8_t {
    READY,
    PLAYING,
    PAUSED,
    DYING,
    LEVEL_CLEAR,
    GAME_OVER
};

struct Actor {
    int16_t x;
    int16_t y;
    Dir dir;
    Dir nextDir;
    bool eaten;
};

static char maze[GRID_H][GRID_W + 1];
static Actor pacman;
static Actor ghosts[NUM_GHOSTS];

static State state = READY;
static uint32_t stateTimerMs = 0;
static uint32_t lastStepMs = 0;
static uint32_t frightEndMs = 0;
static uint32_t tickCount = 0;
static uint16_t score = 0;
static uint16_t dotsLeft = 0;
static uint8_t lives = 3;
static uint8_t level = 1;
static uint8_t ghostCombo = 0;
static uint8_t pauseChoice = 0;

static inline bool inBounds(int8_t tx, int8_t ty) {
    return tx >= 0 && tx < GRID_W && ty >= 0 && ty < GRID_H;
}

static bool isWallTile(int8_t tx, int8_t ty, bool allowGate) {
    if (ty == 5 && (tx < 0 || tx >= GRID_W)) return false;
    if (!inBounds(tx, ty)) return true;
    char c = maze[ty][tx];
    if (c == '#') return true;
    if (c == 'G' && !allowGate) return true;
    return false;
}

static bool canMoveInDir(int16_t px, int16_t py, Dir d, bool allowGate) {
    if (d == DIR_NONE) return false;
    int16_t nx = px + DX[d];
    int16_t ny = py + DY[d];
    int8_t tx1 = (nx >= 0) ? (nx / TILE) : -1;
    int8_t tx2 = ((nx + TILE - 1) >= 0) ? ((nx + TILE - 1) / TILE) : -1;
    int8_t ty1 = ny / TILE;
    int8_t ty2 = (ny + TILE - 1) / TILE;
    return !isWallTile(tx1, ty1, allowGate) &&
           !isWallTile(tx2, ty1, allowGate) &&
           !isWallTile(tx1, ty2, allowGate) &&
           !isWallTile(tx2, ty2, allowGate);
}

static void wrapTunnel(Actor& a) {
    if (a.y == 5 * TILE) {
        if (a.x < -TILE + 1) a.x = GRID_W * TILE - 1;
        else if (a.x >= GRID_W * TILE) a.x = -TILE + 1;
    }
}

static void resetActors(uint32_t now) {
    pacman = {12 * TILE, 7 * TILE, DIR_LEFT, DIR_LEFT, false};
    ghosts[0] = {12 * TILE, 3 * TILE, DIR_LEFT, DIR_LEFT, false};
    ghosts[1] = {11 * TILE, 5 * TILE, DIR_UP, DIR_UP, false};
    ghosts[2] = {13 * TILE, 5 * TILE, DIR_UP, DIR_UP, false};
    frightEndMs = 0;
    ghostCombo = 0;
    state = READY;
    stateTimerMs = now;
    lastStepMs = now;
}

static void loadMaze() {
    dotsLeft = 0;
    for (int8_t y = 0; y < GRID_H; y++) {
        for (int8_t x = 0; x < GRID_W; x++) {
            char c = MAZE_TEMPLATE[y][x];
            maze[y][x] = c;
            if (c == '.' || c == 'o') dotsLeft++;
        }
        maze[y][GRID_W] = '\0';
    }
}

static void resetGame() {
    score = 0;
    lives = 3;
    level = 1;
    tickCount = 0;
    pauseChoice = 0;
    loadMaze();
    resetActors(millis());
    sfxPlay(SFX_PAC_INTRO, 4);
}

static void stepPacman(uint32_t now) {
    if (pacman.nextDir != DIR_NONE && pacman.nextDir != pacman.dir) {
        // 1-px cornering forgiveness toward nearest tile center
        int16_t remX = pacman.x % TILE;
        int16_t remY = pacman.y % TILE;
        int16_t snapX = pacman.x;
        int16_t snapY = pacman.y;
        if (remX == 1) snapX -= 1;
        else if (remX == TILE - 1) snapX += 1;
        if (remY == 1) snapY -= 1;
        else if (remY == TILE - 1) snapY += 1;

        if ((DX[pacman.nextDir] != 0 && (snapY % TILE) == 0) ||
            (DY[pacman.nextDir] != 0 && (snapX % TILE) == 0)) {
            if (canMoveInDir(snapX, snapY, pacman.nextDir, false)) {
                pacman.x = snapX;
                pacman.y = snapY;
                pacman.dir = pacman.nextDir;
            }
        }
    }

    if (canMoveInDir(pacman.x, pacman.y, pacman.dir, false)) {
        pacman.x += DX[pacman.dir];
        pacman.y += DY[pacman.dir];
        wrapTunnel(pacman);
    }

    int8_t tx = (pacman.x + 2) / TILE;
    int8_t ty = (pacman.y + 2) / TILE;
    if (inBounds(tx, ty)) {
        char c = maze[ty][tx];
        if (c == '.') {
            maze[ty][tx] = ' ';
            score += 10;
            dotsLeft--;
            sfxBeep(12, 1);
        } else if (c == 'o') {
            maze[ty][tx] = ' ';
            score += 50;
            dotsLeft--;
            uint32_t dur = (level >= 4) ? 3500UL : (6000UL - (uint32_t)(level - 1) * 700UL);
            frightEndMs = now + dur;
            ghostCombo = 0;
            sfxPlay(SFX_PAC_PELLET, 3);
        }
        if (dotsLeft == 0) {
            state = LEVEL_CLEAR;
            stateTimerMs = now;
            sfxPlay(SFX_FANFARE, 5);
        }
    }
}

static void stepGhost(uint8_t idx, uint32_t now) {
    Actor& g = ghosts[idx];
    bool fright = (frightEndMs > now) && !g.eaten;

    // Eaten ghosts return to ghost house (12, 5); normal ghosts move slower when frightened
    if (fright && (tickCount & 1)) return;
    if (!g.eaten && (tickCount % 5 == 0) && level == 1) return;

    int8_t tx = (g.x + 2) / TILE;
    int8_t ty = (g.y + 2) / TILE;

    if (g.eaten && tx == 12 && ty == 5) {
        g.eaten = false;
        g.dir = DIR_UP;
    }

    if ((g.x % TILE) == 0 && (g.y % TILE) == 0) {
        bool allowGate = g.eaten || (ty == 5 && tx >= 10 && tx <= 14) || (ty == 4 && tx == 12);
        int8_t pacTx = (pacman.x + 2) / TILE;
        int8_t pacTy = (pacman.y + 2) / TILE;

        int8_t targetX = pacTx;
        int8_t targetY = pacTy;
        if (g.eaten) {
            targetX = 12;
            targetY = 5;
        } else if (ty == 5 && tx >= 10 && tx <= 14) {
            targetX = 12;
            targetY = 3;
        } else if (idx == 1) {
            // Ambush: 4 tiles ahead of Pac-Man
            targetX = pacTx + DX[pacman.dir] * 4;
            targetY = pacTy + DY[pacman.dir] * 4;
        } else if (idx == 2) {
            // Flank: mirror/offset from ghost 0
            int8_t g0x = (ghosts[0].x + 2) / TILE;
            int8_t g0y = (ghosts[0].y + 2) / TILE;
            targetX = pacTx + (pacTx - g0x);
            targetY = pacTy + (pacTy - g0y);
        }

        Dir opp = (g.dir == DIR_NONE) ? DIR_NONE : static_cast<Dir>((g.dir + 2) & 3);
        Dir bestDir = DIR_NONE;
        int32_t bestDist = 999999;
        Dir validDirs[4];
        uint8_t validCount = 0;

        for (int8_t d = 0; d < 4; d++) {
            Dir dir = static_cast<Dir>(d);
            if (dir == opp) continue;
            if (!canMoveInDir(g.x, g.y, dir, allowGate)) continue;
            validDirs[validCount++] = dir;

            int8_t ntx = tx + DX[d];
            int8_t nty = ty + DY[d];
            int32_t dx = ntx - targetX;
            int32_t dy = nty - targetY;
            int32_t dist = dx * dx + dy * dy;
            if (dist < bestDist) {
                bestDist = dist;
                bestDir = dir;
            }
        }

        if (validCount == 0 && opp != DIR_NONE && canMoveInDir(g.x, g.y, opp, allowGate)) {
            g.dir = opp;
        } else if (fright && validCount > 0) {
            g.dir = validDirs[random(validCount)];
        } else if (bestDir != DIR_NONE) {
            g.dir = bestDir;
        }
    }

    bool allowGate = g.eaten || (ty == 5 && tx >= 10 && tx <= 14) || (ty == 4 && tx == 12);
    if (canMoveInDir(g.x, g.y, g.dir, allowGate)) {
        g.x += DX[g.dir];
        g.y += DY[g.dir];
        wrapTunnel(g);
    }
}

static void checkCollisions(uint32_t now) {
    for (uint8_t i = 0; i < NUM_GHOSTS; i++) {
        int16_t dx = pacman.x - ghosts[i].x;
        int16_t dy = pacman.y - ghosts[i].y;
        if (dx < 0) dx = -dx;
        if (dy < 0) dy = -dy;
        if (dx <= 3 && dy <= 3) {
            if (ghosts[i].eaten) continue;
            if (frightEndMs > now) {
                ghosts[i].eaten = true;
                ghostCombo++;
                score += 200 * ghostCombo;
                sfxPlay(SFX_PAC_GHOST, 3);
            } else {
                state = DYING;
                stateTimerMs = now;
                sfxPlay(SFX_EXPLODE, 4);
                return;
            }
        }
    }
}

static void drawPacSprite(int16_t cx, int16_t cy, Dir dir, bool mouthOpen) {
    display.fillCircle(cx, cy, 2, SH110X_WHITE);
    if (mouthOpen) {
        int16_t mx = cx + DX[dir] * 2;
        int16_t my = cy + DY[dir] * 2;
        display.drawPixel(mx, my, SH110X_BLACK);
        display.drawPixel(cx + DX[dir], cy + DY[dir], SH110X_BLACK);
    }
}

static void drawGhostSprite(int16_t cx, int16_t cy, bool fright, bool flash, bool eaten) {
    if (eaten) {
        display.drawPixel(cx - 1, cy - 1, SH110X_WHITE);
        display.drawPixel(cx + 1, cy - 1, SH110X_WHITE);
        return;
    }
    if (fright && (!flash || ((millis() / 120) & 1) == 0)) {
        display.drawCircle(cx, cy, 2, SH110X_WHITE);
        display.drawPixel(cx - 1, cy, SH110X_WHITE);
        display.drawPixel(cx + 1, cy, SH110X_WHITE);
    } else {
        display.fillCircle(cx, cy - 1, 2, SH110X_WHITE);
        display.fillRect(cx - 2, cy - 1, 5, 3, SH110X_WHITE);
        display.drawPixel(cx - 1, cy - 1, SH110X_BLACK);
        display.drawPixel(cx + 1, cy - 1, SH110X_BLACK);
        display.drawPixel(cx, cy + 2, SH110X_BLACK);
    }
}

void start() {
    resetGame();
}

void update(uint32_t now) {
    if (state == READY) {
        if ((now - stateTimerMs > 450 && !sfxIsPlaying()) || (now - stateTimerMs >= 2000)) {
            state = PLAYING;
            lastStepMs = now;
        }
        return;
    }

    if (state == PAUSED) {
        if (btnJustPressed(B_UP) || btnJustPressed(B_DOWN)) {
            pauseChoice ^= 1;
            sfxPlay(SFX_UI_CLICK, 1);
        }
        if (btnJustPressed(B_CENTER)) {
            sfxPlay(SFX_UI_CLICK, 2);
            if (pauseChoice == 0) {
                state = PLAYING;
                lastStepMs = now;
            } else {
                habreReturnToMenu = true;
            }
        }
        return;
    }

    if (state == DYING) {
        if (now - stateTimerMs >= 800) {
            if (lives > 1) {
                lives--;
                resetActors(now);
            } else {
                lives = 0;
                state = GAME_OVER;
                stateTimerMs = now;
            }
        }
        return;
    }

    if (state == LEVEL_CLEAR) {
        if (now - stateTimerMs >= 1400) {
            level++;
            loadMaze();
            resetActors(now);
            sfxPlay(SFX_PAC_INTRO, 4);
        }
        return;
    }

    if (state == GAME_OVER) {
        if (btnJustPressed(B_CENTER)) {
            sfxPlay(SFX_UI_START, 3);
            resetGame();
        } else if (btnJustPressed(B_LEFT)) {
            sfxPlay(SFX_UI_CLICK, 2);
            habreReturnToMenu = true;
        }
        return;
    }

    // PLAYING
    if (btnJustPressed(B_CENTER)) {
        pauseChoice = 0;
        state = PAUSED;
        sfxPlay(SFX_UI_CLICK, 2);
        return;
    }

    if (btnHeld(B_RIGHT) || btnJustPressed(B_RIGHT)) pacman.nextDir = DIR_RIGHT;
    else if (btnHeld(B_DOWN) || btnJustPressed(B_DOWN)) pacman.nextDir = DIR_DOWN;
    else if (btnHeld(B_LEFT) || btnJustPressed(B_LEFT)) pacman.nextDir = DIR_LEFT;
    else if (btnHeld(B_UP) || btnJustPressed(B_UP)) pacman.nextDir = DIR_UP;

    uint32_t stepInterval = (level >= 5) ? 26 : (38 - (level - 1) * 3);
    if (now - lastStepMs >= stepInterval) {
        lastStepMs += stepInterval;
        if (now - lastStepMs > stepInterval * 3) lastStepMs = now;
        tickCount++;
        stepPacman(now);
        if (state == PLAYING) {
            checkCollisions(now);
            if (state == PLAYING) {
                for (uint8_t i = 0; i < NUM_GHOSTS; i++) stepGhost(i, now);
                checkCollisions(now);
            }
        }
    }
}

void render(uint32_t now) {
    display.clearDisplay();
    display.setTextColor(SH110X_WHITE);
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.printf("S:%04u L:%u", score, level);

    for (uint8_t i = 0; i < lives && i < 4; i++) {
        drawPacSprite(122 - i * 7, 3, DIR_RIGHT, true);
    }

    bool blinkPower = ((now / 180) & 1) == 0;
    for (int8_t y = 0; y < GRID_H; y++) {
        for (int8_t x = 0; x < GRID_W; x++) {
            int16_t px = MAZE_X + x * TILE;
            int16_t py = MAZE_Y + y * TILE;
            char c = maze[y][x];
            if (c == '#') {
                display.fillRect(px + 1, py + 1, TILE - 2, TILE - 2, SH110X_WHITE);
                if (x + 1 < GRID_W && maze[y][x + 1] == '#') {
                    display.fillRect(px + TILE - 1, py + 1, 2, TILE - 2, SH110X_WHITE);
                }
                if (y + 1 < GRID_H && maze[y + 1][x] == '#') {
                    display.fillRect(px + 1, py + TILE - 1, TILE - 2, 2, SH110X_WHITE);
                }
            } else if (c == '.') {
                display.drawPixel(px + 2, py + 2, SH110X_WHITE);
            } else if (c == 'o' && blinkPower) {
                display.drawPixel(px + 2, py + 1, SH110X_WHITE);
                display.drawPixel(px + 1, py + 2, SH110X_WHITE);
                display.drawPixel(px + 2, py + 2, SH110X_WHITE);
                display.drawPixel(px + 3, py + 2, SH110X_WHITE);
                display.drawPixel(px + 2, py + 3, SH110X_WHITE);
            } else if (c == 'G') {
                display.drawFastHLine(px, py + 2, TILE, SH110X_WHITE);
            }
        }
    }

    if (state == DYING) {
        uint32_t elapsed = now - stateTimerMs;
        if (elapsed < 700) {
            int16_t cx = MAZE_X + pacman.x + 2;
            int16_t cy = MAZE_Y + pacman.y + 2;
            if (((elapsed / 90) & 1) == 0) display.drawCircle(cx, cy, 2, SH110X_WHITE);
            else display.drawPixel(cx, cy, SH110X_WHITE);
        }
    } else {
        drawPacSprite(MAZE_X + pacman.x + 2, MAZE_Y + pacman.y + 2, pacman.dir, ((tickCount / 3) & 1) == 0);
        bool fright = (frightEndMs > now);
        bool flash = fright && ((frightEndMs - now) < 2000);
        for (uint8_t i = 0; i < NUM_GHOSTS; i++) {
            drawGhostSprite(MAZE_X + ghosts[i].x + 2, MAZE_Y + ghosts[i].y + 2, fright, flash, ghosts[i].eaten);
        }
    }

    if (state == READY) {
        display.fillRect(42, 27, 44, 11, SH110X_BLACK);
        display.drawRect(42, 27, 44, 11, SH110X_WHITE);
        display.setCursor(47, 29);
        display.print(F("READY!"));
    } else if (state == PAUSED) {
        display.fillRect(30, 19, 68, 27, SH110X_BLACK);
        display.drawRect(30, 19, 68, 27, SH110X_WHITE);
        display.setCursor(46, 22);
        display.print(F("PAUSED"));
        display.setCursor(36, 31);
        display.print(pauseChoice == 0 ? F(">RESUME") : F(" RESUME"));
        display.setCursor(36, 39);
        display.print(pauseChoice == 1 ? F(">MENU") : F(" MENU"));
    } else if (state == LEVEL_CLEAR) {
        display.fillRect(30, 25, 68, 13, SH110X_BLACK);
        display.drawRect(30, 25, 68, 13, SH110X_WHITE);
        display.setCursor(35, 28);
        display.print(F("STAGE CLR!"));
    } else if (state == GAME_OVER) {
        drawHabreGameOver("GAME OVER", score);
    }

    display.display();
}

} // namespace GamePacMan

// ============================================================================
// 2. 2048
// ============================================================================
namespace Game2048 {

constexpr uint8_t N = 4;
constexpr int16_t CELL_W = 29;
constexpr int16_t CELL_H = 13;
constexpr int16_t GAP_X = 2;
constexpr int16_t GAP_Y = 1;
constexpr int16_t BOARD_X = 3;
constexpr int16_t BOARD_Y = 9;

enum State : uint8_t {
    PLAYING,
    PAUSED,
    GAME_OVER
};

static uint16_t grid[N][N];
static uint32_t score = 0;
static uint32_t bestScore = 0;
static bool won2048 = false;
static bool winBannerShown = false;
static uint32_t winBannerMs = 0;
static State state = PLAYING;
static uint8_t pauseChoice = 0;
static uint32_t centerHoldStartMs = 0;
static bool centerHoldHandled = false;

static void spawnTile() {
    uint8_t emptyR[16], emptyC[16];
    uint8_t count = 0;
    for (uint8_t r = 0; r < N; r++) {
        for (uint8_t c = 0; c < N; c++) {
            if (grid[r][c] == 0) {
                emptyR[count] = r;
                emptyC[count] = c;
                count++;
            }
        }
    }
    if (count == 0) return;
    uint8_t pick = static_cast<uint8_t>(random(count));
    grid[emptyR[pick]][emptyC[pick]] = (random(10) == 0) ? 4 : 2;
}

static bool hasMoves() {
    for (uint8_t r = 0; r < N; r++) {
        for (uint8_t c = 0; c < N; c++) {
            if (grid[r][c] == 0) return true;
            if (r + 1 < N && grid[r][c] == grid[r + 1][c]) return true;
            if (c + 1 < N && grid[r][c] == grid[r][c + 1]) return true;
        }
    }
    return false;
}

static void resetGame() {
    for (uint8_t r = 0; r < N; r++) {
        for (uint8_t c = 0; c < N; c++) {
            grid[r][c] = 0;
        }
    }
    score = 0;
    won2048 = false;
    winBannerShown = false;
    state = PLAYING;
    pauseChoice = 0;
    centerHoldStartMs = 0;
    centerHoldHandled = false;
    spawnTile();
    spawnTile();
}

static bool slideLine(uint16_t line[N], bool& mergedAny) {
    uint16_t compact[N] = {0, 0, 0, 0};
    uint8_t idx = 0;
    for (uint8_t i = 0; i < N; i++) {
        if (line[i] != 0) compact[idx++] = line[i];
    }

    uint16_t out[N] = {0, 0, 0, 0};
    uint8_t outIdx = 0;
    for (uint8_t i = 0; i < idx; i++) {
        if (i + 1 < idx && compact[i] == compact[i + 1]) {
            uint16_t merged = compact[i] * 2;
            out[outIdx++] = merged;
            score += merged;
            if (score > bestScore) bestScore = score;
            if (merged >= 2048 && !won2048) {
                won2048 = true;
                winBannerShown = true;
                winBannerMs = millis();
                sfxPlay(SFX_FANFARE, 4);
            }
            mergedAny = true;
            i++;
        } else {
            out[outIdx++] = compact[i];
        }
    }

    bool changed = false;
    for (uint8_t i = 0; i < N; i++) {
        if (line[i] != out[i]) changed = true;
        line[i] = out[i];
    }
    return changed;
}

static bool moveBoard(int8_t dir) {
    // dir: 0=LEFT, 1=RIGHT, 2=UP, 3=DOWN
    bool moved = false;
    bool mergedAny = false;
    uint16_t line[N];

    for (uint8_t i = 0; i < N; i++) {
        for (uint8_t j = 0; j < N; j++) {
            if (dir == 0) line[j] = grid[i][j];
            else if (dir == 1) line[j] = grid[i][N - 1 - j];
            else if (dir == 2) line[j] = grid[j][i];
            else line[j] = grid[N - 1 - j][i];
        }

        if (slideLine(line, mergedAny)) moved = true;

        for (uint8_t j = 0; j < N; j++) {
            if (dir == 0) grid[i][j] = line[j];
            else if (dir == 1) grid[i][N - 1 - j] = line[j];
            else if (dir == 2) grid[j][i] = line[j];
            else grid[N - 1 - j][i] = line[j];
        }
    }

    if (moved) {
        spawnTile();
        if (mergedAny) sfxPlay(SFX_GOOD, 2);
        else sfxPlay(SFX_UI_CLICK, 1);

        if (!hasMoves()) {
            state = GAME_OVER;
            sfxPlay(SFX_EXPLODE, 4);
        }
    }
    return moved;
}

void start() {
    resetGame();
}

void update(uint32_t now) {
    // Hold CENTER > 600ms anytime returns to menu
    if (btnHeld(B_CENTER)) {
        if (centerHoldStartMs == 0) {
            centerHoldStartMs = now;
            centerHoldHandled = false;
        } else if (!centerHoldHandled && (now - centerHoldStartMs >= 600)) {
            centerHoldHandled = true;
            sfxPlay(SFX_UI_CLICK, 2);
            habreReturnToMenu = true;
            return;
        }
    } else {
        if (centerHoldStartMs != 0 && !centerHoldHandled) {
            // Short release of CENTER
            if (state == PLAYING) {
                pauseChoice = 0;
                state = PAUSED;
                sfxPlay(SFX_UI_CLICK, 2);
            } else if (state == PAUSED) {
                sfxPlay(SFX_UI_CLICK, 2);
                if (pauseChoice == 0) state = PLAYING;
                else if (pauseChoice == 1) resetGame();
                else habreReturnToMenu = true;
            } else if (state == GAME_OVER) {
                sfxPlay(SFX_UI_START, 3);
                resetGame();
            }
        }
        centerHoldStartMs = 0;
        centerHoldHandled = false;
    }

    if (state == PAUSED) {
        if (btnJustPressed(B_UP)) {
            pauseChoice = (pauseChoice == 0) ? 2 : (pauseChoice - 1);
            sfxPlay(SFX_UI_CLICK, 1);
        } else if (btnJustPressed(B_DOWN)) {
            pauseChoice = (pauseChoice + 1) % 3;
            sfxPlay(SFX_UI_CLICK, 1);
        }
        return;
    }

    if (state == GAME_OVER) {
        if (btnJustPressed(B_LEFT)) {
            sfxPlay(SFX_UI_CLICK, 2);
            habreReturnToMenu = true;
        }
        return;
    }

    if (winBannerShown && (now - winBannerMs > 1800)) {
        winBannerShown = false;
    }

    if (btnJustPressed(B_LEFT)) moveBoard(0);
    else if (btnJustPressed(B_RIGHT)) moveBoard(1);
    else if (btnJustPressed(B_UP)) moveBoard(2);
    else if (btnJustPressed(B_DOWN)) moveBoard(3);
}

void render(uint32_t now) {
    (void)now;
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    display.setCursor(2, 0);
    display.printf("S:%lu", (unsigned long)score);
    display.setCursor(66, 0);
    display.printf("B:%lu", (unsigned long)bestScore);

    for (uint8_t r = 0; r < N; r++) {
        for (uint8_t c = 0; c < N; c++) {
            int16_t x = BOARD_X + c * (CELL_W + GAP_X);
            int16_t y = BOARD_Y + r * (CELL_H + GAP_Y);
            uint16_t v = grid[r][c];
            if (v == 0) {
                display.drawRoundRect(x, y, CELL_W, CELL_H, 2, SH110X_WHITE);
            } else {
                bool invert = (v >= 128);
                if (invert) {
                    display.fillRoundRect(x, y, CELL_W, CELL_H, 2, SH110X_WHITE);
                    display.setTextColor(SH110X_BLACK);
                } else {
                    display.drawRoundRect(x, y, CELL_W, CELL_H, 2, SH110X_WHITE);
                    display.setTextColor(SH110X_WHITE);
                }
                char buf[8];
                snprintf(buf, sizeof(buf), "%u", v);
                uint8_t len = strlen(buf);
                int16_t tw = len * 6 - 1;
                int16_t tx = x + (CELL_W - tw) / 2;
                int16_t ty = y + (CELL_H - 7) / 2;
                display.setCursor(tx, ty);
                display.print(buf);
                display.setTextColor(SH110X_WHITE);
            }
        }
    }

    if (winBannerShown && state == PLAYING) {
        display.fillRect(28, 25, 72, 13, SH110X_BLACK);
        display.drawRect(28, 25, 72, 13, SH110X_WHITE);
        display.setCursor(35, 28);
        display.print(F("2048 REACHED!"));
    } else if (state == PAUSED) {
        display.fillRect(28, 15, 72, 36, SH110X_BLACK);
        display.drawRect(28, 15, 72, 36, SH110X_WHITE);
        display.setCursor(46, 18);
        display.print(F("PAUSED"));
        display.setCursor(34, 27);
        display.print(pauseChoice == 0 ? F(">RESUME") : F(" RESUME"));
        display.setCursor(34, 35);
        display.print(pauseChoice == 1 ? F(">RESTART") : F(" RESTART"));
        display.setCursor(34, 43);
        display.print(pauseChoice == 2 ? F(">MENU") : F(" MENU"));
    } else if (state == GAME_OVER) {
        drawHabreGameOver("GAME OVER", score);
    }

    display.display();
}

} // namespace Game2048

// ============================================================================
// 3. MINESWEEPER
// ============================================================================
namespace GameMinesweeper {

constexpr int8_t COLS = 12;
constexpr int8_t ROWS = 7;
constexpr int16_t CELL = 8;
constexpr int16_t GRID_X = 16;
constexpr int16_t GRID_Y = 8;
constexpr uint8_t NUM_MINES = 12;

enum State : uint8_t {
    PLAYING,
    WON,
    GAME_OVER
};

static bool hasMine[ROWS][COLS];
static bool revealed[ROWS][COLS];
static bool flagged[ROWS][COLS];
static uint8_t adjCount[ROWS][COLS];

static int8_t curX = 0;
static int8_t curY = 0;
static bool minesGenerated = false;
static uint8_t flagCount = 0;
static uint16_t revealedCount = 0;
static uint32_t startMs = 0;
static uint32_t endMs = 0;
static State state = PLAYING;

static uint32_t centerHoldStartMs = 0;
static bool centerHoldFlagged = false;

static void placeMines(int8_t safeX, int8_t safeY) {
    uint8_t placed = 0;
    while (placed < NUM_MINES) {
        int8_t rx = static_cast<int8_t>(random(COLS));
        int8_t ry = static_cast<int8_t>(random(ROWS));
        if (hasMine[ry][rx]) continue;
        if (rx == safeX && ry == safeY) continue;
        hasMine[ry][rx] = true;
        placed++;
    }

    for (int8_t y = 0; y < ROWS; y++) {
        for (int8_t x = 0; x < COLS; x++) {
            uint8_t cnt = 0;
            for (int8_t dy = -1; dy <= 1; dy++) {
                for (int8_t dx = -1; dx <= 1; dx++) {
                    if (dx == 0 && dy == 0) continue;
                    int8_t nx = x + dx;
                    int8_t ny = y + dy;
                    if (nx >= 0 && nx < COLS && ny >= 0 && ny < ROWS && hasMine[ny][nx]) {
                        cnt++;
                    }
                }
            }
            adjCount[y][x] = cnt;
        }
    }
    minesGenerated = true;
}

static void floodReveal(int8_t sx, int8_t sy) {
    uint8_t qx[ROWS * COLS];
    uint8_t qy[ROWS * COLS];
    uint8_t head = 0;
    uint8_t tail = 0;

    qx[tail] = static_cast<uint8_t>(sx);
    qy[tail] = static_cast<uint8_t>(sy);
    tail++;

    while (head < tail) {
        int8_t x = static_cast<int8_t>(qx[head]);
        int8_t y = static_cast<int8_t>(qy[head]);
        head++;

        if (revealed[y][x] || flagged[y][x]) continue;
        revealed[y][x] = true;
        revealedCount++;

        if (adjCount[y][x] == 0) {
            for (int8_t dy = -1; dy <= 1; dy++) {
                for (int8_t dx = -1; dx <= 1; dx++) {
                    if (dx == 0 && dy == 0) continue;
                    int8_t nx = x + dx;
                    int8_t ny = y + dy;
                    if (nx >= 0 && nx < COLS && ny >= 0 && ny < ROWS &&
                        !revealed[ny][nx] && !flagged[ny][nx] && !hasMine[ny][nx]) {
                        if (tail < ROWS * COLS) {
                            qx[tail] = static_cast<uint8_t>(nx);
                            qy[tail] = static_cast<uint8_t>(ny);
                            tail++;
                        }
                    }
                }
            }
        }
    }
}

static void resetGame() {
    for (int8_t y = 0; y < ROWS; y++) {
        for (int8_t x = 0; x < COLS; x++) {
            hasMine[y][x] = false;
            revealed[y][x] = false;
            flagged[y][x] = false;
            adjCount[y][x] = 0;
        }
    }
    curX = COLS / 2;
    curY = ROWS / 2;
    minesGenerated = false;
    flagCount = 0;
    revealedCount = 0;
    startMs = millis();
    endMs = startMs;
    state = PLAYING;
    centerHoldStartMs = 0;
    centerHoldFlagged = false;
}

static void revealAtCursor(uint32_t now) {
    if (flagged[curY][curX] || revealed[curY][curX]) return;
    if (!minesGenerated) {
        placeMines(curX, curY);
        startMs = now;
    }

    if (hasMine[curY][curX]) {
        revealed[curY][curX] = true;
        state = GAME_OVER;
        endMs = now;
        sfxPlay(SFX_EXPLODE, 4);
        return;
    }

    floodReveal(curX, curY);
    if (revealedCount >= (uint16_t)(ROWS * COLS - NUM_MINES)) {
        state = WON;
        endMs = now;
        sfxPlay(SFX_FANFARE, 5);
    } else {
        sfxPlay(SFX_UI_CLICK, 1);
    }
}

static void toggleFlagAtCursor() {
    if (revealed[curY][curX]) return;
    if (flagged[curY][curX]) {
        flagged[curY][curX] = false;
        if (flagCount > 0) flagCount--;
    } else {
        flagged[curY][curX] = true;
        flagCount++;
    }
    sfxPlay(SFX_GOOD, 2);
}

void start() {
    resetGame();
}

void update(uint32_t now) {
    if (state != PLAYING) {
        if (btnJustPressed(B_CENTER)) {
            sfxPlay(SFX_UI_START, 3);
            resetGame();
        } else if (btnJustPressed(B_LEFT)) {
            sfxPlay(SFX_UI_CLICK, 2);
            habreReturnToMenu = true;
        }
        return;
    }

    if (btnJustPressed(B_LEFT)) {
        curX = (curX + COLS - 1) % COLS;
        sfxBeep(8, 1);
    } else if (btnJustPressed(B_RIGHT)) {
        curX = (curX + 1) % COLS;
        sfxBeep(8, 1);
    } else if (btnJustPressed(B_UP)) {
        curY = (curY + ROWS - 1) % ROWS;
        sfxBeep(8, 1);
    } else if (btnJustPressed(B_DOWN)) {
        curY = (curY + 1) % ROWS;
        sfxBeep(8, 1);
    }

    if (btnHeld(B_CENTER)) {
        if (centerHoldStartMs == 0) {
            centerHoldStartMs = now;
            centerHoldFlagged = false;
        } else if (!centerHoldFlagged && (now - centerHoldStartMs > 350)) {
            centerHoldFlagged = true;
            toggleFlagAtCursor();
        }
    } else {
        if (centerHoldStartMs != 0 && !centerHoldFlagged) {
            revealAtCursor(now);
        }
        centerHoldStartMs = 0;
        centerHoldFlagged = false;
    }
}

void render(uint32_t now) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    int16_t minesRem = static_cast<int16_t>(NUM_MINES) - static_cast<int16_t>(flagCount);
    uint32_t elapsedSec = ((state == PLAYING ? now : endMs) - startMs) / 1000UL;
    if (elapsedSec > 999) elapsedSec = 999;

    display.setCursor(2, 0);
    display.printf("M:%d", minesRem);
    display.setCursor(44, 0);
    display.print(F("MINES"));
    display.setCursor(92, 0);
    display.printf("T:%03lu", (unsigned long)elapsedSec);

    for (int8_t y = 0; y < ROWS; y++) {
        for (int8_t x = 0; x < COLS; x++) {
            int16_t px = GRID_X + x * CELL;
            int16_t py = GRID_Y + y * CELL;
            bool isCursor = (x == curX && y == curY && state == PLAYING);

            if (!revealed[y][x]) {
                // Unrevealed tile
                display.drawRect(px, py, CELL, CELL, SH110X_WHITE);
                display.fillRect(px + 2, py + 2, CELL - 4, CELL - 4, SH110X_WHITE);
                if (flagged[y][x]) {
                    // Flag icon inside tile (carve black + draw flag)
                    display.fillRect(px + 1, py + 1, CELL - 2, CELL - 2, SH110X_BLACK);
                    display.drawFastVLine(px + 3, py + 2, 4, SH110X_WHITE);
                    display.drawPixel(px + 4, py + 2, SH110X_WHITE);
                    display.drawPixel(px + 4, py + 3, SH110X_WHITE);
                } else if (state == GAME_OVER && hasMine[y][x]) {
                    display.fillRect(px + 1, py + 1, CELL - 2, CELL - 2, SH110X_BLACK);
                    display.fillCircle(px + 4, py + 4, 2, SH110X_WHITE);
                }
            } else {
                display.drawRect(px, py, CELL, CELL, SH110X_WHITE);
                if (hasMine[y][x]) {
                    display.fillRect(px + 1, py + 1, CELL - 2, CELL - 2, SH110X_WHITE);
                    display.drawPixel(px + 3, py + 3, SH110X_BLACK);
                    display.drawPixel(px + 4, py + 4, SH110X_BLACK);
                } else if (adjCount[y][x] > 0) {
                    display.setCursor(px + 2, py + 1);
                    display.print(adjCount[y][x]);
                }
            }

            if (isCursor && ((now / 180) & 1) == 0) {
                display.drawRect(px + 1, py + 1, CELL - 2, CELL - 2, SH110X_BLACK);
                display.drawRect(px, py, CELL, CELL, SH110X_WHITE);
            }
        }
    }

    if (state == WON || state == GAME_OVER) {
        drawHabreGameOver(state == WON ? "YOU WIN!" : "BOOM!", elapsedSec);
    }

    display.display();
}

} // namespace GameMinesweeper

// ============================================================================
// 4. MAZE ESCAPE (FOG OF WAR)
// ============================================================================
namespace GameMazeEscape {

constexpr int8_t GRID_W = 25;
constexpr int8_t GRID_H = 11;
constexpr int8_t TILE = 5;
constexpr int8_t MAZE_X = 1;
constexpr int8_t MAZE_Y = 9;

enum State : uint8_t {
    PLAYING,
    LEVEL_CLEAR
};

static char maze[GRID_H][GRID_W + 1];
static int8_t playerX = 1;
static int8_t playerY = 1;
static int8_t exitX = GRID_W - 2;
static int8_t exitY = GRID_H - 2;
static uint8_t level = 1;
static State state = PLAYING;
static uint32_t stateTimerMs = 0;
static uint32_t sonarEndMs = 0;
static uint32_t centerHoldStartMs = 0;
static bool centerHoldHandled = false;

static void generateMaze() {
    for (int8_t y = 0; y < GRID_H; y++) {
        for (int8_t x = 0; x < GRID_W; x++) {
            maze[y][x] = '#';
        }
        maze[y][GRID_W] = '\0';
    }

    // Iterative recursive backtracker on odd coordinates
    int8_t stackX[128];
    int8_t stackY[128];
    int16_t sp = 0;

    int8_t sx = 1;
    int8_t sy = 1;
    maze[sy][sx] = ' ';
    stackX[sp] = sx;
    stackY[sp] = sy;
    sp++;

    const int8_t DX[4] = {2, 0, -2, 0};
    const int8_t DY[4] = {0, 2, 0, -2};

    while (sp > 0) {
        int8_t cx = stackX[sp - 1];
        int8_t cy = stackY[sp - 1];

        int8_t dirs[4];
        uint8_t dcount = 0;
        for (int8_t d = 0; d < 4; d++) {
            int8_t nx = cx + DX[d];
            int8_t ny = cy + DY[d];
            if (nx > 0 && nx < GRID_W - 1 && ny > 0 && ny < GRID_H - 1 && maze[ny][nx] == '#') {
                dirs[dcount++] = d;
            }
        }

        if (dcount == 0) {
            sp--;
        } else {
            int8_t pick = dirs[random(dcount)];
            int8_t nx = cx + DX[pick];
            int8_t ny = cy + DY[pick];
            maze[cy + DY[pick] / 2][cx + DX[pick] / 2] = ' ';
            maze[ny][nx] = ' ';
            if (sp < 128) {
                stackX[sp] = nx;
                stackY[sp] = ny;
                sp++;
            }
        }
    }

    playerX = 1;
    playerY = 1;
    exitX = GRID_W - 2;
    exitY = GRID_H - 2;
    maze[exitY][exitX] = 'E';
}

static void startLevel() {
    generateMaze();
    state = PLAYING;
    sonarEndMs = 0;
    centerHoldStartMs = 0;
    centerHoldHandled = false;
}

void start() {
    level = 1;
    startLevel();
}

void update(uint32_t now) {
    // Hold CENTER > 600ms anytime exits to menu
    if (btnHeld(B_CENTER)) {
        if (centerHoldStartMs == 0) {
            centerHoldStartMs = now;
            centerHoldHandled = false;
        } else if (!centerHoldHandled && (now - centerHoldStartMs >= 600)) {
            centerHoldHandled = true;
            sfxPlay(SFX_UI_CLICK, 2);
            habreReturnToMenu = true;
            return;
        }
    } else {
        if (centerHoldStartMs != 0 && !centerHoldHandled) {
            if (state == PLAYING) {
                sonarEndMs = now + 600;
                sfxPlay(SFX_GOOD, 2);
            } else if (state == LEVEL_CLEAR) {
                level++;
                startLevel();
                sfxPlay(SFX_UI_START, 3);
            }
        }
        centerHoldStartMs = 0;
        centerHoldHandled = false;
    }

    if (state == LEVEL_CLEAR) {
        if (btnJustPressed(B_LEFT)) {
            sfxPlay(SFX_UI_CLICK, 2);
            habreReturnToMenu = true;
            return;
        }
        if (now - stateTimerMs >= 1400) {
            level++;
            startLevel();
        }
        return;
    }

    int8_t nx = playerX;
    int8_t ny = playerY;
    if (btnJustPressed(B_LEFT)) nx--;
    else if (btnJustPressed(B_RIGHT)) nx++;
    else if (btnJustPressed(B_UP)) ny--;
    else if (btnJustPressed(B_DOWN)) ny++;

    if ((nx != playerX || ny != playerY) &&
        nx >= 0 && nx < GRID_W && ny >= 0 && ny < GRID_H &&
        maze[ny][nx] != '#') {
        playerX = nx;
        playerY = ny;
        sfxBeep(10, 1);

        if (playerX == exitX && playerY == exitY) {
            state = LEVEL_CLEAR;
            stateTimerMs = now;
            sfxPlay(SFX_FANFARE, 5);
        }
    }
}

void render(uint32_t now) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);

    bool sonarActive = (sonarEndMs > now);
    int8_t radius = sonarActive ? 6 : 3;
    int16_t r2 = radius * radius;

    display.setCursor(0, 0);
    display.printf("MAZE L:%u", level);
    display.setCursor(62, 0);
    display.print(sonarActive ? F("SONAR:ON ") : F("C:PING   "));

    for (int8_t y = 0; y < GRID_H; y++) {
        for (int8_t x = 0; x < GRID_W; x++) {
            int16_t dx = x - playerX;
            int16_t dy = y - playerY;
            if (dx * dx + dy * dy > r2) continue;

            int16_t px = MAZE_X + x * TILE;
            int16_t py = MAZE_Y + y * TILE;
            char c = maze[y][x];
            if (c == '#') {
                display.fillRect(px, py, TILE, TILE, SH110X_WHITE);
            } else if (c == 'E') {
                if (((now / 150) & 1) == 0) {
                    display.drawRect(px + 1, py + 1, TILE - 2, TILE - 2, SH110X_WHITE);
                } else {
                    display.fillRect(px + 1, py + 1, TILE - 2, TILE - 2, SH110X_WHITE);
                }
            } else {
                // Subtle floor dot inside visible fog radius
                display.drawPixel(px + 2, py + 2, SH110X_WHITE);
            }
        }
    }

    // Player marker
    int16_t pcx = MAZE_X + playerX * TILE + 2;
    int16_t pcy = MAZE_Y + playerY * TILE + 2;
    display.fillCircle(pcx, pcy, 2, SH110X_WHITE);

    if (sonarActive) {
        uint32_t rem = sonarEndMs - now;
        int16_t ringR = static_cast<int16_t>(((600 - rem) * 30) / 600) + 4;
        display.drawCircle(pcx, pcy, ringR, SH110X_WHITE);
    }

    if (state == LEVEL_CLEAR) {
        drawHabreGameOver("ESCAPED!", level);
    }

    display.display();
}

} // namespace GameMazeEscape

// ============================================================================
// MODULE REGISTRATION
// ============================================================================
static const GameEntry PUZZLE_GAMES[4] = {
    {"PAC-MAN",     "PUZZLE", GamePacMan::start,      GamePacMan::update,      GamePacMan::render},
    {"2048",        "PUZZLE", Game2048::start,        Game2048::update,        Game2048::render},
    {"MINESWEEPER", "PUZZLE", GameMinesweeper::start, GameMinesweeper::update, GameMinesweeper::render},
    {"MAZE ESCAPE", "PUZZLE", GameMazeEscape::start,  GameMazeEscape::update,  GameMazeEscape::render}
};

void registerPuzzleGames(const GameEntry*& list, size_t& count) {
    list = PUZZLE_GAMES;
    count = sizeof(PUZZLE_GAMES) / sizeof(PUZZLE_GAMES[0]);
}
