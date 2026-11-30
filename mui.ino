#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <LovyanGFX.hpp>
#include <math.h>
#include <FluxGarage_RoboEyes.h>
#include "wifi_off_icon.h"
#include "wifi_setup_page.h"

// Wi-Fi credentials are configured from the MUI-Setup access point and stored
// in NVS.  Keeping them out of the source makes it safe to share this sketch.
char wifiSsid[33] = {};
char wifiPassword[65] = {};
WebServer setupServer(80);
Preferences preferences;
const IPAddress OBD_IP(192, 168, 1, 3);
constexpr uint16_t OBD_PORT = 35000;
constexpr float SHIFT_RPM = 7400;
constexpr float MAX_SPEED = 200;
constexpr uint32_t SPI_HZ = 60000000;
constexpr uint32_t FRAME_INTERVAL_MS = 16;
constexpr uint32_t READING_HOLD_MS = 5000;
constexpr uint32_t STARTUP_TIMEOUT_MS = 10000;
constexpr uint32_t ROBOT_IDLE_MS = 10000;
constexpr int WIFI_SETUP_BUTTON_PIN = 0;  // ESP32-S3 BOOT, active low
constexpr uint32_t BUTTON_DEBOUNCE_MS = 35;
constexpr int SCREEN_SIZE = 240;
constexpr int SCREEN_CENTER = SCREEN_SIZE / 2;
constexpr int GAUGE_SEGMENT_COUNT = 44;
constexpr int GAUGE_TICK_COUNT = 9;
constexpr int SHIFT_LIGHT_COUNT = 10;

// Display hardware and RoboEyes adapter
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_GC9A01 panel;
  lgfx::Bus_SPI bus;
