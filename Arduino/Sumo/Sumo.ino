/*
 * Sumoos controller (Arduino MKR WiFi 1010 + MKR IoT Carrier), USB serial version
 *
 * The board is only a joystick for the manually controlled robot. It talks over USB serial to the
 * .NET gateway on the laptop (dotnet/src/Sumoos.Controller), which publishes to MQTT. The board
 * does NOT use Wi-Fi or MQTT. The protocol is dotnet/docs/protocol.md.
 *
 * Serial: 115200 baud, 8N1, ASCII, one command per line ending with LF, max 64 characters.
 *   DRIVE,<left>,<right>   every 50 ms, ALWAYS (also when stopped or neutral). -100..100, positive = forward.
 *   ARM                    once, only on a deliberate touch of the ARM pad, and only when the tilt is neutral.
 *   STOP                   once, when the STOP pad is touched.
 * The gateway disarms by itself if DRIVE stops for 250 ms. Never print anything else to Serial:
 * the gateway treats every line as a command and an unknown line disarms the robot.
 *
 * Controls
 *   Tilt the Carrier   forward/back = speed, left/right = turn
 *   Touch pad 00       STOP
 *   Touch pad 04       ARM. The pose you hold the board in at that moment becomes "neutral"
 *                      (zero), so hold it comfortably and still when you touch it.
 *   Touching several pads at once is ignored (neighbouring pads often light up together).
 *
 * The gateway sends nothing back, so the screen shows what this board did ("ARM SENT"), not
 * whether the robot is really armed. Check the gateway/dashboard for the real state.
 *
 * Calibrating the tilt: open the Serial Monitor and read the DRIVE lines while tilting
 * (with the gateway closed, otherwise it owns the port). Flip the TILT_* switches in config.h
 * until forward tilt gives positive values and right tilt gives left > right.
 */

#include <Arduino_MKRIoTCarrier.h>
#include "config.h"
#include <WiFiNINA.h>

MKRIoTCarrier carrier;

/* ---------- Wi-Fi: the laptop's gateway connects to this TCP server and reads the same lines as on USB ---------- */

WiFiServer tcpServer(TCP_PORT);
WiFiClient tcpClient;
bool wifiUp = false;
uint32_t lastWifiTry = 0;
char ipText[20] = "";
bool ipDirty = false;
int rssiNow = 0;
uint32_t lastRssiAt = 0;
bool haveClient = false;              // the gateway is connected (checked rarely: every call to the Wi-Fi module costs milliseconds)
uint32_t lastWifiCheck = 0;
void drawIp();

/* ---------- state ---------- */

bool armSent = false;                   // we sent ARM and have not sent STOP since
const char *screenNote = "";
int8_t driveLeft = 0, driveRight = 0;   // last values sent

/* ---------- tilt -> left/right motor values ---------- */

float lastAx = 0, lastAy = 0;
float zeroAx = 0, zeroAy = 0;           // the pose held when ARM was touched = "no movement"
float smoothFwd = 0, smoothTurn = 0;

// -1..1 with a dead zone in the middle
float shapeTilt(float g) {
  const float a = fabsf(g);
  if (a <= TILT_DEADZONE) return 0;
  float v = (a - TILT_DEADZONE) / (TILT_FULL - TILT_DEADZONE);
  if (v > 1) v = 1;
  return g < 0 ? -v : v;
}

void readTilt(float &fwd, float &turn) {
  float x, y, z;
  if (carrier.IMUmodule.accelerationAvailable()) {
    carrier.IMUmodule.readAcceleration(x, y, z);
    lastAx = x;
    lastAy = y;
  }
  float f = TILT_FORWARD_IS_Y ? lastAy - zeroAy : lastAx - zeroAx;
  float t = TILT_FORWARD_IS_Y ? lastAx - zeroAx : lastAy - zeroAy;
  if (TILT_INVERT_FORWARD) f = -f;
  if (TILT_INVERT_TURN) t = -t;
  fwd = shapeTilt(f);
  turn = shapeTilt(t);
}

extern uint8_t stableMask;                          // debounced pads that are held right now (defined with the pad code)

