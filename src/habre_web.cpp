#include "habre_web.h"
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <string.h>

static AsyncWebServer server(80);
static AsyncWebSocket ws("/ws");
static uint32_t lastWsFrameMs = 0;
static bool webServerStarted = false;
static bool webActive = false;
static uint8_t prevFrame[1024];
static bool hasPrevFrame = false;

static const char HABRE_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>HABRE Arcade • Live Console</title>
<style>
  :root{--bg:#0f0b0a;--panel:#1a1311;--border:#382823;--accent:#e85d35;--text:#f5ebe0;--muted:#a8968a}
  *{box-sizing:border-box;margin:0;padding:0}
  body{background:radial-gradient(circle at top,#221613 0%,var(--bg) 65%);color:var(--text);
       font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif;min-height:100vh;
       display:flex;flex-direction:column;align-items:center;justify-content:center;padding:24px}
  .shell{width:100%;max-width:1180px;display:grid;grid-template-columns:minmax(0,1fr) 290px;
         gap:24px;align-items:start}
  @media(max-width:920px){.shell{grid-template-columns:1fr;max-width:780px}}
  .stage{background:var(--panel);border:2px solid var(--border);border-radius:18px;padding:22px;
         box-shadow:0 20px 50px rgba(0,0,0,.55);display:flex;flex-direction:column;gap:16px}
  .topbar{display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:12px}
  .brand{display:flex;align-items:center;gap:12px}
  .brand h1{font-size:1.35rem;letter-spacing:.12em;color:var(--accent);line-height:1.1}
  .brand p{font-size:.82rem;color:var(--muted);margin-top:2px}
  .pill{display:inline-flex;align-items:center;gap:8px;padding:6px 12px;border-radius:999px;
        background:#120d0c;border:1px solid var(--border);font-size:.8rem;font-weight:600}
  .dot{width:8px;height:8px;border-radius:50%;background:#f7b267}
  .dot.ok{background:#6ee7b7;box-shadow:0 0 8px #6ee7b7}
  .screen-wrap{background:#050505;border:4px solid #2b201c;border-radius:12px;padding:12px;
               box-shadow:inset 0 0 28px rgba(0,0,0,.9)}
  canvas{width:100%;height:auto;aspect-ratio:2/1;display:block;background:#000;
         image-rendering:pixelated;image-rendering:crisp-edges;border-radius:4px}
  .toolbar{display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:12px}
  .stats{display:flex;gap:16px;font-size:.84rem;color:var(--muted);font-variant-numeric:tabular-nums}
  .actions{display:flex;flex-wrap:wrap;gap:8px}
  button,select{background:#261c19;color:var(--text);border:1px solid var(--border);border-radius:8px;
                padding:7px 12px;font-size:.82rem;cursor:pointer;transition:.15s}
  button:hover,select:hover{border-color:var(--accent)}
  .side{background:var(--panel);border:2px solid var(--border);border-radius:18px;padding:20px;
        display:flex;flex-direction:column;gap:18px;box-shadow:0 20px 50px rgba(0,0,0,.45)}
  .side h2{font-size:.92rem;letter-spacing:.08em;text-transform:uppercase;color:var(--accent);
           border-bottom:1px solid var(--border);padding-bottom:8px}
  .keys{display:flex;flex-direction:column;gap:10px;font-size:.86rem}
  .krow{display:flex;justify-content:space-between;align-items:center;gap:10px}
  .kbd{background:#120d0c;border:1px solid var(--border);border-radius:6px;padding:3px 8px;
       font-family:monospace;font-size:.8rem;color:#ffd6ba;white-space:nowrap}
  .note{font-size:.8rem;line-height:1.5;color:var(--muted);background:#140f0e;
        border:1px solid var(--border);border-radius:10px;padding:12px}
</style>
</head>
<body>
<div class="shell">
  <main class="stage">
    <div class="topbar">
      <div class="brand">
        <svg width="38" height="38" viewBox="0 0 32 32" aria-hidden="true">
          <polygon points="4,13 6,3 13,8" fill="#e85d35"/>
          <polygon points="28,13 26,3 19,8" fill="#e85d35"/>
          <rect x="4" y="7" width="24" height="19" rx="8" fill="#e85d35"/>
          <rect x="8" y="13" width="5" height="6" rx="2" fill="#1a1311"/>
          <rect x="19" y="13" width="5" height="6" rx="2" fill="#1a1311"/>
          <circle cx="10.5" cy="15.5" r="1.2" fill="#fff"/>
          <circle cx="21.5" cy="15.5" r="1.2" fill="#fff"/>
          <ellipse cx="16" cy="21" rx="5" ry="3.5" fill="#fff3e6"/>
          <polygon points="14,19.5 18,19.5 16,22" fill="#1a1311"/>
        </svg>
        <div>
          <h1>HABRE ARCADE</h1>
          <p>Red Panda ESP32 &bull; Real-Time 128&times;64 Mirror</p>
        </div>
      </div>
      <div class="pill"><span id="dot" class="dot"></span><span id="status">Connecting...</span></div>
    </div>

    <div class="screen-wrap" id="wrap">
      <canvas id="oled" width="128" height="64"></canvas>
    </div>

    <div class="toolbar">
      <div class="stats">
        <span id="fps">0 FPS</span>
        <span>128 &times; 64 (1-bit)</span>
      </div>
      <div class="actions">
        <select id="theme" aria-label="Display color theme">
          <option value="255,248,240">OLED White</option>
          <option value="255,145,77">Habre Orange</option>
          <option value="110,231,183">Phosphor Green</option>
          <option value="125,211,252">Ice Blue</option>
        </select>
        <button id="snap" type="button">Snapshot PNG</button>
        <button id="fs" type="button">Fullscreen</button>
      </div>
    </div>
  </main>

  <aside class="side">
    <h2>Hardware Controls</h2>
    <div class="keys">
      <div class="krow"><span>Move / Steer</span><span class="kbd">UP DN L R</span></div>
      <div class="krow"><span>Action / Select</span><span class="kbd">CENTER</span></div>
      <div class="krow"><span>Pause (in-game)</span><span class="kbd">CENTER</span></div>
      <div class="krow"><span>Exit to Menu</span><span class="kbd">Hold L + R</span></div>
    </div>
    <h2>About Habre</h2>
    <div class="note">
      Every pixel on this screen is streamed live from the ESP32&rsquo;s 1,024-byte SH1106 framebuffer over WebSocket at ~25 FPS.
    </div>
  </aside>
</div>

<script>
const canvas = document.getElementById('oled');
const ctx = canvas.getContext('2d');
const img = ctx.createImageData(128, 64);
const statusEl = document.getElementById('status');
const dotEl = document.getElementById('dot');
const fpsEl = document.getElementById('fps');
const themeEl = document.getElementById('theme');
let rgb = [255, 248, 240];
let frames = 0;

themeEl.addEventListener('change', () => {
  rgb = themeEl.value.split(',').map(Number);
});

document.getElementById('snap').addEventListener('click', () => {
  const out = document.createElement('canvas');
  out.width = 512; out.height = 256;
  const octx = out.getContext('2d');
  octx.imageSmoothingEnabled = false;
  octx.drawImage(canvas, 0, 0, 512, 256);
  const a = document.createElement('a');
  a.download = 'habre-snap.png';
  a.href = out.toDataURL('image/png');
  a.click();
});

document.getElementById('fs').addEventListener('click', () => {
  const w = document.getElementById('wrap');
  if (!document.fullscreenElement) w.requestFullscreen?.();
  else document.exitFullscreen?.();
});

setInterval(() => {
  fpsEl.textContent = frames + ' FPS';
  frames = 0;
}, 1000);

function connect() {
  const ws = new WebSocket('ws://' + location.host + '/ws');
  ws.binaryType = 'arraybuffer';
  ws.onopen = () => {
    statusEl.textContent = 'Live Connected';
    dotEl.className = 'dot ok';
  };
  ws.onclose = () => {
    statusEl.textContent = 'Reconnecting...';
    dotEl.className = 'dot';
    setTimeout(connect, 1000);
  };
  ws.onmessage = (ev) => {
    const buf = new Uint8Array(ev.data);
    if (buf.length !== 1024) return;
    const d = img.data;
    const r = rgb[0], g = rgb[1], bCol = rgb[2];
    for (let page = 0; page < 8; page++) {
      const pageBase = page * 128;
      for (let x = 0; x < 128; x++) {
        const b = buf[pageBase + x];
        for (let bit = 0; bit < 8; bit++) {
          const y = page * 8 + bit;
          const idx = (y * 128 + x) * 4;
          const on = (b >> bit) & 1;
          d[idx]     = on ? r : 0;
          d[idx + 1] = on ? g : 0;
          d[idx + 2] = on ? bCol : 0;
          d[idx + 3] = 255;
        }
      }
    }
    ctx.putImageData(img, 0, 0);
    frames++;
  };
}
connect();
</script>
</body>
</html>)rawliteral";

void habreWebInit() {
    habreWebSetEnabled(true);
}

void habreWebSetEnabled(bool enabled) {
    if (enabled == webActive) return;
    webActive = enabled;
    hasPrevFrame = false;
    if (enabled) {
        WiFi.mode(WIFI_AP);
        WiFi.softAP("HABRE-ARCADE", "habre1234");
        IPAddress ip = WiFi.softAPIP();
        if (!webServerStarted) {
            ws.onEvent([](AsyncWebSocket*, AsyncWebSocketClient*, AwsEventType type, void*, uint8_t*, size_t) {
                if (type == WS_EVT_CONNECT) {
                    hasPrevFrame = false;
                    Serial.println(F("Web client connected"));
                }
            });
            server.addHandler(&ws);
            server.on("/", HTTP_GET, [](AsyncWebServerRequest* req) {
                req->send(200, "text/html", HABRE_HTML);
            });
            server.begin();
            webServerStarted = true;
        }
        Serial.printf("Web Mirror AP ON: SSID=HABRE-ARCADE  URL=http://%s/\n",
                      ip.toString().c_str());
    } else {
        if (webServerStarted) {
            ws.closeAll();
            WiFi.softAPdisconnect(true);
            WiFi.mode(WIFI_OFF);
        }
        Serial.println(F("Web Mirror AP OFF (battery save)"));
    }
}

bool habreWebHasClients() {
    return webActive && ws.count() > 0;
}

void habreWebBroadcastFrame(const uint8_t* buffer1024) {
    if (!webActive || !buffer1024 || ws.count() == 0) return;
    uint32_t now = millis();
    if (now - lastWsFrameMs < 40) return;
    if (!ws.availableForWriteAll()) return;
    if (hasPrevFrame && memcmp(prevFrame, buffer1024, 1024) == 0 && (now - lastWsFrameMs < 1000)) {
        return; // Skip identical frame to save WiFi TX power
    }
    memcpy(prevFrame, buffer1024, 1024);
    hasPrevFrame = true;
    lastWsFrameMs = now;
    ws.binaryAll(const_cast<uint8_t*>(buffer1024), 1024);
    ws.cleanupClients();
}