public:
  LGFX() {
    auto busConfig = bus.config();
    busConfig.spi_host = SPI2_HOST;
    busConfig.spi_mode = 0;
    busConfig.freq_write = SPI_HZ;
    busConfig.freq_read = 16000000;
    busConfig.spi_3wire = true;
    busConfig.use_lock = true;
    busConfig.dma_channel = SPI_DMA_CH_AUTO;
    busConfig.pin_sclk = 12;
    busConfig.pin_mosi = 11;
    busConfig.pin_miso = -1;
    busConfig.pin_dc = 9;
    bus.config(busConfig);
    panel.setBus(&bus);
    auto panelConfig = panel.config();
    panelConfig.pin_cs = 10;
    panelConfig.pin_rst = 8;
    panelConfig.pin_busy = -1;
    panelConfig.memory_width = SCREEN_SIZE;
    panelConfig.memory_height = SCREEN_SIZE;
    panelConfig.panel_width = SCREEN_SIZE;
    panelConfig.panel_height = SCREEN_SIZE;
    panelConfig.offset_x = 0;
    panelConfig.offset_y = 0;
    panelConfig.invert = true;
    panelConfig.rgb_order = false;
    panelConfig.readable = false;
    panel.config(panelConfig);
    setPanel(&panel);
  }
};
LGFX lcd;
LGFX_Sprite canvas(&lcd);
// Adapt RoboEyes' monochrome display calls to the existing RGB565 sprite.
struct EyesDisplay {
  bool offline = false;
  uint16_t color(uint8_t monochromeColor) {
    if (!monochromeColor) return 0;
    return offline ? lcd.color565(255, 55, 70) : lcd.color565(35, 210, 255);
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
enum class ConnectionStatus : uint8_t {
  ConnectingWiFi,
  ConnectingObd,
  ObdOffline,
  Connected,
};

struct Telemetry {
  float speed;
  float rpm;
  float temperature;
  float fuel;
  float throttle;
  ConnectionStatus status;
};

// The network task publishes the latest reading for the display loop.
QueueHandle_t telemetryQueue;
TaskHandle_t networkTaskHandle;
uint16_t rgb(uint8_t r, uint8_t g, uint8_t b);
void drawLabel(const char* text, int x, int y, int size, uint16_t color);

// Wi-Fi settings and setup portal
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
void drawWiFiSetupScreen() {
  canvas.fillScreen(rgb(9, 10, 12));
  canvas.drawCircle(120, 120, 118, rgb(40, 43, 48));
  drawLabel("WIFI SETUP", SCREEN_CENTER, 76, 2, rgb(35, 210, 255));
  drawLabel("CONNECT TO MUI-SETUP", SCREEN_CENTER, 111, 1, rgb(245, 245, 245));
  drawLabel("OPEN 192.168.4.1", SCREEN_CENTER, 132, 1, rgb(145, 149, 155));
  drawLabel("SAVE TO RESTART", SCREEN_CENTER, 174, 1, rgb(35, 240, 155));
  canvas.pushSprite(0, 0);
}
void startWiFiSetupPortal() {
  WiFi.setAutoReconnect(false);
  WiFi.mode(WIFI_AP);
  WiFi.softAP("MUI-Setup");
  setupServer.on("/", HTTP_GET, []() {
    setupServer.send(200, "text/html; charset=UTF-8", WIFI_SETUP_PAGE);
  });
  setupServer.on("/save", HTTP_POST, []() {
    String ssid = setupServer.arg("ssid");
    String password = setupServer.arg("password");
    if (!saveWiFiSettings(ssid, password)) {
      setupServer.send(400, "text/plain", "Invalid Wi-Fi settings");
      return;
    }
    setupServer.send(200, "text/html; charset=UTF-8", WIFI_SETTINGS_SAVED_PAGE);
    delay(700);
    ESP.restart();
  });
  setupServer.onNotFound([]() {
    setupServer.sendHeader("Location", "/");
    setupServer.send(302);
  });
  setupServer.begin();
  while (true) {
    setupServer.handleClient();
    delay(2);
  }
}

bool handleWiFiSetupButton() {
  static bool setupOpened = false;
  static bool lastPressed = false;
  static uint32_t changedAt = 0;
  if (setupOpened) return true;

  const uint32_t now = millis();
  const bool pressed = digitalRead(WIFI_SETUP_BUTTON_PIN) == LOW;
  if (pressed != lastPressed) {
    lastPressed = pressed;
    changedAt = now;
  }
  if (!pressed || now - changedAt < BUTTON_DEBOUNCE_MS) return false;

  setupOpened = true;
  xTaskNotifyGive(networkTaskHandle);
  drawWiFiSetupScreen();
  return true;
}

// OBD transport and telemetry polling
Telemetry emptyTelemetry(ConnectionStatus status) {
  return { NAN, NAN, NAN, NAN, NAN, status };
}

WiFiClient obd;

void publishTelemetry(const Telemetry& telemetry) {
  xQueueOverwrite(telemetryQueue, &telemetry);
}

// Only the network task touches Wi-Fi and OBD. Keep the request latched
// while that task unwinds any in-progress adapter command.
bool waitForWiFiSetupRequest(TickType_t timeout = 0) {
  static bool requested = false;
  if (!requested) {
    requested = ulTaskNotifyTake(pdTRUE, timeout) != 0;
  }
  return requested;
}

bool sendObdCommand(const char* command, char* response, size_t capacity) {
  if (waitForWiFiSetupRequest()) return false;
  obd.print(command);
  obd.write('\r');
  size_t length = 0;
  bool overflow = false;
  const uint32_t startedAt = millis();
  while (!waitForWiFiSetupRequest() && millis() - startedAt < 1500) {
    const int received = obd.read();
    if (received == '>') {
      response[length] = '\0';
      return !overflow;
    }
    if (received >= 0) {
      if (length + 1 < capacity) {
        response[length++] = char(received);
      } else {
        overflow = true;
      }
    } else {
      if (!obd.connected()) break;
      delay(2);
    }
  }
  return false;
}
int hexDigitValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}
bool readPid(uint8_t id, int payloadBytes, float& value, float scale = 1, float offset = 0) {
  char request[8];
  char reply[256];
  snprintf(request, sizeof(request), "01%02X", unsigned(id));
  if (!sendObdCommand(request, reply, sizeof(reply))) return false;

  // A completed exchange can still have no reading for this PID.
  value = NAN;
  const int expectedDigits = 4 + payloadBytes * 2;
  const int payloadBits = payloadBytes * 8;
  const uint32_t responseHeader = 0x4100u | id;
  const uint32_t payloadMask = (1u << payloadBits) - 1;
  const char* cursor = reply;
  while (*cursor) {
    uint32_t packedResponse = 0;
    int digits = 0;
    bool valid = true;
    while (*cursor && *cursor != '\r' && *cursor != '\n') {
      const char c = *cursor++;
      if (c == ' ' || c == '\t') continue;
      const int digit = hexDigitValue(c);
      if (digit < 0 || digits >= expectedDigits) {
        valid = false;
        continue;
      }
      packedResponse = (packedResponse << 4) | digit;
      digits++;
    }
    if (*cursor) cursor++;
    if (valid && digits == expectedDigits && (packedResponse >> payloadBits) == responseHeader) {
      value = (packedResponse & payloadMask) * scale + offset;
      break;
    }
  }
  return true;
}

bool initializeObdAdapter() {
  char reply[256];
  for (const char* command : { "ATE0", "ATL0", "ATH0", "ATSP6" }) {
    if (!sendObdCommand(command, reply, sizeof(reply)) || !strstr(reply, "OK")) {
      return false;
    }
  }
  return true;
}

void pollObdUntilWiFiSetup() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(wifiSsid, wifiPassword);
  uint32_t lastWiFiRetryAt = millis();
  while (!waitForWiFiSetupRequest()) {
    if (WiFi.status() != WL_CONNECTED) {
      obd.stop();
      publishTelemetry(emptyTelemetry(ConnectionStatus::ConnectingWiFi));
      if (millis() - lastWiFiRetryAt >= 10000) {
        WiFi.reconnect();
        lastWiFiRetryAt = millis();
      }
      waitForWiFiSetupRequest(pdMS_TO_TICKS(250));
      continue;
    }
    if (!obd.connected()) {
      publishTelemetry(emptyTelemetry(ConnectionStatus::ConnectingObd));
      if (!obd.connect(OBD_IP, OBD_PORT, 3000)) {
        publishTelemetry(emptyTelemetry(ConnectionStatus::ObdOffline));
        waitForWiFiSetupRequest(pdMS_TO_TICKS(1500));
        continue;
      }
      obd.setNoDelay(true);
      if (!initializeObdAdapter()) {
        obd.stop();
        publishTelemetry(emptyTelemetry(ConnectionStatus::ObdOffline));
        waitForWiFiSetupRequest(pdMS_TO_TICKS(1000));
        continue;
      }
    }
    Telemetry reading = emptyTelemetry(ConnectionStatus::Connected);
    // Read the slower PIDs on the first pass, then at 1.5-second intervals.
    uint32_t lastSlowPollAt = millis() - 2000;
    while (WiFi.status() == WL_CONNECTED && obd.connected()) {
      if (!readPid(0x0C, 2, reading.rpm, 0.25f) ||
          !readPid(0x0D, 1, reading.speed)) {
        break;
      }
      publishTelemetry(reading);
      if (millis() - lastSlowPollAt >= 1500) {
        if (!readPid(0x05, 1, reading.temperature, 1, -40) ||
            !readPid(0x2F, 1, reading.fuel, 100.0f / 255) ||
            !readPid(0x11, 1, reading.throttle, 100.0f / 255)) {
          break;
        }
        lastSlowPollAt = millis();
        publishTelemetry(reading);
      }
      if (waitForWiFiSetupRequest(pdMS_TO_TICKS(20))) break;
    }
    obd.stop();
    publishTelemetry(emptyTelemetry(ConnectionStatus::ObdOffline));
    waitForWiFiSetupRequest(pdMS_TO_TICKS(500));
  }
}