// pad control: exactly one direction pad held = drive, nothing or several (ghost touch) = stop
void padDrive(int8_t &left, int8_t &right) {
  const uint8_t dirs = stableMask & ((1 << PAD_LEFT) | (1 << PAD_FORWARD) | (1 << PAD_BACK) | (1 << PAD_RIGHT));
  left = right = 0;
  if (dirs == (1 << PAD_FORWARD)) { left = right = PAD_SPEED; }
  else if (dirs == (1 << PAD_BACK)) { left = right = -PAD_SPEED; }
  else if (dirs == (1 << PAD_LEFT)) { left = -PAD_TURN_SPEED; right = PAD_TURN_SPEED; }
  else if (dirs == (1 << PAD_RIGHT)) { left = PAD_TURN_SPEED; right = -PAD_TURN_SPEED; }
}

// tank mixing: forward +/- turn, scaled so neither side exceeds full speed
void computeDrive(int8_t &left, int8_t &right) {
  if (CONTROL_PADS) { padDrive(left, right); return; }
  float fwd, turn;
  readTilt(fwd, turn);
  smoothFwd += 0.4f * (fwd - smoothFwd);            // light smoothing against hand shake
  smoothTurn += 0.4f * (turn - smoothTurn);
  if (fabsf(smoothFwd) < 0.02f) smoothFwd = 0;      // let the smoothing settle on exactly 0 (ARM needs neutral)
  if (fabsf(smoothTurn) < 0.02f) smoothTurn = 0;
  float l = smoothFwd + smoothTurn;
  float r = smoothFwd - smoothTurn;
  const float m = max(fabsf(l), fabsf(r));
  if (m > 1) { l /= m; r /= m; }
  left = (int8_t)lroundf(l * MAX_SPEED);
  right = (int8_t)lroundf(r * MAX_SPEED);
}

/* ---------- serial output ---------- */

void sendLine(const char *line) {
  char buf[40];
  const int n = snprintf(buf, sizeof(buf), "%s\n", line);
  Serial.write((const uint8_t *)buf, n);
  if (USE_WIFI && haveClient && tcpClient.write((const uint8_t *)buf, n) == 0) haveClient = false;   // a failed write = gateway gone
}

uint32_t lastDriveAt = 0;

void sendDrive(int8_t l, int8_t r) {
  char line[24];
  snprintf(line, sizeof(line), "DRIVE,%d,%d", l, r);
  sendLine(line);
  driveLeft = l;
  driveRight = r;
  lastDriveAt = millis();
}

void updateDrive() {
  if (millis() - lastDriveAt < DRIVE_INTERVAL_MS) return;
  lastDriveAt = millis();
  int8_t l, r;
  computeDrive(l, r);
  sendDrive(l, r);
}

/* ---------- feedback: LEDs, screen (no sound) ---------- */

uint32_t ledOffAt = 0;

void setLeds(uint8_t r, uint8_t g, uint8_t b) {
  for (uint8_t i = 0; i < 5; ++i) carrier.leds.setPixelColor(i, r, g, b);
  carrier.leds.show();
}

void flashLeds(uint8_t r, uint8_t g, uint8_t b, uint16_t ms) {
  setLeds(r, g, b);
  ledOffAt = millis() + ms;
}

void restoreLeds() {
  if (armSent) setLeds(0, 40, 0);
  else setLeds(0, 0, 0);
}

void updateLeds() {
  if (ledOffAt && (int32_t)(millis() - ledOffAt) >= 0) {
    ledOffAt = 0;
    restoreLeds();
  }
}

// speed numbers sit in their own area so they can be redrawn without flicker
// two bars, one per track: up (green) = forward, down (red) = backward, height = speed
int8_t drawnLeft = 127, drawnRight = 127;         // what is on screen now (127 = force a redraw)

void drawBar(int x, int8_t v) {
  const int mid = 200, half = 25, w = 40;
  carrier.display.fillRect(x, mid - half, w, 2 * half + 1, 0x0000);
  const int h = (abs((int)v) * half) / 100;
  if (v > 0) carrier.display.fillRect(x, mid - h, w, h, 0x07E0);
  else if (v < 0) carrier.display.fillRect(x, mid, w, h, 0xF800);
  carrier.display.drawFastHLine(x, mid, w, 0xFFFF);
}

void drawSpeeds() {
  if (driveLeft == drawnLeft && driveRight == drawnRight) return;   // nothing changed, spare the slow screen
  drawBar(65, driveLeft);
  drawBar(135, driveRight);
  drawnLeft = driveLeft;
  drawnRight = driveRight;
}

// the parts that never change: only drawn once at boot (a full-screen redraw takes ~0.2 s)
void drawStatic() {
  drawnLeft = drawnRight = 127;                     // fillScreen wipes the bars, draw them again
  carrier.display.fillScreen(0x0000);
  carrier.display.setTextColor(0xFFFF);
  carrier.display.setTextSize(3);
  carrier.display.setCursor(20, 40);
  carrier.display.print("Bot ");
  carrier.display.print(ROBOT_LABEL);
  if (USE_WIFI) drawIp();
}

