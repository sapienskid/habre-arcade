# HABRE — Red Panda ESP32 Arcade Console

A 100% computational (zero bitmap/audio assets) retro arcade console for the 30-pin **ESP32 (WROOM-32)** with **28 playable games + IMU Spirit-Level Diagnostic**, a procedural Red Panda (*Habre*) mascot, dual-core 1 kHz input/audio, **MPU-6050 tilt controls**, and a real-time **WiFi WebSocket OLED mirror**.

## Hardware Pinout

| Component | ESP32 Pin | Notes |
| :--- | :--- | :--- |
| OLED (`SH1106` 128×64 I2C, `Wire`) | `SDA = GPIO26`, `SCL = GPIO27` | `3V3` power, 400 kHz Fast-Mode I2C (`0x3C`) |
| IMU (`MPU-6050`, `Wire1`) | `SDA = GPIO33`, `SCL = GPIO32` | `3V3` power, 100 kHz I2C (`0x68`) |
| Active Buzzer | `SIG = GPIO21` | Non-blocking 1 ms rhythmic sequencer |
| `LEFT` Button | `GPIO4` | `INPUT_PULLUP` (pressed = `LOW` to `GND`) |
| `UP` Button | `GPIO16` | `INPUT_PULLUP` (pressed = `LOW` to `GND`) |
| `RIGHT` Button | `GPIO17` | `INPUT_PULLUP` (pressed = `LOW` to `GND`) |
| `CENTER` Button | `GPIO18` | `INPUT_PULLUP` (pressed = `LOW` to `GND`) |
| `DOWN` Button | `GPIO19` | `INPUT_PULLUP` (pressed = `LOW` to `GND`) |

## Circuit Diagram

```mermaid
flowchart LR
    subgraph ESP["ESP32 DevKit (30-pin WROOM-32)"]
        P3V3["3V3"]
        PGND["GND"]
        G26["GPIO26 (Wire SDA)"]
        G27["GPIO27 (Wire SCL)"]
        G33["GPIO33 (Wire1 SDA)"]
        G32["GPIO32 (Wire1 SCL)"]
        G21["GPIO21 (Audio)"]
        G4["GPIO4"]
        G16["GPIO16"]
        G17["GPIO17"]
        G18["GPIO18"]
        G19["GPIO19"]
    end

    subgraph OLED["SH1106 128x64 OLED"]
        OVCC["VCC"]
        OGND["GND"]
        OSDA["SDA"]
        OSCL["SCL"]
    end

    subgraph MPU["MPU-6050 IMU"]
        MVCC["VCC"]
        MGND["GND"]
        MSDA["SDA"]
        MSCL["SCL"]
    end

    subgraph BUZ["Active Buzzer"]
        BPOS["+ (SIG)"]
        BNEG["- (GND)"]
    end

    subgraph BTNS["5-Way Tactile D-Pad"]
        BL["LEFT SW"]
        BU["UP SW"]
        BR["RIGHT SW"]
        BC["CENTER SW"]
        BD["DOWN SW"]
    end

    P3V3 --> OVCC & MVCC
    PGND --> OGND & MGND & BNEG
    G26 --> OSDA
    G27 --> OSCL
    G33 --> MSDA
    G32 --> MSCL
    G21 --> BPOS

    G4 --- BL --- PGND
    G16 --- BU --- PGND
    G17 --- BR --- PGND
    G18 --- BC --- PGND
    G19 --- BD --- PGND
```

### ASCII Wiring Reference
```text
                  +-----------------------+
                  |   ESP32 (WROOM-32)    |
                  |                       |
  SH1106 OLED     |                       |     MPU-6050 IMU (Wire1)
  [VCC] ----------| 3V3               3V3 |---------- [VCC]
  [GND] ----------| GND               GND |---------- [GND]
  [SDA] ----------| GPIO26         GPIO33 |---------- [SDA]
  [SCL] ----------| GPIO27         GPIO32 |---------- [SCL]
                  |                       |
  Active Buzzer   |                       |     5-Way Buttons (to common GND)
  [ + ] ----------| GPIO21          GPIO4 |---[LEFT]---+
  [ - ] ----------| GND            GPIO16 |---[UP]-----+
                  |                GPIO17 |---[RIGHT]--+---> GND
                  |                GPIO18 |---[CENTER]-+
                  |                GPIO19 |---[DOWN]---+
                  +-----------------------+
```

## Included Games & Tools (31)
- **Arcade:** Aeroplane Shooter *(tilt + D-pad)*, Tetris, Pong *(tilt + D-pad)*, Breakout *(tilt + D-pad)*, Snake, Asteroids, Lunar Lander *(tilt + D-pad)*, Tron Light Cycles, Space Invaders, Crossy Road, Gyro Maze *(accel + gyro)*
- **Puzzle:** Pac-Man, Diamond Rush (Nokia-style temple chambers), Bomberman, Rogue, Sokoban, 2048, Minesweeper, Maze Escape (Fog of War)
- **Runners & Physics:** Flappy Bird, Chrome Dino, Micro Mario, Heli Cave *(tilt + button)*, Tiny Wings *(tilt-to-dive + D-pad)*, Stack Bloxx
- **Brain, Toys & System:** Simon Says, 5-Lane Rhythm Hero, Conway's Game of Life, IMU Test (2D Spirit Level), Settings (Sound, Tilt, Invert Tilt/OLED, Web Mirror power-save, IMU Calibration)

## Build & Upload (PlatformIO)
```fish
pio run
pio run -t upload
pio device monitor -b 115200
```

## Live Web Mirror
1. Connect to WiFi **`HABRE-ARCADE`** (password: **`habre1234`**).
2. Open **`http://192.168.4.1/`** in any browser to view the live 128×64 OLED stream over WebSocket.
3. Hold **`CENTER` for > 850 ms** (or `LEFT + RIGHT` for 500 ms) anytime to pause or return to the HABRE menu.
4. Toggle **`WEB MIRROR: OFF`** in **Settings** when playing on battery to save ~60–80 mA.