void networkTask(void*) {
  if (wifiSsid[0] == '\0') {
    waitForWiFiSetupRequest(portMAX_DELAY);
  } else {
    pollObdUntilWiFiSetup();
  }

  obd.stop();
  startWiFiSetupPortal();
}

// Gauge drawing
uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return lcd.color565(r, g, b);
}
void drawLabel(const char* text, int x, int y, int size, uint16_t color) {
  canvas.setFont(&fonts::Font0);
  canvas.setTextSize(size);
  canvas.setTextColor(color);
  canvas.setTextDatum(middle_center);
  canvas.drawString(text, x, y);
}

void drawLargeNumber(const char* text, int x, int y, uint16_t color) {
  canvas.setFont(&fonts::FreeSansBold24pt7b);
  canvas.setTextSize(1.35f);
  canvas.setTextColor(color);
  canvas.setTextDatum(middle_center);
  canvas.drawString(text, x, y);
}

void gaugePoint(float degrees, float radius, int& x, int& y) {
  const float radians = degrees * DEG_TO_RAD;
  x = lroundf(SCREEN_CENTER + radius * cosf(radians));
  y = lroundf(SCREEN_CENTER + radius * sinf(radians));
}
struct GaugeSegment {
  int x1, y1, x2, y2, x3, y3, x4, y4;
};
GaugeSegment gaugeSegments[GAUGE_SEGMENT_COUNT];
struct GaugeLabel {
  int x, y;
};
GaugeLabel gaugeLabels[GAUGE_TICK_COUNT];

