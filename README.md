# HABRE — Red Panda ESP32 Arcade Console

A 100% computational (zero bitmap/audio assets) retro arcade console for the 30-pin **ESP32 (WROOM-32)** with **28 playable games**, a procedural Red Panda (*Habre*) mascot, dual-core 1 kHz input/audio, and a real-time **WiFi WebSocket OLED mirror**.

## Hardware Pinout
| Component | Pin | Notes |
| :--- | :--- | :--- |
| OLED (`SH1106` 128×64 I2C) | `SDA = GPIO26`, `SCL = GPIO27` | 3.3V, 400 kHz Fast-Mode I2C |
| Active Buzzer | `GPIO21` | Non-blocking 1 ms rhythmic sequencer |
| `LEFT` Button | `GPIO4` | `INPUT_PULLUP` (pressed = `LOW`) |
| `UP` Button | `GPIO16` | `INPUT_PULLUP` (pressed = `LOW`) |
| `RIGHT` Button | `GPIO17` | `INPUT_PULLUP` (pressed = `LOW`) |
| `CENTER` Button | `GPIO18` | `INPUT_PULLUP` (pressed = `LOW`) |
| `DOWN` Button | `GPIO19` | `INPUT_PULLUP` (pressed = `LOW`) |

## Included Games (28)
- **Arcade:** Aeroplane Shooter, Tetris, Pong, Breakout, Snake, Asteroids, Lunar Lander, Tron Light Cycles, Space Invaders, Crossy Road
- **Puzzle:** Pac-Man, Diamond Rush (Nokia-style temple chambers), Bomberman, Rogue, Sokoban, 2048, Minesweeper, Maze Escape (Fog of War)
- **Runners & Physics:** Flappy Bird, Chrome Dino, Micro Mario, Heli Cave, Tiny Wings, Stack Bloxx
- **Brain & Toys:** Simon Says, 5-Lane Rhythm Hero, Conway's Game of Life

*(Note: 27 from the full procedural catalog + Aeroplane Shooter = 28 total.)*

## Build & Upload (PlatformIO)
```fish
pio run
pio run -t upload
pio device monitor -b 115200
```

## Live Web Mirror
1. Connect to WiFi **`HABRE-ARCADE`** (password: **`habre1234`**).
2. Open **`http://192.168.4.1/`** in any browser to view the live 128×64 OLED stream over WebSocket.
3. Hold **`LEFT + RIGHT`** for 500 ms anytime to return to the HABRE launcher menu.
