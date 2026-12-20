/*
  ESP8266 TFT MEDIA STUDIO V4 WEB UI (V3.1 FIRMWARE CORE)
  Board: NodeMCU ESP8266
  Display: ST7735 128x160

  MODULES:
  01. Image Studio
  02. Video Studio (now up to 30 FPS via WebSocket streaming)
  03. Display Control Centre
  04. Text & Graphics Studio
  05. Media Library (browser-side)
  06. System Diagnostics

  Hardware:
  CS   = GPIO5
  DC   = GPIO4
  RST  = GPIO16
  SCK  = GPIO14
  MOSI = GPIO13

  Existing endpoints preserved:
  /upload
  /frame
  /clear

  NEW: WebSocket stream on port 81
  Requires library: "WebSockets" by Markus Sattler (Links2004)
*/

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <WebSocketsServer.h>   // NEW
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>

extern "C" {
  #include "user_interface.h"   // NEW (CPU frequency control)
}

// ==========================================
// 1. CONFIGURATION
// ==========================================

#include "secrets.h"

#define TFT_CS 5
#define TFT_DC 4
#define TFT_RST 16

#define TFT_WIDTH 128
#define TFT_HEIGHT 160

#define TOTAL_PIXELS 20480
#define EXPECTED_BYTES 40960

#define SERIAL_BAUD 115200

Adafruit_ST7735 tft(TFT_CS, TFT_DC, TFT_RST);
ESP8266WebServer server(80);
WebSocketsServer webSocket(81);   // NEW

// ==========================================
// 2. SYSTEM STATE
// ==========================================

uint16_t pixelBuffer[128];

uint32_t receivedBytes = 0;
uint32_t displayedPixels = 0;
uint32_t successfulFrames = 0;
uint32_t failedFrames = 0;
uint32_t totalCommands = 0;

uint16_t bufferCount = 0;

uint8_t pendingByte = 0;

bool hasPendingByte = false;
bool writeActive = false;
bool uploadOK = false;
bool invalidUpload = false;

uint8_t displayRotation = 0;

unsigned long bootTime = 0;
unsigned long lastActivity = 0;

String lastCommand = "SYSTEM START";
String lastError = "NONE";

// NEW: streaming state
uint8_t wsFrameMode = 0;          // 0 = idle, 1 = RGB565, 2 = RGB332
uint32_t wsFrameExpected = 0;
uint16_t rgb332Table[256];        // RGB332 -> RGB565 lookup

// ==========================================
// 3. RGB565 UTILITIES
// ==========================================

uint16_t makeColor(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) |
         ((g & 0xFC) << 3) |
         (b >> 3);
}

uint16_t parseColor(String value) {
  value.trim();

  if (value.startsWith("#")) {
    value.remove(0, 1);
  }

  uint32_t color = strtoul(value.c_str(), nullptr, 16);

  if (value.length() == 6) {
    return makeColor(
      (color >> 16) & 255,
      (color >> 8) & 255,
      color & 255
    );
  }

  return (uint16_t)color;
}

void recordCommand(String command) {
  lastCommand = command;
  lastActivity = millis();
  totalCommands++;

  Serial.print("[COMMAND] ");
  Serial.println(command);
}

// NEW: build RGB332 -> RGB565 lookup table
void buildColorTable() {
  for (int i = 0; i < 256; i++) {
    uint8_t r = (i >> 5) & 7;
    uint8_t g = (i >> 2) & 7;
    uint8_t b = i & 3;

    rgb332Table[i] = makeColor(
      (r * 255) / 7,
      (g * 255) / 7,
      (b * 255) / 3
    );
  }
}

// ==========================================
// 4. HTML DASHBOARD
// ==========================================

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>TFT Media Studio V4</title>

<style>
:root {
  --bg:#0b1019;
  --panel:#151e2c;
  --panel2:#1d293b;
  --border:#2a394f;
  --text:#eef3fa;
  --muted:#8d9bb0;
  --blue:#5289f5;
  --green:#35cb91;
  --red:#ed626e;
}

* { box-sizing:border-box; }

body {
  margin:0;
  background:var(--bg);
  color:var(--text);
  font-family:Arial,sans-serif;
}

button,input,select,textarea {
  font:inherit;
}

button {
  border:0;
  border-radius:8px;
  background:var(--blue);
  color:white;
  padding:12px;
  cursor:pointer;
  font-weight:600;
}

button:disabled { opacity:.45; }