void initGaugeGeometry() {
  constexpr float startAngle = 140.0f;
  constexpr float sweepAngle = 260.0f;
  for (int i = 0; i < GAUGE_SEGMENT_COUNT; i++) {
    const float angle = startAngle + i * sweepAngle / GAUGE_SEGMENT_COUNT;
    GaugeSegment& segment = gaugeSegments[i];
    gaugePoint(angle, 104, segment.x1, segment.y1);
    gaugePoint(angle, 113, segment.x2, segment.y2);
    gaugePoint(angle + 4.4f, 113, segment.x3, segment.y3);
    gaugePoint(angle + 4.4f, 104, segment.x4, segment.y4);
  }
  for (int i = 0; i < GAUGE_TICK_COUNT; i++) {
    const float angle = startAngle + i * sweepAngle / (GAUGE_TICK_COUNT - 1);
    gaugePoint(angle, 92, gaugeLabels[i].x, gaugeLabels[i].y);
  }
}

void drawGaugeSegment(int index, uint16_t color) {
  const GaugeSegment& segment = gaugeSegments[index];
  canvas.fillTriangle(segment.x1, segment.y1, segment.x2, segment.y2, segment.x3, segment.y3, color);
  canvas.fillTriangle(segment.x1, segment.y1, segment.x3, segment.y3, segment.x4, segment.y4, color);
}

void drawReadingBar(int x, int y, int width, float fraction, uint16_t color) {
  canvas.fillRect(x, y, width, 2, rgb(45, 48, 52));
  if (!isnan(fraction)) {
    const int filled = lroundf(width * constrain(fraction, 0.0f, 1.0f));
    canvas.fillRect(x, y, filled, 2, color);
  }
}
const char* connectionMessage(ConnectionStatus status, const char* connectedMessage) {
  switch (status) {
    case ConnectionStatus::ConnectingWiFi: return "CONNECTING WIFI";
    case ConnectionStatus::ConnectingObd: return "CONNECTING OBD";
    case ConnectionStatus::ObdOffline: return "OBD OFFLINE";
    case ConnectionStatus::Connected: return connectedMessage;
  }
  return "OBD OFFLINE";
}

void drawSpeedArc(float litSegments, uint16_t track) {
  const uint16_t green = rgb(35, 240, 155);
  const uint16_t yellow = rgb(255, 200, 40);
  const uint16_t red = rgb(255, 40, 60);
  for (int i = 0; i < GAUGE_SEGMENT_COUNT; i++) {
    const uint16_t zoneColor = i < 25 ? green : (i < 34 ? yellow : red);
    drawGaugeSegment(i, i < litSegments ? zoneColor : track);
  }
}

void drawShiftLights(float rpm, bool shiftNow, uint16_t track) {
  const uint16_t green = rgb(35, 240, 155);
  const uint16_t yellow = rgb(255, 200, 40);
  const uint16_t red = rgb(255, 40, 60);
  for (int i = 0; i < SHIFT_LIGHT_COUNT; i++) {
    const bool lit = shiftNow ? (millis() / 160) % 2 == 0 : rpm >= 3800 + i * 410;
    const uint16_t zoneColor = i < 4 ? green : (i < 7 ? yellow : red);
    canvas.fillRect(70 + i * 10, 49, 8, 5, lit ? zoneColor : track);
  }
}