// only the state and note areas, in small steps: the gateway disarms after 250 ms without DRIVE,
// so the DRIVE stream is kept alive between the steps
void drawState() {
  carrier.display.fillRect(0, 85, 240, 45, 0x0000);
  carrier.display.setTextColor(armSent ? 0x07E0 : 0xF800);
  carrier.display.setTextSize(4);
  carrier.display.setCursor(20, 90);
  carrier.display.print(armSent ? "ARM SENT" : "STOPPED");
  updateDrive();
  carrier.display.fillRect(0, 135, 240, 30, 0x0000);
  if (screenNote[0]) {
    carrier.display.setTextColor(0xFFFF);
    carrier.display.setTextSize(2);
    carrier.display.setCursor(20, 140);
    carrier.display.print(screenNote);
  }
  updateDrive();
  drawSpeeds();
}

void drawScreen() {
  drawStatic();
  drawState();
}

uint32_t lastSpeedDraw = 0;

void updateSpeedDisplay() {
  if (millis() - lastSpeedDraw < 100) return;      // the screen is slow, keep it off the 50 ms loop
  lastSpeedDraw = millis();
  drawSpeeds();
}

/* ---------- touch pads ---------- */

const uint32_t DEBOUNCE_MS = 35;
uint8_t rawMask = 0, stableMask = 0;
uint32_t padChangedAt[5] = {0, 0, 0, 0, 0}, lastPadPoll = 0;

void onPadsPressed(uint8_t pressed) {
  const uint8_t stopMask = (!CONTROL_PADS && STOP_PAD < 5) ? (1 << STOP_PAD) : 0;   // no STOP pad in pad mode; STOP_PAD >= 5 switches it off
  const uint8_t armMask = 1 << ARM_PAD;
  const uint8_t used = pressed & (stopMask | armMask);
  // several pads at once is almost always a ghost touch from a neighbouring pad: ignore it
  if (!used || (used != stopMask && used != armMask)) return;

  if (used == stopMask) {
    armSent = false;
    screenNote = "";
    sendLine("STOP");
    flashLeds(255, 0, 0, 300);
  } else {
    // the gateway refuses ARM unless the last DRIVE was a fresh 0,0. So the pose held right now becomes
    // "neutral" (no need to hold the board perfectly flat), then 0,0 and ARM go out back to back.
    if (ZERO_AT_ARM) {
      zeroAx = lastAx;
      zeroAy = lastAy;
    }
    smoothFwd = smoothTurn = 0;
    sendDrive(0, 0);
    armSent = true;
    screenNote = "";
    sendLine("ARM");
    flashLeds(0, 255, 0, 300);
  }
  drawState();                                      // not drawScreen(): a full redraw would stall DRIVE for ~0.2 s
}

void readPads() {
  if (millis() - lastPadPoll < 5) return;
  lastPadPoll = millis();
  carrier.Buttons.update();                         // refresh the readings; the return value is not needed
  const uint32_t now = millis();
  uint8_t pressed = 0;
  // every pad is debounced on its own: a flickering neighbour must not restart the timer of the pad you touch
  for (uint8_t i = 0; i < 5; ++i) {
    const uint8_t bit = 1 << i;
    const bool touched = carrier.Buttons.getTouch((touchButtons)i);
    if (touched != ((rawMask & bit) != 0)) {
      rawMask ^= bit;
      padChangedAt[i] = now;
    }
    // STOP needs a longer deliberate touch, so a finger brushing the pad while holding the board does not stop the robot
    const uint32_t needed = (!CONTROL_PADS && i == STOP_PAD) ? STOP_HOLD_MS : (i == ARM_PAD ? ARM_HOLD_MS : DEBOUNCE_MS);
    // ARM only counts when it is the ONLY pad touched: several pads at once means a grip, not a deliberate touch
    // (the two pads next to ARM on the ring light up together with it, so only the far pads count as "another touch")
    const uint8_t neighbours = (1 << ((ARM_PAD + 1) % 5)) | (1 << ((ARM_PAD + 4) % 5));
    if (i == ARM_PAD && !CONTROL_PADS && (rawMask & bit) && !(stableMask & bit) && (rawMask & ~bit & ~neighbours)) {
      padChangedAt[i] = now;                        // restart the hold: the touch only counts once the other pads are free
      continue;
    }
    if (((rawMask ^ stableMask) & bit) && now - padChangedAt[i] >= needed) {
      stableMask ^= bit;
      if (stableMask & bit) pressed |= bit;
    }
  }
  if (pressed) onPadsPressed(pressed);
}