.secondary { background:#344359; }
.danger { background:#a94350; }
.success { background:#16865f; }

header {
  padding:20px;
  background:#111a28;
  border-bottom:1px solid var(--border);
  position:sticky;
  top:0;
  z-index:5;
}

.header-row {
  max-width:1100px;
  margin:auto;
  display:flex;
  justify-content:space-between;
  align-items:center;
  gap:10px;
}

.brand {
  font-size:20px;
  font-weight:bold;
  letter-spacing:1px;
}

.brand small {
  display:block;
  color:var(--muted);
  font-size:11px;
  margin-top:5px;
}

.connection {
  font-size:12px;
  color:var(--green);
}

.layout {
  max-width:1100px;
  margin:auto;
  padding:18px;
  display:grid;
  grid-template-columns:1fr;
  gap:18px;
}

nav {
  display:flex;
  flex-direction:column;
  gap:7px;
}

.nav-btn {
  text-align:left;
  background:transparent;
  border:1px solid transparent;
  color:#aab8cc;
}

.nav-btn.active {
  background:#1c2c45;
  border-color:#35547e;
  color:white;
}

main { min-width:0; }

.section { display:none; }
.section.active { display:block; }

.card {
  background:var(--panel);
  border:1px solid var(--border);
  border-radius:12px;
  padding:17px;
  margin-bottom:15px;
}

h2 { font-size:21px; margin:0 0 7px; }
h3 { font-size:16px; margin:0 0 13px; }

.muted {
  color:var(--muted);
  font-size:13px;
  line-height:1.5;
}

.grid {
  display:grid;
  grid-template-columns:repeat(2,minmax(0,1fr));
  gap:10px;
}

.grid3 {
  display:grid;
  grid-template-columns:repeat(3,minmax(0,1fr));
  gap:10px;
}

.stat {
  background:var(--panel2);
  border-radius:9px;
  padding:13px;
}

.stat strong {
  display:block;
  font-size:20px;
  margin-bottom:5px;
}

.stat span {
  font-size:11px;
  color:var(--muted);
}

input,select,textarea {
  width:100%;
  background:#253348;
  border:1px solid #3a4b63;
  border-radius:8px;
  color:white;
  padding:11px;
  margin:7px 0;
}

input[type=file] { font-size:12px; }
input[type=color] { height:43px; padding:4px; }

label {
  display:block;
  color:#aab8cc;
  font-size:12px;
  margin-top:10px;
}

.actions {
  display:grid;
  grid-template-columns:repeat(2,1fr);
  gap:9px;
  margin-top:10px;
}

.preview {
  background:#05080d;
  border:1px solid var(--border);
  border-radius:10px;
  min-height:190px;
  display:flex;
  justify-content:center;
  align-items:center;
  overflow:hidden;
  margin-top:12px;
}

.preview img,.preview video {
  max-width:100%;
  max-height:300px;
  display:none;
}

.progress {
  height:8px;
  background:#303c50;
  border-radius:20px;
  overflow:hidden;
  margin:12px 0;
}

#progressBar {
  height:100%;
  width:0;
  background:var(--green);
}

.status {
  font-size:12px;
  color:#b6c4d8;
  overflow-wrap:anywhere;
  margin-top:10px;
}

.log {
  background:#080d14;
  padding:12px;
  border-radius:8px;
  font-family:monospace;
  font-size:11px;
  max-height:230px;
  overflow:auto;
  line-height:1.8;
}

.log-entry { color:#9cabc0; }
.log-entry.error { color:#ff7783; }
.log-entry.success { color:#4bd6a0; }

.library-item {
  padding:10px;
  background:var(--panel2);
  border-radius:8px;
  margin-top:7px;
  font-size:12px;
}

.range-row {
  display:flex;
  align-items:center;
  gap:10px;
}

.range-row input { flex:1; }

@media(max-width:700px) {
  .layout { grid-template-columns:1fr; }
  nav {
    display:grid;
    grid-template-columns:repeat(2,1fr);
  }
  .nav-btn { font-size:12px; }
  .grid3 { grid-template-columns:repeat(2,1fr); }
}

/* TFT MEDIA STUDIO V4 navigation shell */
.layout{max-width:1440px;grid-template-columns:235px minmax(0,1fr);align-items:start;gap:20px}
.sidebar{position:sticky;top:88px;max-height:calc(100vh - 105px);overflow-y:auto;display:flex;flex-direction:column;gap:5px;padding:12px;background:var(--panel);border:1px solid var(--border);border-radius:13px}
.nav-group{display:flex;flex-direction:column;gap:3px;margin-top:12px}
.nav-group>span{font-size:10px;letter-spacing:1.5px;font-weight:700;color:#71839c;padding:8px 10px 4px}
.nav-btn{font-size:12px;padding:9px 11px;border-radius:7px}
.nav-btn.active{background:#1c3554;border-color:#35547e;color:#fff}
.section{display:none}.section.active{display:block}
.preview{height:min(42vh,380px)}
.preview img,.preview video{max-width:100%;max-height:100%;object-fit:contain}
@media(max-width:850px){.layout{grid-template-columns:1fr}.sidebar{position:relative;top:auto;max-height:none;display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:5px}.nav-group{margin-top:4px}.nav-group>span{grid-column:1/-1}}
@media(max-width:520px){.sidebar{grid-template-columns:1fr 1fr}.nav-btn{font-size:11px;padding:9px 7px}.grid3{grid-template-columns:repeat(2,minmax(0,1fr))}}
</style>
</head>

<body>

<header>
<div class="header-row">
  <div class="brand">
    TFT MEDIA STUDIO
    <small>ESP8266 CONTROL INTERFACE · V4 UI</small>
  </div>
  <div class="connection" id="connection">● CHECKING</div>
</div>
</header>

<div class="layout">

<nav class="sidebar" aria-label="Main navigation">
  <button class="nav-btn active" data-page="dashboard">⌂ &nbsp; Dashboard</button>
  <div class="nav-group"><span>MEDIA</span>
    <button class="nav-btn" data-page="image">Image Studio</button>
    <button class="nav-btn" data-page="video">Video Studio</button>
    <button class="nav-btn" data-page="animation">Animation Studio</button>
    <button class="nav-btn" data-page="library">Media Library</button>
  </div>
  <div class="nav-group"><span>CREATIVE</span>
    <button class="nav-btn" data-page="pixelart">Pixel Art</button>
    <button class="nav-btn" data-page="drawing">Live Drawing</button>
    <button class="nav-btn" data-page="graphics">Text Studio</button>
    <button class="nav-btn" data-page="effects">Visual Effects</button>
  </div>
  <div class="nav-group"><span>DISPLAY</span>
    <button class="nav-btn" data-page="display">Display Control</button>
    <button class="nav-btn" data-page="calibration">Screen Calibration</button>
    <button class="nav-btn" data-page="widgets">Widgets</button>
    <button class="nav-btn" data-page="remote">Remote Control</button>
  </div>
  <div class="nav-group"><span>SYSTEM</span>
    <button class="nav-btn" data-page="terminal">Terminal</button>
    <button class="nav-btn" data-page="diagnostics">Diagnostics</button>
    <button class="nav-btn" data-page="network">Network</button>
    <button class="nav-btn" data-page="configuration">Configuration</button>
  </div>
  <div class="nav-group"><span>ABOUT</span>
    <button class="nav-btn" data-page="firmware">Firmware Information</button>
  </div>
</nav>

<main>

<!-- DASHBOARD -->

<section class="section active" id="dashboard">
<div class="card">
<h2>System Dashboard</h2>
<p class="muted">Central control interface for your wireless TFT display.</p>

<div class="grid3">
  <div class="stat">
    <strong id="dashStatus">--</strong>
    <span>Connection</span>
  </div>
  <div class="stat">
    <strong>128×160</strong>
    <span>Resolution</span>
  </div>
  <div class="stat">
    <strong>RGB565</strong>
    <span>Pixel format</span>
  </div>
  <div class="stat">
    <strong id="dashHeap">--</strong>
    <span>Free RAM</span>
  </div>
  <div class="stat">
    <strong id="dashUptime">--</strong>
    <span>Uptime</span>
  </div>
  <div class="stat">
    <strong id="dashFrames">0</strong>
    <span>Successful frames</span>
  </div>
</div>
</div>

<div class="card">
<h3>Quick Controls</h3>
<div class="actions">
<button onclick="command('clear')">CLEAR DISPLAY</button>
<button onclick="pattern('colorbars')">COLOUR TEST</button>
<button onclick="pattern('checker')">CHECKERBOARD</button>
<button onclick="pattern('grid')">GRID TEST</button>
</div>
</div>

<div class="card">
<h3>Recent Activity</h3>
<div id="recentLog" class="log">Waiting for activity...</div>
</div>
</section>

<!-- IMAGE STUDIO -->

<section class="section" id="image">
<div class="card">
<h2>Image Studio</h2>
<p class="muted">Browser-side image processing and RGB565 transmission.</p>

<input type="file" id="imageFile" accept="image/*">

<div class="preview">
<img id="imagePreview">
<span id="imagePlaceholder" class="muted">IMAGE PREVIEW</span>
</div>

<label>Image fitting</label>
<select id="fit">
<option value="contain">Contain</option>
<option value="cover">Crop / Cover</option>
<option value="stretch">Stretch</option>
</select>

<label>Brightness</label>
<input type="range" id="brightness" min="0" max="200" value="100">

<label>Contrast</label>
<input type="range" id="contrast" min="0" max="200" value="100">

<select id="filter" style="display:none"><option value="none" selected>Original</option></select>

<div class="actions">
<button onclick="sendImage()">SEND TO TFT</button>
<button class="secondary" onclick="resetImage()">RESET FILTERS</button>
</div>
</div>
</section>

<!-- VIDEO STUDIO -->

<section class="section" id="video">
<div class="card">
<h2>Video Studio</h2>
<p class="muted">Browser-decoded video with wireless frame streaming. 10 FPS and above use a WebSocket stream; 30 FPS needs Turbo colour (RGB332) and a strong Wi-Fi signal.</p>

<input type="file" id="videoFile" accept="video/*">

<div class="preview">
<video id="videoPlayer" controls playsinline></video>
</div>

<label>Brightness <span id="videoBrightnessValue">100%</span></label>
<input type="range" id="videoBrightness" min="0" max="200" value="100">

<label>Contrast <span id="videoContrastValue">100%</span></label>
<input type="range" id="videoContrast" min="0" max="200" value="100">

<label>Playback FPS</label>
<select id="fps">
<option value="1">1 FPS</option>
<option value="2">2 FPS</option>
<option value="3" selected>3 FPS</option>
<option value="4">4 FPS</option>
<option value="5">5 FPS</option>
<option value="10">10 FPS</option>
<option value="15">15 FPS</option>
<option value="20">20 FPS</option>
<option value="25">25 FPS</option>
<option value="30">30 FPS</option>
</select>

<label>Colour mode</label>
<select id="colorMode">
<option value="auto" selected>Auto (Turbo RGB332 at 15 FPS and above)</option>
<option value="565">Full colour RGB565</option>
<option value="332">Turbo RGB332 (half bandwidth)</option>
</select>

<label>Playback speed</label>
<select id="speed">
<option value="0.25">0.25×</option>
<option value="0.5">0.5×</option>
<option value="1" selected>1×</option>
<option value="1.5">1.5×</option>
<option value="2">2×</option>
</select>

<label>
<input type="checkbox" id="loop" checked style="width:auto">
 Loop playback
</label>

<div class="actions">
<button onclick="playVideo()">PLAY</button>
<button class="secondary" onclick="pauseVideo()">PAUSE</button>
<button class="secondary" onclick="stopVideo()">STOP</button>
<button class="secondary" onclick="stepFrame()">NEXT FRAME</button>
</div>

<p id="videoStatus" class="status">No video loaded.</p>
</div>
</section>

<!-- DISPLAY CONTROL -->

<section class="section" id="display">
<div class="card">
<h2>Display Control Centre</h2>
<p class="muted">Hardware-level screen controls and diagnostics.</p>

<label>Screen rotation</label>
<select id="rotation">
<option value="0">0°</option>
<option value="1">90°</option>
<option value="2">180°</option>
<option value="3">270°</option>
</select>

<button onclick="setRotation()">APPLY ROTATION</button>

<div class="actions">
<button onclick="command('clear')">CLEAR SCREEN</button>
<button onclick="pattern('white')">WHITE SCREEN</button>
<button onclick="pattern('black')">BLACK SCREEN</button>
<button onclick="pattern('red')">RED SCREEN</button>
<button onclick="pattern('green')">GREEN SCREEN</button>
<button onclick="pattern('blue')">BLUE SCREEN</button>
<button onclick="pattern('colorbars')">COLOUR BARS</button>
<button onclick="pattern('checker')">CHECKERBOARD</button>
<button onclick="pattern('grid')">GRID</button>
<button onclick="pattern('gradient')">GRADIENT</button>
</div>

<p class="muted">Backlight brightness control requires a separately accessible backlight control connection. It is not available through the ST7735 commands alone.</p>
</div>
</section>

<!-- GRAPHICS -->

<section class="section" id="graphics">
<div class="card">
<h2>Text Studio</h2>
<p class="muted">Render text and geometric primitives directly on the TFT.</p>

<label>Text</label>
<input id="textValue" maxlength="100" value="HELLO WORLD">

<div class="grid">
<div>
<label>X position</label>
<input id="textX" type="number" value="5">
</div>
<div>
<label>Y position</label>
<input id="textY" type="number" value="20">
</div>
</div>

<label>Font size</label>
<select id="textSize">
<option value="1">Small</option>
<option value="2" selected>Medium</option>
<option value="3">Large</option>
<option value="4">Extra large</option>
</select>

<div class="grid">
<div>
<label>Text colour</label>
<input type="color" id="textColor" value="#ffffff">
</div>
<div>
<label>Background colour</label>
<input type="color" id="bgColor" value="#000000">
</div>
</div>

<div class="actions">
<button onclick="drawText()">DRAW TEXT</button>
<button class="secondary" onclick="command('clear')">CLEAR</button>
</div>
</div>

<div class="card">
<h3>Shape Renderer</h3>

<label>Shape</label>
<select id="shapeType">
<option value="rect">Rectangle</option>
<option value="fillrect">Filled rectangle</option>
<option value="circle">Circle</option>
<option value="fillcircle">Filled circle</option>
<option value="line">Line</option>
</select>

<div class="grid">
<div><label>X</label><input id="shapeX" type="number" value="10"></div>
<div><label>Y</label><input id="shapeY" type="number" value="10"></div>
<div><label>Width / X2</label><input id="shapeW" type="number" value="80"></div>
<div><label>Height / Y2</label><input id="shapeH" type="number" value="60"></div>
</div>

<label>Shape colour</label>
<input type="color" id="shapeColor" value="#00aaff">

<button onclick="drawShape()">DRAW SHAPE</button>
</div>

<div class="card">
<h3>Built-in Graphics</h3>
<div class="actions">
<button onclick="drawDemo('loading')">LOADING SCREEN</button>
<button onclick="drawDemo('bars')">PROGRESS BARS</button>
<button onclick="drawDemo('target')">TARGET PATTERN</button>
</div>
</div>
</section>

<!-- LIBRARY -->

<section class="section" id="library">
<div class="card">
<h2>Media Library</h2>
<p class="muted">Browser-side recent media history. Files are not stored in ESP8266 flash.</p>
<div id="libraryList">No recent media.</div>
<button class="danger" onclick="clearLibrary()">CLEAR HISTORY</button>
</div>
</section>

<!-- DIAGNOSTICS -->

<section class="section" id="diagnostics">
<div class="card">
<h2>System Diagnostics</h2>

<div class="grid">
<div class="stat"><strong id="diagHeap">--</strong><span>Free heap (bytes)</span></div>
<div class="stat"><strong id="diagRSSI">--</strong><span>Wi-Fi RSSI</span></div>
<div class="stat"><strong id="diagUptime">--</strong><span>Uptime</span></div>
<div class="stat"><strong id="diagFrames">--</strong><span>Successful frames</span></div>
<div class="stat"><strong id="diagFailed">--</strong><span>Failed frames</span></div>
<div class="stat"><strong id="diagCommands">--</strong><span>Commands</span></div>
</div>
</div>

<div class="card">
<h3>Firmware Information</h3>
<div id="firmwareInfo" class="log">Loading...</div>
</div>

<div class="card">
<h3>Activity Log</h3>
<div id="activityLog" class="log"></div>
<button class="secondary" onclick="clearLogs()">CLEAR LOG</button>
</div>
</section>

<!-- ANIMATION STUDIO -->
<section class="section" id="animation">
  <div class="card"><h2>Animation Studio</h2><p class="muted">Animation import and playback workspace. Frame streaming uses the existing video pipeline.</p>
    <label>Animation file (GIF / video)</label><input type="file" accept="image/gif,video/*" id="animationFile">
    <p class="status">GIF decoding and frame-by-frame TFT transfer are not implemented in this firmware build. Use Video Studio for supported video playback.</p>
    <button class="secondary" onclick="document.querySelector('[data-page=video]').click()">OPEN VIDEO STUDIO</button>
  </div>
</section>

<!-- PIXEL ART -->
<section class="section" id="pixelart">
  <div class="card"><h2>Pixel Art</h2><p class="muted">128 × 160 pixel workspace. Local browser editor preview.</p>
    <div class="grid"><div><label>Canvas colour</label><input type="color" id="pixelColor" value="#35cb91"></div><div><label>Brush size</label><select id="pixelBrush"><option>1</option><option>2</option><option>3</option><option>5</option></select></div></div>
    <canvas id="pixelCanvas" width="128" height="160" style="width:min(100%,256px);height:auto;image-rendering:pixelated;background:#000;border:1px solid var(--border);touch-action:none"></canvas>
    <div class="actions"><button onclick="clearPixelCanvas()">CLEAR CANVAS</button><button class="secondary" onclick="downloadPixelCanvas()">EXPORT PNG</button></div>
    <p class="status">Editor preview only. TFT transfer is not wired to the current firmware API.</p>
  </div>
</section>

<!-- LIVE DRAWING -->
<section class="section" id="drawing">
  <div class="card"><h2>Live Drawing</h2><p class="muted">Touch or draw with your mouse on a 128 × 160 workspace.</p>
    <div class="grid"><div><label>Brush colour</label><input type="color" id="drawColor" value="#00aaff"></div><div><label>Brush width</label><input type="range" id="drawWidth" min="1" max="12" value="3"></div></div>
    <canvas id="drawCanvas" width="128" height="160" style="width:min(100%,256px);height:auto;image-rendering:pixelated;background:#000;border:1px solid var(--border);touch-action:none"></canvas>
    <div class="actions"><button onclick="clearDrawCanvas()">CLEAR</button><button class="secondary" onclick="downloadDrawCanvas()">EXPORT PNG</button></div>
    <p class="status">Local drawing preview. Live TFT streaming requires a new binary frame endpoint.</p>
  </div>
</section>

<!-- VISUAL EFFECTS -->
<section class="section" id="effects">
  <div class="card"><h2>Visual Effects</h2><p class="muted">Built-in display test patterns currently supported by firmware.</p>
    <div class="actions"><button onclick="pattern('colorbars')">COLOUR BARS</button><button onclick="pattern('checker')">CHECKERBOARD</button><button onclick="pattern('grid')">GRID</button><button onclick="pattern('gradient')">GRADIENT</button></div>
    <p class="status">Animated effects such as plasma, rain, fire and CRT require additional rendering code and are not enabled in this build.</p>
  </div>
</section>

<!-- SCREEN CALIBRATION -->
<section class="section" id="calibration">
  <div class="card"><h2>Screen Calibration</h2><p class="muted">Rotation and colour test patterns for the ST7735 panel.</p>
    <label>Panel rotation</label><select id="calRotation"><option value="0">0°</option><option value="1">90°</option><option value="2">180°</option><option value="3">270°</option></select>
    <button onclick="command('rotation',{value:document.getElementById('calRotation').value})">APPLY ROTATION</button>
    <div class="actions"><button onclick="pattern('white')">WHITE</button><button onclick="pattern('black')">BLACK</button><button onclick="pattern('red')">RED</button><button onclick="pattern('green')">GREEN</button><button onclick="pattern('blue')">BLUE</button><button onclick="pattern('colorbars')">COLOUR BARS</button></div>
    <p class="muted">Backlight brightness cannot be changed in software unless the TFT backlight pin is connected to a controllable GPIO/transistor circuit.</p>
  </div>
</section>

<!-- WIDGETS -->
<section class="section" id="widgets">
  <div class="card"><h2>Widgets</h2><p class="muted">Browser-side status widgets. These do not continuously render to the TFT.</p>
    <div class="grid"><div class="stat"><strong id="widgetClock">--:--:--</strong><span>LOCAL TIME</span></div><div class="stat"><strong id="widgetConnection">CHECKING</strong><span>DEVICE LINK</span></div><div class="stat"><strong id="widgetHeap">--</strong><span>FREE HEAP</span></div><div class="stat"><strong id="widgetRSSI">--</strong><span>WI-FI RSSI</span></div></div>
  </div>
</section>

<!-- REMOTE CONTROL -->
<section class="section" id="remote">
  <div class="card"><h2>Remote Control</h2><p class="muted">Quick commands sent to the ESP8266.</p>
    <div class="actions"><button onclick="command('clear')">CLEAR DISPLAY</button><button onclick="pattern('colorbars')">COLOUR TEST</button><button onclick="command('rotation',{value:0})">ROTATE 0°</button><button onclick="command('rotation',{value:1})">ROTATE 90°</button><button onclick="command('rotation',{value:2})">ROTATE 180°</button><button onclick="command('rotation',{value:3})">ROTATE 270°</button></div>
  </div>
</section>

<!-- TERMINAL -->
<section class="section" id="terminal">
  <div class="card"><h2>Terminal</h2><p class="muted">Restricted command console. Supported: help, clear, pattern colorbars/checker/grid/gradient, rotate 0/90/180/270, status.</p>
    <input id="terminalInput" placeholder="Enter command, e.g. rotate 90" autocomplete="off">
    <button onclick="runTerminal()">EXECUTE</button><div id="terminalOutput" class="log" style="margin-top:12px">TFT MEDIA STUDIO TERMINAL · READY</div>
  </div>
</section>

<!-- NETWORK -->
<section class="section" id="network">
  <div class="card"><h2>Network</h2><p class="muted">Live network details reported by the ESP8266.</p><div id="networkInfo" class="log">Waiting for device...</div><button class="secondary" onclick="refreshStatus()">REFRESH NETWORK</button></div>
</section>

<!-- CONFIGURATION -->
<section class="section" id="configuration">
  <div class="card"><h2>Configuration</h2><p class="muted">Current firmware configuration. Hardware and Wi-Fi settings remain compile-time constants in this build.</p>
    <div class="log">Board: NodeMCU ESP8266
Display: ST7735 · 128 × 160
SPI: SCK GPIO14 · MOSI GPIO13
TFT: CS GPIO5 · DC GPIO4 · RST GPIO16
HTTP: Port 80
WebSocket: Port 81
Pixel formats: RGB565 / RGB332</div>
    <p class="status">Editable Wi-Fi setup, persistent preferences and firmware upload are not implemented in this build.</p>
  </div>
</section>

<!-- FIRMWARE INFORMATION -->
<section class="section" id="firmware">
  <div class="card"><h2>Firmware Information</h2><div id="firmwareDetails" class="log">Loading device information...</div></div>
  <div class="card"><h3>Hardware</h3><div class="log">ESP8266 NodeMCU
ST7735 TFT · 128 × 160
CS: GPIO5 | DC: GPIO4 | RST: GPIO16
SCK: GPIO14 | MOSI: GPIO13
HTTP server: 80 | WebSocket: 81</div></div>
</section>

<div class="card">
<div class="progress"><div id="progressBar"></div></div>
<div id="globalStatus" class="status">System ready.</div>
</div>

</main>
</div>

<script>

// ==========================================
// DASHBOARD NAVIGATION
// ==========================================

const navButtons = document.querySelectorAll(".nav-btn");

navButtons.forEach(button => {
  button.onclick = () => {
    navButtons.forEach(b => b.classList.remove("active"));
    button.classList.add("active");

    document.querySelectorAll(".section")
      .forEach(s => s.classList.remove("active"));

    document.getElementById(button.dataset.page)
      .classList.add("active");
  };
});


// ==========================================
// ACTIVITY LOGGER
// ==========================================

let logs = [];

function log(message, type = "info") {
  const time = new Date().toLocaleTimeString();

  logs.unshift({time, message, type});
  logs = logs.slice(0, 60);

  renderLogs();

  document.getElementById("globalStatus").textContent =
    message;
}

function renderLogs() {
  const html = logs.map(entry =>
    `<div class="log-entry ${entry.type}">[${entry.time}] ${escapeHTML(entry.message)}</div>`
  ).join("");

  document.getElementById("activityLog").innerHTML =
    html || "No events";

  document.getElementById("recentLog").innerHTML =
    html.slice(0, 1800) || "No events";
}

function escapeHTML(value) {
  return String(value).replace(/[&<>"']/g, c => ({
    "&":"&amp;",
    "<":"&lt;",
    ">":"&gt;",
    '"':"&quot;",
    "'":"&#39;"
  })[c]);
}

function clearLogs() {
  logs = [];
  renderLogs();
}

// ==========================================
// API COMMANDS
// ==========================================

async function api(path) {
  const response = await fetch(path);

  const text = await response.text();

  if (!response.ok) throw new Error(text);

  return text;
}

async function command(op, extra = {}) {
  try {
    const params = new URLSearchParams({op, ...extra});

    await api("/cmd?" + params.toString());

    log("Command executed: " + op, "success");

  } catch(error) {
    log("Command failed: " + error.message, "error");
  }
}

function pattern(type) {
  command("pattern", {type});
}

function setRotation() {
  command("rotation", {
    value:document.getElementById("rotation").value
  });
}

// ==========================================
// IMAGE STUDIO
// ==========================================

const imageFile = document.getElementById("imageFile");
const imagePreview = document.getElementById("imagePreview");

let selectedImage = null;
let imageURL = null;

imageFile.onchange = () => {
  selectedImage = imageFile.files[0];

  if (!selectedImage) return;

  if (imageURL) URL.revokeObjectURL(imageURL);

  imageURL = URL.createObjectURL(selectedImage);
  imagePreview.src = imageURL;
  imagePreview.style.display = "block";

  document.getElementById("imagePlaceholder").style.display = "none";

  saveMedia(selectedImage.name, "Image");

  log("Image selected: " + selectedImage.name, "success");
};

const canvas = document.createElement("canvas");
canvas.width = 128;
canvas.height = 160;

// 0 = portrait (128x160), 1 = landscape (160x128).
let activeDisplayRotation = 0;
let videoOrientationReady = Promise.resolve();

const ctx = canvas.getContext("2d", {
  willReadFrequently:true
});

// NEW: optional mode parameter ("565" default, "332" for turbo streaming)
function imageToRGB565(source, mode = "565") {
  const isVideo = !!source.videoWidth;
  const fit = isVideo ? "contain" : document.getElementById("fit").value;
  const targetW = canvas.width;
  const targetH = canvas.height;

  ctx.fillStyle = "#000";
  ctx.fillRect(0, 0, targetW, targetH);

  const sw = source.naturalWidth || source.videoWidth;
  const sh = source.naturalHeight || source.videoHeight;

  if (!sw || !sh) throw new Error("Invalid image dimensions");

  if (fit === "stretch") {
    ctx.drawImage(source, 0, 0, targetW, targetH);
  } else {
    const scale = fit === "cover"
      ? Math.max(targetW/sw, targetH/sh)
      : Math.min(targetW/sw, targetH/sh);

    const w = sw * scale;
    const h = sh * scale;

    ctx.drawImage(source, (targetW-w)/2, (targetH-h)/2, w, h);
  }

  const brightness =
    Number(document.getElementById(isVideo ? "videoBrightness" : "brightness").value);

  const contrast =
    Number(document.getElementById(isVideo ? "videoContrast" : "contrast").value);

  const filter =
    document.getElementById("filter").value;

  const pixels = ctx.getImageData(0,0,targetW,targetH);
  const d = pixels.data;

  const factor =
    (259 * (contrast + 255)) /
    (255 * (259 - contrast));

  for(let i=0; i<d.length; i+=4) {
    let r = d[i];
    let g = d[i+1];
    let b = d[i+2];

    r = factor * (r-128) + 128;
    g = factor * (g-128) + 128;
    b = factor * (b-128) + 128;

    r *= brightness/100;
    g *= brightness/100;
    b *= brightness/100;

    if(filter === "grayscale") {
      const gray = 0.299*r + 0.587*g + 0.114*b;
      r = g = b = gray;
    }

    if(filter === "invert") {
      r = 255-r;
      g = 255-g;
      b = 255-b;
    }

    if(filter === "sepia") {
      const nr = .393*r + .769*g + .189*b;
      const ng = .349*r + .686*g + .168*b;
      const nb = .272*r + .534*g + .131*b;

      r = nr;
      g = ng;
      b = nb;
    }

    d[i] = Math.max(0,Math.min(255,r));
    d[i+1] = Math.max(0,Math.min(255,g));
    d[i+2] = Math.max(0,Math.min(255,b));
  }

  ctx.putImageData(pixels,0,0);

  // NEW: RGB332 output (1 byte per pixel, 20480 bytes)
  if(mode === "332") {
    const out = new Uint8Array(20480);
    let q = 0;

    for(let i=0; i<d.length; i+=4) {
      out[q++] =
        (d[i] & 0xE0) |
        ((d[i+1] & 0xE0) >> 3) |
        (d[i+2] >> 6);
    }

    return out;
  }

  const output = new Uint8Array(40960);

  let p=0;

  for(let i=0; i<d.length; i+=4) {
    const color =
      ((d[i]>>3)<<11) |
      ((d[i+1]>>2)<<5) |
      (d[i+2]>>3);

    output[p++] = color & 255;
    output[p++] = color >> 8;
  }

  return output;
}

async function sendRGB(endpoint, data, field) {
  const form = new FormData();

  form.append(
    field,
    new Blob([data], {type:"application/octet-stream"}),
    "frame.rgb565"
  );

  const xhr = new XMLHttpRequest();

  xhr.open("POST",endpoint);
  xhr.timeout = 20000;

  xhr.upload.onprogress = e => {
    if(e.lengthComputable) {
      document.getElementById("progressBar").style.width =
        (e.loaded/e.total*100)+"%";
    }
  };

  return new Promise((resolve,reject) => {
    xhr.onload = () => {
      if(xhr.status >= 200 && xhr.status < 300) {
        resolve(xhr.responseText);
      } else {
        reject(new Error(xhr.responseText || "Upload failed"));
      }
    };

    xhr.onerror = () => reject(new Error("Network error"));
    xhr.ontimeout = () => reject(new Error("Timeout"));

    xhr.send(form);
  });
}

// ==========================================
// NEW: WEBSOCKET FAST STREAM
// ==========================================

let ws = null;

function ensureWS() {
  if(ws && ws.readyState === WebSocket.OPEN) {
    return Promise.resolve(ws);
  }

  return new Promise((resolve,reject) => {
    try { if(ws) ws.close(); } catch(e) {}

    const sock = new WebSocket("ws://" + location.hostname + ":81/");
    sock.binaryType = "arraybuffer";

    const timer = setTimeout(() => {
      try { sock.close(); } catch(e) {}
      reject(new Error("WebSocket timeout"));
    }, 4000);

    sock.onopen = () => {
      clearTimeout(timer);
      ws = sock;
      resolve(sock);
    };

    sock.onerror = () => {
      clearTimeout(timer);
      reject(new Error("WebSocket error"));
    };

    sock.onclose = () => {
      if(ws === sock) ws = null;
    };
  });
}

// A frame is a text header followed by 4096-byte binary chunks
function sendWSFrame(data, mode) {
  ws.send(mode === "332" ? "F332" : "F565");

  for(let o = 0; o < data.length; o += 4096) {
    ws.send(data.subarray(o, o + 4096));
  }
}

async function sendImage() {
  if(!selectedImage) {
    log("Select an image first", "error");
    return;
  }

  try {
    log("Processing image...");

    const img = new Image();
    img.src = imageURL;

    await img.decode();

    const data = imageToRGB565(img);

    await sendRGB("/upload",data,"image");

    document.getElementById("progressBar").style.width = "100%";

    log("Image successfully rendered on TFT", "success");

  } catch(error) {
    log("Image error: "+error.message,"error");
  }
}

function resetImage() {
  document.getElementById("brightness").value = 100;
  document.getElementById("contrast").value = 100;
  document.getElementById("filter").value = "none";
  document.getElementById("fit").value = "contain";

  log("Image settings reset");
}

// ==========================================
// VIDEO STUDIO
// ==========================================

const video = document.getElementById("videoPlayer");
["videoBrightness","videoContrast"].forEach(id => {
  document.getElementById(id).addEventListener("input", e => {
    document.getElementById(id+"Value").textContent = e.target.value+"%";
  });
});

let videoURL = null;
let playbackActive = false;

async function setVideoAutoRotation() {
  if (!video.videoWidth || !video.videoHeight) return;

  // Match the TFT orientation to the video's orientation.
  const wantsLandscape = video.videoWidth > video.videoHeight;
  const nextRotation = wantsLandscape ? 1 : 0;

  if (nextRotation !== activeDisplayRotation) {
    await api("/cmd?op=rotation&value=" + nextRotation);
    activeDisplayRotation = nextRotation;
    log("TFT auto-rotated to " + (wantsLandscape ? "landscape" : "portrait"), "success");
  }

  canvas.width = activeDisplayRotation === 1 ? 160 : 128;
  canvas.height = activeDisplayRotation === 1 ? 128 : 160;
}

video.addEventListener("loadedmetadata", () => {
  videoOrientationReady = setVideoAutoRotation().catch(error => {
    log("Automatic rotation failed: " + error.message, "error");
  });
});
let playbackPaused = false;
let videoGeneration = 0;
let frameBusy = false;
let lastFrameTime = -1;

// NEW: measured FPS counter
let sentCount = 0;
let fpsStamp = 0;
let measuredFps = 0;

document.getElementById("videoFile").onchange = e => {
  const file = e.target.files[0];
  if(!file) return;

  stopVideo();

  if(videoURL) URL.revokeObjectURL(videoURL);

  videoURL = URL.createObjectURL(file);

  video.src = videoURL;
  video.style.display = "block";

  saveMedia(file.name,"Video");

  document.getElementById("videoStatus").textContent =
    "Loaded: " + file.name;

  log("Video loaded: "+file.name,"success");
};

function wait(ms) {
  return new Promise(resolve=>setTimeout(resolve,ms));
}

// NEW: resolve colour mode from the selector and FPS
function resolveColorMode(fps) {
  const m = document.getElementById("colorMode").value;
  if(m === "auto") return fps >= 15 ? "332" : "565";
  return m;
}

async function playVideo() {
  if(!video.src) {
    log("Select a video first","error");
    return;
  }

  if(frameBusy || playbackActive) return;

  try {
    await videoOrientationReady;
    await setVideoAutoRotation();

    // NEW: open the fast stream before playback if needed
    if(Number(document.getElementById("fps").value) >= 10) {
      await ensureWS();
    }

    await video.play();

    video.playbackRate =
      Number(document.getElementById("speed").value);

    playbackActive = true;
    playbackPaused = false;

    sentCount = 0;
    fpsStamp = performance.now();

    const generation = ++videoGeneration;

    log("Video playback started","success");

    playbackLoop(generation);

  } catch(error) {
    log("Video playback error: "+error.message,"error");
  }
}

async function playbackLoop(generation) {
  while(playbackActive && generation===videoGeneration) {

    if(playbackPaused) {
      await wait(100);
      continue;
    }

    if(video.ended) {
      if(document.getElementById("loop").checked) {
        video.currentTime=0;
        await video.play();
      } else {
        playbackActive=false;
        log("Video finished","success");
        break;
      }
    }

    if(video.readyState<2) {
      await wait(50);
      continue;
    }

    const fps=Number(document.getElementById("fps").value);
    const useWS = fps >= 10;   // NEW

    // NEW: backpressure - skip capturing while the socket is backed up
    if(useWS) {
      if(!ws || ws.readyState !== WebSocket.OPEN) {
        try { await ensureWS(); }
        catch(error) {
          playbackActive=false;
          video.pause();
          log("Stream connection failed: "+error.message,"error");
          break;
        }
      }

      if(ws.bufferedAmount > 8192) {
        await wait(3);
        continue;
      }
    }

    const start=performance.now();

    try {
      frameBusy=true;

      if(useWS) {
        const mode = resolveColorMode(fps);
        const frame = imageToRGB565(video, mode);
        sendWSFrame(frame, mode);
      } else {
        const frame=imageToRGB565(video);
        await sendRGB("/frame",frame,"frame");
      }

      frameBusy=false;

      lastFrameTime=video.currentTime;

      // NEW: measured FPS
      sentCount++;
      const now = performance.now();
      if(now - fpsStamp >= 1000) {
        measuredFps = sentCount * 1000 / (now - fpsStamp);
        sentCount = 0;
        fpsStamp = now;
      }

      document.getElementById("videoStatus").textContent =
        "Playing: "+video.currentTime.toFixed(1)+
        " / "+video.duration.toFixed(1)+" seconds"+
        (measuredFps ? " · ~"+measuredFps.toFixed(1)+" FPS sent" : "");

    } catch(error) {
      frameBusy=false;
      playbackActive=false;
      video.pause();

      log("Video transmission error: "+error.message,"error");
      break;
    }

    const delay=Math.max(
      0,
      1000/fps-(performance.now()-start)
    );

    await wait(delay);
  }
}

function pauseVideo() {
  playbackPaused=true;
  video.pause();

  log("Video paused");
}

function stopVideo() {
  playbackActive=false;
  playbackPaused=false;
  videoGeneration++;

  video.pause();

  if(video.src) video.currentTime=0;

  log("Video stopped");
}

async function stepFrame() {
  if(!video.src || frameBusy) return;

  await videoOrientationReady;
  await setVideoAutoRotation();
  pauseVideo();

  try {
    video.currentTime=Math.min(
      video.duration || 0,
      video.currentTime+1/30
    );

    await new Promise(resolve => {
      video.addEventListener("seeked",resolve,{once:true});
    });

    const data=imageToRGB565(video);

    frameBusy=true;
    await sendRGB("/frame",data,"frame");
    frameBusy=false;

    log("Single frame transmitted","success");

  } catch(error) {
    frameBusy=false;
    log("Frame step failed: "+error.message,"error");
  }
}

// ==========================================
// TEXT STUDIO
// ==========================================

function colorHex(id) {
  return document.getElementById(id).value.substring(1);
}

async function drawText() {
  const params = new URLSearchParams({
    text:document.getElementById("textValue").value,
    x:document.getElementById("textX").value,
    y:document.getElementById("textY").value,
    size:document.getElementById("textSize").value,
    fg:colorHex("textColor"),
    bg:colorHex("bgColor")
  });

  try {
    await api("/text?"+params);
    log("Text rendered successfully","success");
  } catch(error) {
    log("Text error: "+error.message,"error");
  }
}

// ==========================================
// GRAPHICS STUDIO
// ==========================================

async function drawShape() {
  const params = new URLSearchParams({
    type:document.getElementById("shapeType").value,
    x:document.getElementById("shapeX").value,
    y:document.getElementById("shapeY").value,
    w:document.getElementById("shapeW").value,
    h:document.getElementById("shapeH").value,
    color:colorHex("shapeColor")
  });

  try {
    await api("/shape?"+params);
    log("Shape rendered","success");
  } catch(error) {
    log("Shape error: "+error.message,"error");
  }
}

function drawDemo(type) {
  command("demo",{type});
}

// ==========================================
// MEDIA LIBRARY
// ==========================================

function saveMedia(name,type) {
  let items=[];

  try {
    items=JSON.parse(localStorage.getItem("tftMedia")||"[]");
  } catch(e) {}

  items.unshift({
    name,
    type,
    date:new Date().toLocaleString()
  });

  items=items.slice(0,30);

  localStorage.setItem("tftMedia",JSON.stringify(items));

  renderLibrary();
}

function renderLibrary() {
  let items=[];

  try {
    items=JSON.parse(localStorage.getItem("tftMedia")||"[]");
  } catch(e) {}

  document.getElementById("libraryList").innerHTML =
    items.length
      ? items.map(item =>
          `<div class="library-item">
            <b>${escapeHTML(item.name)}</b>
            <br>${escapeHTML(item.type)} · ${escapeHTML(item.date)}
          </div>`
        ).join("")
      : "No recent media.";
}

function clearLibrary() {
  localStorage.removeItem("tftMedia");
  renderLibrary();
  log("Media history cleared");
}

// ==========================================
// SYSTEM DIAGNOSTICS
// ==========================================

function formatUptime(ms) {
  const sec=Math.floor(ms/1000);

  const days=Math.floor(sec/86400);
  const hours=Math.floor(sec%86400/3600);
  const minutes=Math.floor(sec%3600/60);

  return days+"d "+hours+"h "+minutes+"m";
}

async function refreshStatus() {
  try {
    const response=await fetch("/api/status");

    if(!response.ok) throw new Error("Offline");

    const s=await response.json();

    document.getElementById("connection").textContent="● ONLINE";
    document.getElementById("dashStatus").textContent="ONLINE";

    document.getElementById("dashHeap").textContent=
      Math.round(s.heap/1024)+" KB";

    document.getElementById("dashUptime").textContent=
      formatUptime(s.uptime);

    document.getElementById("dashFrames").textContent=s.frames;

    document.getElementById("diagHeap").textContent=s.heap;
    document.getElementById("diagRSSI").textContent=s.rssi+" dBm";

    document.getElementById("diagUptime").textContent=
      formatUptime(s.uptime);

    document.getElementById("diagFrames").textContent=s.frames;
    document.getElementById("diagFailed").textContent=s.failed;
    document.getElementById("diagCommands").textContent=s.commands;
    const netText="SSID: "+s.ssid+"\nIP: "+s.ip+"\nRSSI: "+s.rssi+" dBm\nCPU: "+s.cpu+" MHz\nFree heap: "+s.heap+" bytes";
    const net=document.getElementById("networkInfo"); if(net)net.textContent=netText;
    const fw=document.getElementById("firmwareDetails"); if(fw)fw.textContent="TFT MEDIA STUDIO V4 UI\nFirmware core: ESP8266 TFT Media Player V3.1\nChip: ESP8266\nCPU: "+s.cpu+" MHz\nResolution: 128 × 160\nRotation: "+(s.rotation*90)+"°\nWi-Fi: "+s.ssid+"\nIP: "+s.ip;
    const wc=document.getElementById("widgetConnection");if(wc)wc.textContent="ONLINE";
    const wh=document.getElementById("widgetHeap");if(wh)wh.textContent=Math.round(s.heap/1024)+" KB";
    const wr=document.getElementById("widgetRSSI");if(wr)wr.textContent=s.rssi+" dBm";

    document.getElementById("firmwareInfo").textContent=
      "Firmware: TFT MEDIA PLAYER V3.1\n"+
      "Chip: ESP8266\n"+
      "CPU: "+s.cpu+" MHz\n"+
      "Free heap: "+s.heap+" bytes\n"+
      "Wi-Fi: "+s.ssid+"\n"+
      "IP: "+s.ip+"\n"+
      "Rotation: "+s.rotation+"\n"+
      "Last command: "+s.last+"\n"+
      "Last error: "+s.error;

  } catch(error) {
    document.getElementById("connection").textContent="● OFFLINE";
    document.getElementById("dashStatus").textContent="OFFLINE";
  }
}


// ==========================================
// V4 NAVIGATION TOOLS
// ==========================================
function initCanvasEditor(canvasId, colorId, widthId) {
  const c=document.getElementById(canvasId); if(!c) return;
  const g=c.getContext("2d"); g.fillStyle="#000"; g.fillRect(0,0,c.width,c.height);
  let down=false;
  function point(e){const r=c.getBoundingClientRect();return {x:(e.clientX-r.left)*c.width/r.width,y:(e.clientY-r.top)*c.height/r.height};}
  c.addEventListener("pointerdown",e=>{down=true;c.setPointerCapture(e.pointerId);const p=point(e);g.beginPath();g.moveTo(p.x,p.y);g.lineTo(p.x+.01,p.y+.01);g.strokeStyle=document.getElementById(colorId).value;g.lineWidth=Number(document.getElementById(widthId)?.value||1);g.lineCap="square";g.stroke();});
  c.addEventListener("pointermove",e=>{if(!down)return;const p=point(e);g.lineTo(p.x,p.y);g.strokeStyle=document.getElementById(colorId).value;g.lineWidth=Number(document.getElementById(widthId)?.value||1);g.lineCap="square";g.stroke();});
  c.addEventListener("pointerup",()=>down=false);c.addEventListener("pointercancel",()=>down=false);
}
function clearPixelCanvas(){const c=document.getElementById("pixelCanvas");c.getContext("2d").fillStyle="#000";c.getContext("2d").fillRect(0,0,c.width,c.height);}
function clearDrawCanvas(){const c=document.getElementById("drawCanvas");c.getContext("2d").fillStyle="#000";c.getContext("2d").fillRect(0,0,c.width,c.height);}
function downloadCanvas(id,name){const a=document.createElement("a");a.download=name;a.href=document.getElementById(id).toDataURL("image/png");a.click();}
function downloadPixelCanvas(){downloadCanvas("pixelCanvas","tft-pixel-art.png");}
function downloadDrawCanvas(){downloadCanvas("drawCanvas","tft-drawing.png");}
function runTerminal(){
  const input=document.getElementById("terminalInput"), out=document.getElementById("terminalOutput");
  const raw=input.value.trim(), a=raw.toLowerCase().split(/\s+/); if(!raw)return;
  out.textContent += "\n> "+raw;
  if(a[0]==="help"){out.textContent+="\nhelp | clear | pattern colorbars|checker|grid|gradient | rotate 0|90|180|270 | status";return;}
  if(a[0]==="clear"){command("clear");out.textContent+="\nCLEAR sent";return;}
  if(a[0]==="pattern" && ["colorbars","checker","grid","gradient"].includes(a[1])){pattern(a[1]);out.textContent+="\nPattern sent";return;}
  if(a[0]==="rotate" && ["0","90","180","270"].includes(a[1])){command("rotation",{value:String(Number(a[1])/90)});out.textContent+="\nRotation sent";return;}
  if(a[0]==="status"){refreshStatus();out.textContent+="\nStatus refresh requested";return;}
  out.textContent+="\nUnknown or unsupported command. Type help.";
}
document.getElementById("terminalInput")?.addEventListener("keydown",e=>{if(e.key==="Enter")runTerminal();});
initCanvasEditor("pixelCanvas","pixelColor","pixelBrush");
initCanvasEditor("drawCanvas","drawColor","drawWidth");
function updateWidgetClock(){const el=document.getElementById("widgetClock");if(el)el.textContent=new Date().toLocaleTimeString();}
setInterval(updateWidgetClock,1000);updateWidgetClock();

// ==========================================
// INITIALIZATION
// ==========================================

document.querySelectorAll(".section").forEach(s => s.classList.remove("active"));
document.getElementById("dashboard").classList.add("active");
refreshStatus();

setInterval(refreshStatus,2500);

</script>

</body>
</html>
)rawliteral";

// ==========================================
// 5. PIXEL BUFFER
// ==========================================

void flushPixels() {
  if(bufferCount == 0) return;

  tft.writePixels(pixelBuffer,bufferCount);

  displayedPixels += bufferCount;
  bufferCount = 0;
}

// ==========================================
// 6. IMAGE AND VIDEO UPLOAD ENGINE
// ==========================================

void abortWSFrame();

void handleUpload() {
  HTTPUpload& upload = server.upload();

  if(upload.status == UPLOAD_FILE_START) {
    abortWSFrame();

    Serial.println("\n[STREAM] Transfer started");

    receivedBytes=0;
    displayedPixels=0;
    bufferCount=0;

    hasPendingByte=false;
    uploadOK=false;
    invalidUpload=false;

    if(writeActive) {
      tft.endWrite();
      writeActive=false;
    }

    tft.startWrite();

    tft.setAddrWindow(0,0,tft.width(),tft.height());

    writeActive=true;
  }

  else if(upload.status == UPLOAD_FILE_WRITE) {

    for(size_t i=0;i<upload.currentSize;i++) {

      uint8_t value=upload.buf[i];

      receivedBytes++;

      if(receivedBytes>EXPECTED_BYTES) {
        invalidUpload=true;
        continue;
      }

      if(!hasPendingByte) {
        pendingByte=value;
        hasPendingByte=true;
      }

      else {
        uint16_t pixel =
          (uint16_t)pendingByte |
          ((uint16_t)value<<8);

        pixelBuffer[bufferCount++]=pixel;

        hasPendingByte=false;

        if(bufferCount==128) flushPixels();
      }
    }

    yield();
  }

  else if(upload.status == UPLOAD_FILE_END) {

    flushPixels();

    if(writeActive) {
      tft.endWrite();
      writeActive=false;
    }

    uploadOK =
      !invalidUpload &&
      receivedBytes==EXPECTED_BYTES &&
      displayedPixels==TOTAL_PIXELS &&
      !hasPendingByte;

    if(uploadOK) {
      successfulFrames++;
      Serial.println("[PASS] FRAME DISPLAYED");
    }

    else {
      failedFrames++;
      lastError="INVALID FRAME";
      Serial.println("[FAIL] INVALID FRAME");
    }

    Serial.print("Bytes: ");
    Serial.println(receivedBytes);

    Serial.print("Pixels: ");
    Serial.println(displayedPixels);
  }

  else if(upload.status == UPLOAD_FILE_ABORTED) {

    if(writeActive) {
      tft.endWrite();
      writeActive=false;
    }

    uploadOK=false;
    failedFrames++;

    lastError="UPLOAD ABORTED";

    Serial.println("[FAIL] Upload aborted");
  }
}

void sendUploadResponse() {
  if(uploadOK) {
    server.send(200,"text/plain","OK");
  } else {
    server.send(400,"text/plain","Invalid RGB565 frame");
  }
}

// ==========================================
// 6B. NEW: WEBSOCKET FAST STREAM ENGINE
// ==========================================

void abortWSFrame() {
  if(wsFrameMode != 0) {
    if(writeActive) {
      tft.endWrite();
      writeActive = false;
    }

    failedFrames++;
    lastError = "STREAM FRAME INCOMPLETE";
    wsFrameMode = 0;
  }

  yield();
}

void startWSFrame(uint8_t mode) {
  abortWSFrame();

  if(writeActive) {
    tft.endWrite();
    writeActive = false;
  }

  wsFrameMode = mode;
  wsFrameExpected = (mode == 1) ? EXPECTED_BYTES : (EXPECTED_BYTES / 2);

  receivedBytes = 0;
  displayedPixels = 0;
  bufferCount = 0;

  tft.startWrite();

  tft.setAddrWindow(0,0,tft.width(),tft.height());

  writeActive = true;
}

void handleWSData(uint8_t* payload, size_t length) {
  if(wsFrameMode == 0) return;

  if(
    receivedBytes + length > wsFrameExpected ||
    (wsFrameMode == 1 && (length & 1))
  ) {
    abortWSFrame();
    return;
  }

  if(wsFrameMode == 1) {
    for(size_t i = 0; i < length; i += 2) {
      pixelBuffer[bufferCount++] =
        (uint16_t)payload[i] |
        ((uint16_t)payload[i+1] << 8);

      if(bufferCount == 128) flushPixels();
    }
  }

  else {
    for(size_t i = 0; i < length; i++) {
      pixelBuffer[bufferCount++] = rgb332Table[payload[i]];

      if(bufferCount == 128) flushPixels();
    }
  }

  receivedBytes += length;

  if(receivedBytes == wsFrameExpected) {
    flushPixels();

    if(writeActive) {
      tft.endWrite();
      writeActive = false;
    }

    if(displayedPixels == TOTAL_PIXELS) {
      successfulFrames++;
    } else {
      failedFrames++;
      lastError = "INVALID STREAM FRAME";
    }

    wsFrameMode = 0;
  }
}

void webSocketEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length) {

  switch(type) {

    case WStype_CONNECTED:
      recordCommand("STREAM CONNECTED");
      break;

    case WStype_DISCONNECTED:
      abortWSFrame();
      break;

    case WStype_TEXT:
      if(length == 4 && memcmp(payload, "F565", 4) == 0) {
        startWSFrame(1);
      }
      else if(length == 4 && memcmp(payload, "F332", 4) == 0) {
        startWSFrame(2);
      }
      break;

    case WStype_BIN:
      handleWSData(payload, length);
      break;

    default:
      break;
  }
}

// ==========================================
// 7. DISPLAY CONTROL
// ==========================================

void handleClear() {
  tft.fillScreen(ST77XX_BLACK);

  recordCommand("DISPLAY CLEAR");

  server.send(200,"text/plain","Display cleared");
}

void drawPattern(String type) {

  int w=tft.width();
  int h=tft.height();

  if(type=="black") {
    tft.fillScreen(ST77XX_BLACK);
  }

  else if(type=="white") {
    tft.fillScreen(ST77XX_WHITE);
  }

  else if(type=="red") {
    tft.fillScreen(ST77XX_RED);
  }

  else if(type=="green") {
    tft.fillScreen(ST77XX_GREEN);
  }

  else if(type=="blue") {
    tft.fillScreen(ST77XX_BLUE);
  }

  else if(type=="colorbars") {

    int colors[]={
      ST77XX_RED,
      ST77XX_GREEN,
      ST77XX_BLUE,
      ST77XX_WHITE,
      ST77XX_CYAN,
      ST77XX_MAGENTA,
      ST77XX_YELLOW
    };

    int count=7;

    for(int i=0;i<count;i++) {
      int x=i*w/count;
      int next=(i+1)*w/count;

      tft.fillRect(
        x,0,next-x,h,
        colors[i]
      );
    }
  }

  else if(type=="checker") {

    for(int y=0;y<h;y+=10) {
      for(int x=0;x<w;x+=10) {

        bool white=((x/10+y/10)%2)==0;

        tft.fillRect(
          x,y,10,10,
          white?ST77XX_WHITE:ST77XX_BLACK
        );
      }
    }
  }

  else if(type=="grid") {

    tft.fillScreen(ST77XX_BLACK);

    for(int x=0;x<w;x+=8) {
      tft.drawFastVLine(x,0,h,ST77XX_BLUE);
    }

    for(int y=0;y<h;y+=8) {
      tft.drawFastHLine(0,y,w,ST77XX_BLUE);
    }

    tft.drawRect(0,0,w,h,ST77XX_RED);
  }

  else if(type=="gradient") {

    for(int x=0;x<w;x++) {

      uint8_t r=255*x/w;
      uint8_t g=255-r;
      uint8_t b=255*x/w;

      tft.drawFastVLine(
        x,0,h,
        makeColor(r,g,b)
      );
    }
  }
}

void handleCommand() {

  if(!server.hasArg("op")) {
    server.send(400,"text/plain","Missing operation");
    return;
  }

  String op=server.arg("op");

  if(op=="clear") {
    handleClear();
    return;
  }

  if(op=="pattern") {

    drawPattern(server.arg("type"));

    recordCommand("TEST PATTERN: "+server.arg("type"));

    server.send(200,"text/plain","Pattern rendered");
    return;
  }

  if(op=="rotation") {

    int rotation=server.arg("value").toInt();

    if(rotation<0 || rotation>3) {
      server.send(400,"text/plain","Invalid rotation");
      return;
    }

    displayRotation=rotation;

    tft.setRotation(displayRotation);
    tft.fillScreen(ST77XX_BLACK);

    recordCommand("ROTATION "+String(rotation));

    server.send(200,"text/plain","Rotation applied");
    return;
  }

  if(op=="demo") {

    String type=server.arg("type");

    int w=tft.width();
    int h=tft.height();

    tft.fillScreen(ST77XX_BLACK);

    if(type=="loading") {

      tft.setTextColor(ST77XX_WHITE);
      tft.setTextSize(2);
      tft.setCursor(8,20);
      tft.println("LOADING");

      tft.drawRect(8,65,w-16,14,ST77XX_WHITE);

      for(int i=0;i<=w-20;i+=4) {
        tft.fillRect(10,67,i,10,ST77XX_GREEN);
        delay(8);
        yield();
      }

      tft.setTextSize(1);
      tft.setCursor(8,95);
      tft.println("SYSTEM READY");
    }

    else if(type=="bars") {

      for(int i=0;i<5;i++) {
        int y=15+i*27;

        tft.drawRect(8,y,w-16,13,ST77XX_WHITE);

        tft.fillRect(
          10,y+2,
          (w-20)*(i+1)/5,
          9,
          ST77XX_GREEN
        );
      }
    }

    else if(type=="target") {

      int cx=w/2;
      int cy=h/2;

      for(int r=10;r<min(w,h)/2;r+=12) {
        tft.drawCircle(cx,cy,r,ST77XX_CYAN);
      }

      tft.drawFastHLine(0,cy,w,ST77XX_RED);
      tft.drawFastVLine(cx,0,h,ST77XX_RED);
    }

    recordCommand("GRAPHICS DEMO: "+type);

    server.send(200,"text/plain","Demo rendered");
    return;
  }

  server.send(400,"text/plain","Unknown operation");
}

// ==========================================
// 8. TEXT RENDERER
// ==========================================

void handleText() {

  String text=server.arg("text");

  int x=constrain(server.arg("x").toInt(),0,tft.width()-1);
  int y=constrain(server.arg("y").toInt(),0,tft.height()-1);

  int size=constrain(server.arg("size").toInt(),1,4);

  uint16_t fg=parseColor(server.arg("fg"));
  uint16_t bg=parseColor(server.arg("bg"));

  tft.setTextWrap(false);
  tft.setTextSize(size);
  tft.setTextColor(fg,bg);
  tft.setCursor(x,y);
  tft.print(text);

  recordCommand("TEXT: "+text);

  server.send(200,"text/plain","Text rendered");
}

// ==========================================
// 9. GRAPHICS RENDERER
// ==========================================

void handleShape() {

  String type=server.arg("type");

  int x=constrain(server.arg("x").toInt(),0,tft.width()-1);
  int y=constrain(server.arg("y").toInt(),0,tft.height()-1);

  int w=constrain(server.arg("w").toInt(),0,160);
  int h=constrain(server.arg("h").toInt(),0,160);

  uint16_t color=parseColor(server.arg("color"));

  if(type=="rect") {
    tft.drawRect(x,y,w,h,color);
  }

  else if(type=="fillrect") {
    tft.fillRect(x,y,w,h,color);
  }

  else if(type=="circle") {
    tft.drawCircle(x,y,w,color);
  }

  else if(type=="fillcircle") {
    tft.fillCircle(x,y,w,color);
  }

  else if(type=="line") {
    tft.drawLine(x,y,w,h,color);
  }

  else {
    server.send(400,"text/plain","Invalid shape");
    return;
  }

  recordCommand("SHAPE: "+type);

  server.send(200,"text/plain","Shape rendered");
}

// ==========================================
// 10. SYSTEM DIAGNOSTICS API
// ==========================================

String escapeJSON(const String& input) {
  String out;
  out.reserve(input.length() + 8);
  for (size_t i = 0; i < input.length(); i++) {
    char c = input.charAt(i);
    if (c == '"') out += "\\\"";
    else if (c == '\\') out += "\\\\";
    else if (c == '\n') out += "\\n";
    else if (c == '\r') out += "\\r";
    else if (c == '\t') out += "\\t";
    else out += c;
  }
  return out;
}

void handleStatus() {

  unsigned long uptime=millis()-bootTime;

  String ssid=WiFi.SSID();
  String ip=WiFi.localIP().toString();

  if(WiFi.getMode()==WIFI_AP) {
    ssid=AP_SSID;
    ip=WiFi.softAPIP().toString();
  }

  String json="{";

  json+="\"heap\":"+String(ESP.getFreeHeap())+",";
  json+="\"rssi\":"+String(WiFi.RSSI())+",";
  json+="\"uptime\":"+String(uptime)+",";
  json+="\"frames\":"+String(successfulFrames)+",";
  json+="\"failed\":"+String(failedFrames)+",";
  json+="\"commands\":"+String(totalCommands)+",";
  json+="\"cpu\":"+String(ESP.getCpuFreqMHz())+",";
  json+="\"rotation\":"+String(displayRotation)+",";
  json+="\"ssid\":\""+escapeJSON(ssid)+"\",";
  json+="\"ip\":\""+ip+"\",";
  json+="\"last\":\""+escapeJSON(lastCommand)+"\",";
  json+="\"error\":\""+escapeJSON(lastError)+"\"";

  json+="}";

  server.send(200,"application/json",json);
}

// ==========================================
// 11. WEB SERVER
// ==========================================

void handleRoot() {
  server.send_P(
    200,
    "text/html",
    INDEX_HTML
  );
}

void setupRoutes() {

  server.on("/",HTTP_GET,handleRoot);

  server.on(
    "/upload",
    HTTP_POST,
    sendUploadResponse,
    handleUpload
  );

  server.on(
    "/frame",
    HTTP_POST,
    sendUploadResponse,
    handleUpload
  );

  server.on("/clear",HTTP_GET,handleClear);

  server.on("/cmd",HTTP_GET,handleCommand);

  server.on("/text",HTTP_GET,handleText);

  server.on("/shape",HTTP_GET,handleShape);

  server.on(
    "/api/status",
    HTTP_GET,
    handleStatus
  );

  server.onNotFound([]() {
    server.send(404,"text/plain","Not found");
  });

}

// ==========================================
// 12. WIFI
// ==========================================

void connectWiFi() {

  WiFi.mode(WIFI_STA);

  WiFi.setSleepMode(WIFI_NONE_SLEEP);   // NEW: lower latency, higher throughput

  WiFi.begin(
    WIFI_SSID,
    WIFI_PASSWORD
  );

  Serial.print("[WIFI] Connecting");

  unsigned long start=millis();

  while(
    WiFi.status()!=WL_CONNECTED &&
    millis()-start<15000
  ) {
    Serial.print(".");
    delay(500);
  }

  if(WiFi.status()==WL_CONNECTED) {

    Serial.println("\n[WIFI] Connected");

    Serial.print("[IP] ");
    Serial.println(WiFi.localIP());
  }

  else {

    Serial.println("\n[WIFI] Starting hotspot");

    WiFi.mode(WIFI_AP);

    WiFi.softAP(
      AP_SSID,
      AP_PASSWORD
    );

    Serial.print("[AP IP] ");
    Serial.println(WiFi.softAPIP());
  }
}

// ==========================================
// 13. SETUP
// ==========================================

void setup() {

  Serial.begin(SERIAL_BAUD);

  delay(1000);

  bootTime=millis();

  system_update_cpu_freq(160);   // NEW: 160 MHz for faster streaming
  buildColorTable();             // NEW

  Serial.println();
  Serial.println("================================");
  Serial.println(" ESP8266 TFT MEDIA PLAYER V3.1");
  Serial.println("================================");

  SPI.begin();

  Serial.println("[PASS] SPI");

  tft.initR(INITR_BLACKTAB);
  tft.setSPISpeed(27000000);     // NEW: faster SPI (lower to 16000000 if you see glitches)
  tft.setRotation(0);

  tft.fillScreen(ST77XX_BLACK);

  tft.setTextColor(ST77XX_WHITE);
  tft.setTextSize(1);

  tft.setCursor(5,20);
  tft.println("MEDIA STUDIO");

  tft.setCursor(5,40);
  tft.println("VERSION 3.1");

  tft.setCursor(5,60);
  tft.println("INITIALIZING");

  Serial.println("[PASS] TFT");

  connectWiFi();

  tft.fillScreen(ST77XX_BLACK);

  tft.setCursor(5,20);
  tft.println("MEDIA STUDIO");

  tft.setCursor(5,40);
  tft.println("V3 READY");

  setupRoutes();

  server.begin();

  webSocket.begin();                 // NEW
  webSocket.onEvent(webSocketEvent); // NEW

  Serial.println("[PASS] HTTP SERVER");
  Serial.println("[PASS] WEBSOCKET STREAM :81");

  Serial.println("================================");

  if(WiFi.status()==WL_CONNECTED) {
    Serial.print("OPEN: http://");
    Serial.println(WiFi.localIP());
  }

  else {
    Serial.println("OPEN: http://192.168.4.1");
  }

  Serial.println("MEDIA STUDIO V3 READY");

  lastActivity=millis();
}

// ==========================================
// 14. MAIN LOOP
// ==========================================

void loop() {

  webSocket.loop();      // NEW
  server.handleClient();

  yield();
}