void drawDashboard(const Telemetry& reading) {
  const uint16_t white = rgb(245, 245, 245);
  const uint16_t muted = rgb(145, 149, 155);
  const uint16_t green = rgb(35, 240, 155);
  const uint16_t red = rgb(255, 40, 60);
  const uint16_t track = rgb(40, 43, 48);

  canvas.fillScreen(rgb(9, 10, 12));
  canvas.drawCircle(SCREEN_CENTER, SCREEN_CENTER, 118, track);
  canvas.drawCircle(SCREEN_CENTER, SCREEN_CENTER, 117, track);
  const float speedFraction = isnan(reading.speed)
      ? 0.0f : constrain(reading.speed / MAX_SPEED, 0.0f, 1.0f);
  drawSpeedArc(ceilf(speedFraction * GAUGE_SEGMENT_COUNT), track);

  static const char* const ticks[GAUGE_TICK_COUNT] = {
    "0", "25", "50", "75", "100", "125", "150", "175", "200"
  };
  for (int i = 0; i < GAUGE_TICK_COUNT; i++) {
    drawLabel(ticks[i], gaugeLabels[i].x, gaugeLabels[i].y, 1, i >= 7 ? red : muted);
  }

  const bool shiftNow = reading.status == ConnectionStatus::Connected && reading.rpm >= SHIFT_RPM;
  drawShiftLights(reading.rpm, shiftNow, track);
  drawLabel("M U I", SCREEN_CENTER, 65, 1, red);

  char text[24];
  if (isnan(reading.speed)) strcpy(text, "--");
  else snprintf(text, sizeof(text), "%.0f", reading.speed);
  drawLargeNumber(text, SCREEN_CENTER, 105, white);
  drawLabel("K M / H", SCREEN_CENTER, 137, 1, muted);

  if (isnan(reading.rpm)) strcpy(text, "-- RPM");
  else snprintf(text, sizeof(text), "%.0f RPM", reading.rpm);
  drawLabel(text, SCREEN_CENTER, 153, 2, shiftNow ? red : white);

  drawLabel("TEMP", 72, 173, 1, muted);
  drawLabel("FUEL", 168, 173, 1, muted);
  if (isnan(reading.temperature)) strcpy(text, "--");
  else snprintf(text, sizeof(text), "%.0f C", reading.temperature);
  drawLabel(text, 72, 185, 1, white);
  if (isnan(reading.fuel)) strcpy(text, "--");
  else snprintf(text, sizeof(text), "%.0f%%", reading.fuel);
  drawLabel(text, 168, 185, 1, white);
  drawReadingBar(56, 194, 32, (reading.temperature - 40) / 90, green);
  drawReadingBar(152, 194, 32, reading.fuel / 100, green);

  canvas.fillRect(105, 165, 30, 32, rgb(24, 26, 30));
  canvas.drawRect(105, 165, 30, 32, shiftNow ? red : track);
  drawLabel("-", SCREEN_CENTER, 181, 3, white);  // Gear unavailable via standard PIDs
  const char* status = shiftNow ? "SHIFT NOW" : connectionMessage(reading.status, "OBD CONNECTED");
  drawLabel(status, SCREEN_CENTER, 211, 1, shiftNow ? red : muted);
  canvas.pushSprite(0, 0);
}

float smoothReading(float current, float target, float elapsedSeconds, float rate) {
  if (isnan(current) || isnan(target)) return target;
  return current + (target - current) * (1 - expf(-elapsedSeconds * rate));
}

// Idle and startup screens
void drawRobot(uint32_t now, bool offline) {
  eyesDisplay.offline = offline;
  eyes.setMood(offline ? TIRED : DEFAULT);
  // Keep the gaze near the center so the eyes remain inside the round panel.
  static const int gazeX[] = { 58, 50, 66, 58 };
  static const int gazeY[] = { 88, 84, 84, 96 };
  const int gaze = (now / 3000) % 4;
  eyes.eyeLxNext = gazeX[gaze];
  eyes.eyeLyNext = gazeY[gaze];
  eyes.update();
}