/* ---------- Wi-Fi service ---------- */

void drawIp() {
  // the screen is round: the top and bottom rows are narrow, so the IP sits between "Bot 2" and the state, centred
  carrier.display.fillRect(0, 62, 240, 20, 0x0000);
  carrier.display.setTextColor(wifiUp ? 0x07FF : 0xF800);
  carrier.display.setTextSize(2);
  const char *t = wifiUp ? ipText : "no Wi-Fi";
  carrier.display.setCursor((240 - 12 * (int)strlen(t)) / 2, 64);
  carrier.display.print(t);
  carrier.display.fillRect(60, 24, 120, 12, 0x0000);
  if (wifiUp) {                                      // signal in dBm: -50 great, -70 poor, -80 bad
    carrier.display.setTextSize(1);
    carrier.display.setCursor(90, 26);
    carrier.display.print(rssiNow);
    carrier.display.print(" dBm");
  }
}

void updateWifi() {
  if (!USE_WIFI) return;
  if (wifiUp && millis() - lastWifiCheck < 300) return;   // keep the 50 ms DRIVE loop fast
  lastWifiCheck = millis();
  if (WiFi.status() != WL_CONNECTED) {
    if (wifiUp) { wifiUp = false; tcpClient.stop(); haveClient = false; ipDirty = true; }
    if (millis() - lastWifiTry > 8000) {            // WiFi.begin blocks for a few seconds; only done while there is no link
      lastWifiTry = millis();
      if (WiFi.begin(WIFI_SSID, WIFI_PASS) == WL_CONNECTED) {
        WiFi.noLowPowerMode();                      // power saving makes the link answer in bursts (ping 2..260 ms)
        wifiUp = true;
        tcpServer.begin();
        const IPAddress ip = WiFi.localIP();
        snprintf(ipText, sizeof(ipText), "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
        ipDirty = true;
      }
    }
    return;
  }
  if (!wifiUp) {                                    // connected by an earlier begin()
    WiFi.noLowPowerMode();
    wifiUp = true;
    tcpServer.begin();
    const IPAddress ip = WiFi.localIP();
    snprintf(ipText, sizeof(ipText), "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
    ipDirty = true;
  }
  if (haveClient && !tcpClient.connected()) { tcpClient.stop(); haveClient = false; }
  if (!haveClient) {
    WiFiClient incoming = tcpServer.available();    // the gateway connecting (it sends one byte on connect, WiFiNINA only hands out clients that sent data)
    if (incoming) { tcpClient = incoming; haveClient = true; }
  }
  if (haveClient) while (tcpClient.available()) tcpClient.read();   // the gateway sends nothing real; drop anything that arrives
  if (millis() - lastRssiAt > 3000) {
    lastRssiAt = millis();
    const int r = WiFi.RSSI();
    if (abs(r - rssiNow) >= 3) { rssiNow = r; ipDirty = true; }
  }
  if (ipDirty) { ipDirty = false; drawIp(); }
}

/* ---------- main ---------- */

void setup() {
  Serial.begin(SERIAL_BAUD);          // do not wait for the Serial Monitor: the board must also run on its own
  if (USE_CASE) carrier.withCase();
  else carrier.noCase();
  if (!carrier.begin()) {
    while (true);                     // nothing may be printed here, see the note about Serial above
  }
  carrier.display.setRotation(0);     // library default is 2; 0 turns the screen 180 degrees
  if (!ZERO_AT_ARM) {                 // measure "flat" now: the board must lie still on a table at power-up
    float sx = 0, sy = 0;
    uint8_t n = 0;
    const uint32_t until = millis() + 600;
    while (millis() < until) {
      float x, y, z;
      if (carrier.IMUmodule.accelerationAvailable()) {
        carrier.IMUmodule.readAcceleration(x, y, z);
        sx += x;
        sy += y;
        ++n;
      }
    }
    if (n) {
      zeroAx = sx / n;
      zeroAy = sy / n;
      lastAx = zeroAx;
      lastAy = zeroAy;
    }
  }
  drawScreen();
}

void loop() {
  readPads();
  updateDrive();
  updateWifi();
  updateLeds();
  updateSpeedDisplay();
}
