#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <LovyanGFX.hpp>
#include <math.h>
#include <FluxGarage_RoboEyes.h>
#include "wifi_off_icon.h"

// Wi-Fi credentials are configured from the MUI-Setup access point and stored
// in NVS.  Keeping them out of the source makes it safe to share this sketch.
char wifiSsid[33] = {};
char wifiPassword[65] = {};
WebServer setupServer(80);
Preferences preferences;
const IPAddress OBD_IP(192, 168, 1, 3);
constexpr uint16_t OBD_PORT = 35000;
constexpr float MAX_RPM = 8000, SHIFT_RPM = 7400, MAX_SPEED = 200;
constexpr uint32_t SPI_HZ = 60000000;
constexpr uint32_t FRAME_INTERVAL_MS = 16;
constexpr uint32_t READING_HOLD_MS = 5000;
constexpr uint32_t STARTUP_TIMEOUT_MS = 10000;
constexpr uint32_t ROBOT_IDLE_MS = 10000;
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_GC9A01 panel;
  lgfx::Bus_SPI bus;
public:
  LGFX() {
    auto b = bus.config();
    b.spi_host = SPI2_HOST;
    b.spi_mode = 0;
    b.freq_write = SPI_HZ;
    b.freq_read = 16000000;
    b.spi_3wire = true;
    b.use_lock = true;
    b.dma_channel = SPI_DMA_CH_AUTO;
    b.pin_sclk = 12;
    b.pin_mosi = 11;
    b.pin_miso = -1;
    b.pin_dc = 9;
    bus.config(b);
    panel.setBus(&bus);
    auto p = panel.config();
    p.pin_cs = 10;
    p.pin_rst = 8;
    p.pin_busy = -1;
    p.memory_width = 240;
    p.memory_height = 240;
    p.panel_width = 240;
    p.panel_height = 240;
    p.offset_x = 0;
    p.offset_y = 0;
    p.invert = true;
    p.rgb_order = false;
    p.readable = false;
    panel.config(p);
    setPanel(&panel);
  }
};
LGFX lcd;
LGFX_Sprite canvas(&lcd);
// Adapt RoboEyes' monochrome display calls to the existing RGB565 sprite.
struct EyesDisplay {
  bool offline = false;
  uint16_t color(uint8_t c) {
    return c ? (offline ? lcd.color565(255, 55, 70) : lcd.color565(35, 210, 255)) : 0;
  }
  void clearDisplay() {
    canvas.fillScreen(0);
  }
  void fillRoundRect(int x, int y, int w, int h, int r, uint8_t c) {
    canvas.fillRoundRect(x, y, w, h, r, color(c));
  }
  void fillTriangle(int x1, int y1, int x2, int y2, int x3, int y3, uint8_t c) {
    canvas.fillTriangle(x1, y1, x2, y2, x3, y3, color(c));
  }
  void display() {
    if (offline) {
      bool oldSwap = canvas.getSwapBytes();
      canvas.setSwapBytes(true);
      canvas.pushImage(104, 24, 32, 32, WIFI_OFF_ICON);
      canvas.setSwapBytes(oldSwap);
    }
    canvas.pushSprite(0, 0);
  }
};
EyesDisplay eyesDisplay;
RoboEyes<EyesDisplay> eyes(eyesDisplay);
struct Data {
  float speed, rpm, temp, fuel, throttle;
  uint8_t status;
};
QueueHandle_t mailbox;
uint16_t rgb(uint8_t r, uint8_t g, uint8_t b);
void label(const char* s, int x, int y, int size, uint16_t color);
bool saveWiFiSettings(const String& ssid, const String& password) {
  if (ssid.isEmpty() || ssid.length() > 32 || password.length() > 63) return false;
  preferences.begin("mui-wifi", false);
  bool saved = preferences.putString("ssid", ssid) == ssid.length() &&
               preferences.putString("password", password) == password.length();
  preferences.end();
  return saved;
}
void loadWiFiSettings() {
  preferences.begin("mui-wifi", true);
  String ssid = preferences.getString("ssid", "");
  String password = preferences.getString("password", "");
  preferences.end();
  ssid.toCharArray(wifiSsid, sizeof(wifiSsid));
  password.toCharArray(wifiPassword, sizeof(wifiPassword));
}
void drawWiFiSetupScreen(const char* message = "CONNECT TO MUI-SETUP") {
  canvas.fillScreen(rgb(9, 10, 12));
  canvas.drawCircle(120, 120, 118, rgb(40, 43, 48));
  label("WIFI SETUP", 120, 76, 2, rgb(35, 210, 255));
  label(message, 120, 111, 1, rgb(245, 245, 245));
  label("OPEN 192.168.4.1", 120, 132, 1, rgb(145, 149, 155));
  label("SAVE TO RESTART", 120, 174, 1, rgb(35, 240, 155));
  canvas.pushSprite(0, 0);
}
void startWiFiSetupPortal() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP("MUI-Setup");
  setupServer.on("/", HTTP_GET, []() {
    setupServer.send(200, "text/html", R"HTML(<!doctype html><html lang="th"><meta name="viewport" content="width=device-width,initial-scale=1"><title>MUI Wi-Fi Setup</title><style>body{margin:0;background:#090a0c;color:#f5f5f5;font:16px system-ui,sans-serif;display:grid;min-height:100vh;place-items:center}.card{width:min(360px,calc(100% - 40px));padding:28px;border:1px solid #282b30;border-radius:22px;background:#181a1e;box-sizing:border-box}h1{margin:0 0 8px;color:#23d2ff;font-size:24px}p{color:#91959b;line-height:1.5}label{display:block;margin:20px 0 7px;font-size:13px;color:#b9bdc3}input{box-sizing:border-box;width:100%;padding:13px;border:1px solid #40444b;border-radius:10px;background:#090a0c;color:#fff;font:inherit}input:focus{outline:2px solid #23d2ff;border-color:transparent}button{margin-top:24px;width:100%;padding:14px;border:0;border-radius:10px;background:#23f09b;color:#07110d;font-weight:800;font-size:16px}small{display:block;margin-top:16px;color:#91959b}</style><main class="card"><h1>MUI Wi-Fi</h1><p>ตั้งค่าเครือข่ายสำหรับเชื่อมต่อ OBD</p><form method="post" action="/save"><label for="ssid">ชื่อ Wi-Fi (SSID)</label><input id="ssid" name="ssid" maxlength="32" required autofocus><label for="password">รหัสผ่าน</label><input id="password" name="password" type="password" maxlength="63" autocomplete="current-password"><button type="submit">บันทึกและเชื่อมต่อ</button></form><small>ข้อมูลจะถูกบันทึกในอุปกรณ์</small></main></html>)HTML");
  });
  setupServer.on("/save", HTTP_POST, []() {
    String ssid = setupServer.arg("ssid");
    String password = setupServer.arg("password");
    if (!saveWiFiSettings(ssid, password)) {
      setupServer.send(400, "text/plain", "Invalid Wi-Fi settings");
      return;
    }
    setupServer.send(200, "text/html", "<meta name=viewport content='width=device-width,initial-scale=1'><body style='font-family:system-ui;text-align:center;padding-top:20vh'><h2>Saved</h2><p>MUI is restarting and connecting to Wi-Fi.</p></body>");
    delay(700);
    ESP.restart();
  });
  setupServer.onNotFound([]() { setupServer.sendHeader("Location", "/"); setupServer.send(302); });
  setupServer.begin();
  drawWiFiSetupScreen();
  while (true) {
    setupServer.handleClient();
    delay(2);
  }
}
void connectOrStartWiFiSetup() {
  if (wifiSsid[0] == '\0') startWiFiSetupPortal();
  WiFi.mode(WIFI_STA);
  WiFi.begin(wifiSsid, wifiPassword);
  drawWiFiSetupScreen("CONNECTING SAVED WIFI");
  uint32_t started = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - started < 15000) delay(100);
  if (WiFi.status() != WL_CONNECTED) startWiFiSetupPortal();
}
Data emptyData(uint8_t s) {
  return { NAN, NAN, NAN, NAN, NAN, s };
}
WiFiClient obd;
void publish(Data d) {
  xQueueOverwrite(mailbox, &d);
}
bool command(const char* cmd, char* out, size_t cap) {
  obd.print(cmd);
  obd.write('\r');
  size_t n = 0;
  bool overflow = false;
  uint32_t start = millis();
  while (millis() - start < 1500) {
    int c = obd.read();
    if (c == '>') {
      out[n] = 0;
      return !overflow;
    }
    if (c >= 0) {
      if (n + 1 < cap) out[n++] = char(c);
      else overflow = true;
    } else {
      if (!obd.connected()) break;
      delay(2);
    }
  }
  return false;
}
int hexval(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}
bool pid(uint8_t id, int bytes, float& value, float scale = 1, float offset = 0) {
  char cmd[8], reply[256];
  snprintf(cmd, sizeof(cmd), "01%02X", unsigned(id));
  if (!command(cmd, reply, sizeof(reply))) return false;
  value = NAN;
  char* p = reply;
  while (*p) {
    uint32_t v = 0;
    int n = 0;
    bool valid = true;
    while (*p && *p != '\r' && *p != '\n') {
      char c = *p++;
      if (c == ' ' || c == '\t') continue;
      int h = hexval(c);
      if (h < 0 || n >= 4 + bytes * 2) {
        valid = false;
        continue;
      }
      v = (v << 4) | h;
      n++;
    }
    if (*p) p++;
    if (valid && n == 4 + bytes * 2 && (v >> (bytes * 8)) == (0x4100u | id)) {
      value = (v & ((1u << (bytes * 8)) - 1)) * scale + offset;
      break;
    }
  }
  return true;
}
void networkTask(void*) {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(wifiSsid, wifiPassword);
  uint32_t retry = millis();
  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {
      obd.stop();
      publish(emptyData(0));
      if (millis() - retry >= 10000) {
        WiFi.reconnect();
        retry = millis();
      }
      delay(250);
      continue;
    }
    if (!obd.connected()) {
      publish(emptyData(1));
      if (!obd.connect(OBD_IP, OBD_PORT, 3000)) {
        publish(emptyData(2));
        delay(1500);
        continue;
      }
      obd.setNoDelay(true);
      char reply[256];
      bool ok = true;
      for (const char* cmd : { "ATE0", "ATL0", "ATH0", "ATSP6" }) {
        if (!command(cmd, reply, sizeof(reply)) || !strstr(reply, "OK")) {
          ok = false;
          break;
        }
      }
      if (!ok) {
        obd.stop();
        publish(emptyData(2));
        delay(1000);
        continue;
      }
    }
    Data d = emptyData(3);
    uint32_t slow = millis() - 2000;
    while (WiFi.status() == WL_CONNECTED && obd.connected()) {
      if (!pid(0x0C, 2, d.rpm, 0.25f) || !pid(0x0D, 1, d.speed)) break;
      publish(d);
      if (millis() - slow >= 1500) {
        if (!pid(0x05, 1, d.temp, 1, -40) || !pid(0x2F, 1, d.fuel, 100.0f / 255) || !pid(0x11, 1, d.throttle, 100.0f / 255)) break;
        slow = millis();
        publish(d);
      }
      delay(20);
    }
    obd.stop();
    publish(emptyData(2));
    delay(500);
  }
}
uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return lcd.color565(r, g, b);
}
void label(const char* s, int x, int y, int size, uint16_t color) {
  canvas.setFont(&fonts::Font0);
  canvas.setTextSize(size);
  canvas.setTextColor(color);
  canvas.setTextDatum(middle_center);
  canvas.drawString(s, x, y);
}
void number(const char* s, int x, int y, uint16_t color) {
  canvas.setFont(&fonts::FreeSansBold24pt7b);
  canvas.setTextSize(1.35f);
  canvas.setTextColor(color);
  canvas.setTextDatum(middle_center);
  canvas.drawString(s, x, y);
}
void point(float a, float r, int& x, int& y) {
  a *= DEG_TO_RAD;
  x = lroundf(120 + r * cosf(a));
  y = lroundf(120 + r * sinf(a));
}
struct GaugeSegment {
  int x1, y1, x2, y2, x3, y3, x4, y4;
};
GaugeSegment gaugeSegments[44];
struct GaugeLabel {
  int x, y;
};
GaugeLabel gaugeLabels[9];
void initGaugeGeometry() {
  for (int i = 0; i < 44; i++) {
    float a = 140 + i * 260.0f / 44;
    GaugeSegment& s = gaugeSegments[i];
    point(a, 104, s.x1, s.y1);
    point(a, 113, s.x2, s.y2);
    point(a + 4.4f, 113, s.x3, s.y3);
    point(a + 4.4f, 104, s.x4, s.y4);
  }
  for (int i = 0; i < 9; i++) point(140 + i * 260.0f / 8, 92, gaugeLabels[i].x, gaugeLabels[i].y);
}
void segment(int i, uint16_t c) {
  const GaugeSegment& s = gaugeSegments[i];
  canvas.fillTriangle(s.x1, s.y1, s.x2, s.y2, s.x3, s.y3, c);
  canvas.fillTriangle(s.x1, s.y1, s.x3, s.y3, s.x4, s.y4, c);
}
void bar(int x, int y, int w, float f, uint16_t c) {
  canvas.fillRect(x, y, w, 2, rgb(45, 48, 52));
  if (!isnan(f)) canvas.fillRect(x, y, lroundf(w * constrain(f, 0.0f, 1.0f)), 2, c);
}
void draw(Data d, bool startup = false) {
  uint16_t white = rgb(245, 245, 245), muted = rgb(145, 149, 155), green = rgb(35, 240, 155), yellow = rgb(255, 200, 40), red = rgb(255, 40, 60), track = rgb(40, 43, 48);
  canvas.fillScreen(rgb(9, 10, 12));
  canvas.drawCircle(120, 120, 118, track);
  canvas.drawCircle(120, 120, 117, track);
  float fraction = isnan(d.speed) ? 0 : constrain(d.speed / MAX_SPEED, 0.0f, 1.0f);
  for (int i = 0; i < 44; i++) {
    uint16_t c = i < 25 ? green : i < 34 ? yellow
                                         : red;
    segment(i, i < ceilf(fraction * 44) ? c : track);
  }
  static const char* const ticks[] = { "0", "25", "50", "75", "100", "125", "150", "175", "200" };
  for (int i = 0; i <= 8; i++) label(ticks[i], gaugeLabels[i].x, gaugeLabels[i].y, 1, i >= 7 ? red : muted);
  bool shift = !startup && d.status == 3 && !isnan(d.rpm) && d.rpm >= SHIFT_RPM;
  for (int i = 0; i < 10; i++) {
    bool on = !isnan(d.rpm) && d.rpm >= 3800 + i * 410;
    if (shift) on = (millis() / 160) % 2 == 0;
    canvas.fillRect(70 + i * 10, 49, 8, 5, on ? (i < 4 ? green : i < 7 ? yellow
                                                                       : red)
                                              : track);
  }
  label("M U I", 120, 65, 1, red);
  char buf[24];
  if (isnan(d.speed)) strcpy(buf, "--");
  else snprintf(buf, sizeof(buf), "%.0f", d.speed);
  number(buf, 120, 105, white);
  label("K M / H", 120, 137, 1, muted);
  if (isnan(d.rpm)) strcpy(buf, "-- RPM");
  else snprintf(buf, sizeof(buf), "%.0f RPM", d.rpm);
  label(buf, 120, 153, 2, shift ? red : white);
  label("TEMP", 72, 173, 1, muted);
  label("FUEL", 168, 173, 1, muted);
  if (isnan(d.temp)) strcpy(buf, "--");
  else snprintf(buf, sizeof(buf), "%.0f C", d.temp);
  label(buf, 72, 185, 1, white);
  if (isnan(d.fuel)) strcpy(buf, "--");
  else snprintf(buf, sizeof(buf), "%.0f%%", d.fuel);
  label(buf, 168, 185, 1, white);
  bar(56, 194, 32, (d.temp - 40) / 90, green);
  bar(152, 194, 32, d.fuel / 100, green);
  canvas.fillRect(105, 165, 30, 32, rgb(24, 26, 30));
  canvas.drawRect(105, 165, 30, 32, shift ? red : track);
  label("-", 120, 181, 3, white);  // Gear unavailable via standard PIDs
  const char* status = startup ? "SYSTEM CHECK" : shift         ? "SHIFT NOW"
                                                : d.status == 3 ? "OBD CONNECTED"
                                                : d.status == 0 ? "CONNECTING WIFI"
                                                : d.status == 1 ? "CONNECTING OBD"
                                                                : "OBD OFFLINE";
  label(status, 120, 211, 1, shift ? red : muted);
  canvas.pushSprite(0, 0);
}
float smooth(float a, float b, float dt, float k) {
  if (isnan(a) || isnan(b)) return b;
  return a + (b - a) * (1 - expf(-dt * k));
}
void drawRobot(uint32_t now, bool offline, uint8_t status) {
  (void)status;
  eyesDisplay.offline = offline;
  eyes.setMood(offline ? TIRED : DEFAULT);
  // Keep the gaze near the center so the eyes remain inside the round panel.
  static const int gazeX[] = { 58, 50, 66, 58 };
  static const int gazeY[] = { 88, 84, 84, 96 };
  int gaze = (now / 3000) % 4;
  eyes.eyeLxNext = gazeX[gaze];
  eyes.eyeLyNext = gazeY[gaze];
  eyes.update();
}
void startupAnimation() {
  const uint32_t duration = 2800, start = millis();
  const uint16_t dark = rgb(9, 10, 12), track = rgb(35, 39, 43);
  const uint16_t green = rgb(35, 240, 155), red = rgb(255, 40, 60), white = rgb(245, 245, 245);
  for (;;) {
    uint32_t elapsed = millis() - start;
    Data connection = emptyData(0);
    xQueuePeek(mailbox, &connection, 0);
    if (elapsed >= STARTUP_TIMEOUT_MS || (elapsed >= duration && connection.status == 3)) break;
    float progress = constrain(elapsed / 1900.0f, 0.0f, 1.0f);
    float eased = progress * progress * (3.0f - 2.0f * progress);
    canvas.fillScreen(dark);
    canvas.drawCircle(120, 120, 118, track);
    for (int i = 0; i < 44; i++) {
      uint16_t active = i < 25 ? green : i < 34 ? rgb(255, 200, 40)
                                                : red;
      segment(i, i < eased * 44 ? active : track);
    }
    for (int i = 0; i < 10; i++) canvas.fillRect(70 + i * 10, 57, 8, 5,
                                                 elapsed > 1900 && ((elapsed / 150) % 2 == 0) ? red : (i < eased * 10 ? green : track));
    label("R A C E  /", 120, 87, 2, white);
    number("MUI", 120, 123, white);
    const char* message = elapsed < 1900 ? "SYSTEM CHECK" : connection.status == 0 ? "CONNECTING WIFI"
                                                          : connection.status == 1 ? "CONNECTING OBD"
                                                          : connection.status == 2 ? "OBD OFFLINE"
                                                                                   : "READY";
    label(message, 120, 169, 1, connection.status == 2 ? red : green);
    canvas.fillRect(72, 186, 96, 3, track);
    canvas.fillRect(72, 186, lroundf(96 * eased), 3, green);
    canvas.pushSprite(0, 0);
    delay(1);
  }
}
void setup() {
  Serial.begin(115200);
  lcd.init();
  lcd.setRotation(0);
  canvas.setColorDepth(16);
  initGaugeGeometry();
  if (!canvas.createSprite(240, 240)) {
    Serial.println("Sprite allocation failed");
    while (true) delay(1000);
  }
  eyes.begin(240, 240, 60);
  eyes.setDisplayColors(0, 1);
  eyes.setWidth(52, 52);
  eyes.setHeight(64, 64);
  eyes.setBorderradius(18, 18);
  eyes.setSpacebetween(20);
  eyes.setPosition(DEFAULT);
  eyes.setAutoblinker(true, 3, 2);
  eyes.setIdleMode(false);
  eyes.open();
  loadWiFiSettings();
  connectOrStartWiFiSetup();
  mailbox = xQueueCreate(1, sizeof(Data));
  if (!mailbox) {
    Serial.println("Queue allocation failed");
    while (true) delay(1000);
  }
  publish(emptyData(0));
  if (xTaskCreatePinnedToCore(networkTask, "OBD", 8192, nullptr, 1, nullptr, 0) != pdPASS) {
    Serial.println("Task creation failed");
    while (true) delay(1000);
  }
  startupAnimation();
}
void loop() {
  static Data target = emptyData(0), shown = emptyData(0);
  static uint32_t last = millis();
  static Data lastLive = emptyData(0);
  static uint32_t lastLiveAt = 0;
  static bool haveLive = false;
  static uint32_t stoppedAt = 0;
  static bool timingStop = false;
  uint32_t now = millis();
  if (now - last < FRAME_INTERVAL_MS) {
    delay(1);
    return;
  }
  float dt = (now - last) / 1000.0f;
  last = now;
  xQueuePeek(mailbox, &target, 0);
  bool stopped = target.status == 3 && !isnan(target.speed) && target.speed == 0;
  if (stopped && !timingStop) {
    stoppedAt = now;
    timingStop = true;
  } else if (!stopped) timingStop = false;
  bool showRobot = timingStop && now - stoppedAt >= ROBOT_IDLE_MS;
  if (target.status == 3) {
    lastLive = target;
    lastLiveAt = now;
    haveLive = true;
  } else if (haveLive && now - lastLiveAt < READING_HOLD_MS) {
    uint8_t status = target.status;
    target = lastLive;
    target.status = status;
  }
  shown.speed = smooth(shown.speed, target.speed, dt, 12);
  shown.rpm = smooth(shown.rpm, target.rpm, dt, 16);
  shown.temp = target.temp;
  shown.fuel = target.fuel;
  shown.status = target.status;
  if (target.status != 3) drawRobot(now, true, target.status);
  else if (showRobot) drawRobot(now, false, target.status);
  else draw(shown);
}