void startupAnimation() {
  constexpr uint32_t minDurationMs = 2800;
  constexpr uint32_t sweepDurationMs = 1900;
  const uint32_t startedAt = millis();
  const uint16_t dark = rgb(9, 10, 12);
  const uint16_t track = rgb(35, 39, 43);
  const uint16_t green = rgb(35, 240, 155);
  const uint16_t red = rgb(255, 40, 60);
  const uint16_t white = rgb(245, 245, 245);

  for (;;) {
    if (handleWiFiSetupButton()) return;

    const uint32_t elapsed = millis() - startedAt;
    Telemetry reading = emptyTelemetry(ConnectionStatus::ConnectingWiFi);
    xQueuePeek(telemetryQueue, &reading, 0);
    if (elapsed >= STARTUP_TIMEOUT_MS ||
        (elapsed >= minDurationMs &&
         (wifiSsid[0] == '\0' || reading.status == ConnectionStatus::Connected))) {
      break;
    }

    const float progress = constrain(elapsed / float(sweepDurationMs), 0.0f, 1.0f);
    const float eased = progress * progress * (3.0f - 2.0f * progress);
    canvas.fillScreen(dark);
    canvas.drawCircle(SCREEN_CENTER, SCREEN_CENTER, 118, track);
    drawSpeedArc(eased * GAUGE_SEGMENT_COUNT, track);

    const bool flash = elapsed > sweepDurationMs && (elapsed / 150) % 2 == 0;
    for (int i = 0; i < SHIFT_LIGHT_COUNT; i++) {
      const uint16_t lightColor = flash ? red : (i < eased * SHIFT_LIGHT_COUNT ? green : track);
      canvas.fillRect(70 + i * 10, 57, 8, 5, lightColor);
    }

    drawLabel("R A C E  /", SCREEN_CENTER, 87, 2, white);
    drawLargeNumber("MUI", SCREEN_CENTER, 123, white);
    const char* message = elapsed < sweepDurationMs
        ? "SYSTEM CHECK" : connectionMessage(reading.status, "READY");
    drawLabel(message, SCREEN_CENTER, 169, 1, reading.status == ConnectionStatus::ObdOffline ? red : green);
    canvas.fillRect(72, 186, 96, 3, track);
    canvas.fillRect(72, 186, lroundf(96 * eased), 3, green);
    canvas.pushSprite(0, 0);
    delay(1);
  }
}

// Arduino entry points
void setup() {
  Serial.begin(115200);
  pinMode(WIFI_SETUP_BUTTON_PIN, INPUT_PULLUP);
  lcd.init();
  lcd.setRotation(0);
  canvas.setColorDepth(16);
  initGaugeGeometry();
  if (!canvas.createSprite(SCREEN_SIZE, SCREEN_SIZE)) {
    Serial.println("Sprite allocation failed");
    while (true) delay(1000);
  }

  eyes.begin(SCREEN_SIZE, SCREEN_SIZE, 60);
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

  telemetryQueue = xQueueCreate(1, sizeof(Telemetry));
  if (!telemetryQueue) {
    Serial.println("Queue allocation failed");
    while (true) delay(1000);
  }
  publishTelemetry(emptyTelemetry(ConnectionStatus::ConnectingWiFi));
  if (xTaskCreatePinnedToCore(networkTask, "OBD", 8192, nullptr, 1, &networkTaskHandle, 0) != pdPASS) {
    Serial.println("Task creation failed");
    while (true) delay(1000);
  }

  startupAnimation();
}

void loop() {
  if (handleWiFiSetupButton()) {
    delay(10);
    return;
  }

  static Telemetry target = emptyTelemetry(ConnectionStatus::ConnectingWiFi);
  static Telemetry displayed = emptyTelemetry(ConnectionStatus::ConnectingWiFi);
  static uint32_t lastFrameAt = millis();
  static Telemetry lastLive = emptyTelemetry(ConnectionStatus::ConnectingWiFi);
  static uint32_t lastLiveAt = 0;
  static bool hasLiveReading = false;
  static uint32_t stoppedAt = 0;
  static bool timingStop = false;

  const uint32_t now = millis();
  if (now - lastFrameAt < FRAME_INTERVAL_MS) {
    delay(1);
    return;
  }
  const float elapsedSeconds = (now - lastFrameAt) / 1000.0f;
  lastFrameAt = now;
  xQueuePeek(telemetryQueue, &target, 0);

  const bool connected = target.status == ConnectionStatus::Connected;
  const bool stopped = connected && target.speed == 0;
  if (stopped && !timingStop) stoppedAt = now;
  timingStop = stopped;
  const bool idle = timingStop && now - stoppedAt >= ROBOT_IDLE_MS;

  // Keep recent readings briefly so smoothing can resume when OBD reconnects.
  if (connected) {
    lastLive = target;
    lastLiveAt = now;
    hasLiveReading = true;
  } else if (hasLiveReading && now - lastLiveAt < READING_HOLD_MS) {
    const ConnectionStatus status = target.status;
    target = lastLive;
    target.status = status;
  }

  displayed.speed = smoothReading(displayed.speed, target.speed, elapsedSeconds, 12);
  displayed.rpm = smoothReading(displayed.rpm, target.rpm, elapsedSeconds, 16);
  displayed.temperature = target.temperature;
  displayed.fuel = target.fuel;
  displayed.status = target.status;

  if (!connected || idle) {
    drawRobot(now, !connected);
  } else {
    drawDashboard(displayed);
  }
}
