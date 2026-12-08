#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <LovyanGFX.hpp>
#include <math.h>
#include <FluxGarage_RoboEyes.h>
#include <esp_system.h>
#include "gauge_settings.h"
#include "alert_settings.h"
#include "alert_setup_page.h"
#include "bluetooth_setup.h"
#include "setup_font.h"
#include "wifi_off_icon.h"
#include "wifi_setup_page.h"

// Wi-Fi credentials are configured from the MUI-Setup access point and stored
// in NVS.  Keeping them out of the source makes it safe to share this sketch.
char wifiSsid[33] = {};
char wifiPassword[65] = {};
WebServer setupServer(80);
Preferences preferences;
GaugeKind gaugeLayout[PANEL_COUNT];
AlertSettings alertSettings = defaultAlertSettings();
const IPAddress OBD_IP(192, 168, 1, 4);
constexpr uint16_t OBD_PORT = 35000;
constexpr float MAX_RPM = 8000;
constexpr int MAX_SPEED = 200;
constexpr uint32_t SPI_HZ = 60000000;
constexpr bool MIRROR_CENTER_DISPLAY = false; // Enable only to test all three panels with the same image.
constexpr uint32_t DISPLAY_POLL_INTERVAL_MS = 5;
constexpr uint32_t DISPLAY_FRAME_INTERVAL_MS = 25;
constexpr uint32_t READING_HOLD_MS = 5000;
constexpr uint32_t STARTUP_TIMEOUT_MS = 10000;
constexpr uint32_t ROBOT_IDLE_MS = 10000;
constexpr int WIFI_SETUP_BUTTON_PIN = 0; // ESP32-S3 BOOT, active low
constexpr uint32_t BUTTON_DEBOUNCE_MS = 35;
constexpr int SCREEN_SIZE = 240;
constexpr int SCREEN_CENTER = SCREEN_SIZE / 2;
constexpr int CENTER_CS_PIN = 10;
constexpr int RPM_CS_PIN = 13;
constexpr int ENGINE_CS_PIN = 14;
constexpr int DISPLAY_RESET_PIN = 8;
constexpr int GAUGE_SEGMENT_COUNT = 44;
constexpr int GAUGE_TICK_COUNT = 3;
constexpr int SHIFT_LIGHT_COUNT = 10;

enum class ConnectionStatus : uint8_t
{
  ConnectingWiFi,
  ConnectingObd,
  ObdOffline,
  Connected,
};

struct Telemetry
{
  float speed;
  float rpm;
  float temperature;
  float fuel;
  float throttle;
  ConnectionStatus status;
};

enum class GaugeTone : uint8_t { Live, Unavailable, Warning, Critical };
enum class InvalidWiFiField : uint8_t { None, Ssid, Password };

struct GaugeFrame
{
  int values[GAUGE_METRIC_SLOTS];
  ConnectionStatus connection;
  bool shiftFlash;
  int barValue;
  GaugeMetric alertMetric;
  AlertLevel alert;
};

struct GaugeStatus
{
  const char *label;
  GaugeTone tone;
};

// Display hardware and RoboEyes adapter
class DisplayBus : public lgfx::Bus_SPI
{
  bool initialized = false;

public:
  bool init() override
  {
    // Each panel calls init, but reconfiguring an active shared SPI host is unnecessary.
    if (!initialized)
      initialized = lgfx::Bus_SPI::init();
    return initialized;
  }

  void release() override
  {
    lgfx::Bus_SPI::release();
    initialized = false;
  }
};
DisplayBus displayBus;

class LGFX : public lgfx::LGFX_Device
{
  lgfx::Panel_GC9A01 panel;

public:
  explicit LGFX(int csPin, int resetPin = -1)
  {
    panel.setBus(&displayBus);
    auto panelConfig = panel.config();
    panelConfig.pin_cs = csPin;
    panelConfig.pin_rst = resetPin;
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
// The center panel owns the physical reset shared by all three panels.
LGFX lcd(CENTER_CS_PIN, DISPLAY_RESET_PIN);
LGFX rpmLcd(RPM_CS_PIN);
LGFX engineLcd(ENGINE_CS_PIN);
LGFX *const panels[PANEL_COUNT] = {&rpmLcd, &lcd, &engineLcd};
LGFX_Sprite canvas(&lcd);
void drawLabel(const char *text, int x, int y, int size, uint16_t color);
uint16_t connectionColor(ConnectionStatus status);

void initDisplays()
{
  auto config = displayBus.config();
  config.spi_host = SPI2_HOST;
  config.spi_mode = 0;
  config.freq_write = SPI_HZ;
  config.freq_read = 16000000;
  config.spi_3wire = true;
  config.use_lock = true;
  config.dma_channel = SPI_DMA_CH_AUTO;
  config.pin_sclk = 12;
  config.pin_mosi = 11;
  config.pin_miso = -1;
  config.pin_dc = 9;
  displayBus.config(config);

  // Deselect every panel before the first initialization writes to the bus.
  for (const int pin : {CENTER_CS_PIN, RPM_CS_PIN, ENGINE_CS_PIN})
  {
    lgfx::gpio_hi(pin);
    lgfx::pinMode(pin, lgfx::pin_mode_t::output);
  }
  lcd.init();
  rpmLcd.init_without_reset();
  engineLcd.init_without_reset();
  const uint16_t startupColor = MIRROR_CENTER_DISPLAY ? lcd.color565(255, 0, 255) : 0;
  for (LGFX *display : {&lcd, &rpmLcd, &engineLcd})
  {
    display->setRotation(0);
    display->fillScreen(startupColor);
  }
  if (MIRROR_CENTER_DISPLAY)
    delay(1000);
}

void pushAllFrames()
{
  for (LGFX *panel : panels)
    canvas.pushSprite(panel, 0, 0);
}

void pushCenterFrame()
{
  if (MIRROR_CENTER_DISPLAY)
    pushAllFrames();
  else
    canvas.pushSprite(0, 0);
}

// Adapt RoboEyes' monochrome display calls to the existing RGB565 sprite.
struct EyesDisplay
{
  ConnectionStatus connection = ConnectionStatus::ConnectingWiFi;
  const char *statusMessage = nullptr;
  uint16_t color(uint8_t monochromeColor)
  {
    if (!monochromeColor)
      return 0;
    return connectionColor(connection);
  }
  void clearDisplay()
  {
    canvas.fillScreen(0);
  }
  void fillRoundRect(int x, int y, int w, int h, int r, uint8_t c)
  {
    canvas.fillRoundRect(x, y, w, h, r, color(c));
  }
  void fillTriangle(int x1, int y1, int x2, int y2, int x3, int y3, uint8_t c)
  {
    canvas.fillTriangle(x1, y1, x2, y2, x3, y3, color(c));
  }
  void display()
  {
    if (connection != ConnectionStatus::Connected)
    {
      bool oldSwap = canvas.getSwapBytes();
      canvas.setSwapBytes(true);
      canvas.pushImage(104, 24, 32, 32, WIFI_OFF_ICON);
      canvas.setSwapBytes(oldSwap);
    }
    if (statusMessage)
      drawLabel(statusMessage, SCREEN_CENTER, 200, 1, connectionColor(connection));
    pushCenterFrame();
  }
};
EyesDisplay eyesDisplay;
RoboEyes<EyesDisplay> eyes(eyesDisplay);

// The network task publishes the latest reading for the display loop.
QueueHandle_t telemetryQueue;
TaskHandle_t networkTaskHandle;
uint16_t rgb(uint8_t r, uint8_t g, uint8_t b);

// Wi-Fi settings and setup portal
bool saveWiFiSettings(const String &ssid, const String &password)
{
  if (!preferences.begin("mui-wifi", false))
    return false;
  bool saved = preferences.putString("ssid", ssid) == ssid.length() &&
               preferences.putString("password", password) == password.length();
  preferences.end();
  return saved;
}
void loadWiFiSettings()
{
  if (!preferences.begin("mui-wifi", true))
    return;
  String ssid = preferences.getString("ssid", "");
  String password = preferences.getString("password", "");
  preferences.end();
  ssid.toCharArray(wifiSsid, sizeof(wifiSsid));
  password.toCharArray(wifiPassword, sizeof(wifiPassword));
}

void loadGaugeLayout()
{
  for (unsigned i = 0; i < PANEL_COUNT; ++i)
    gaugeLayout[i] = DEFAULT_GAUGES[i];
  Preferences settings;
  if (settings.begin("mui-display", true))
  {
    unpackGaugeLayout(settings.getUInt("layout", 0), gaugeLayout);
    settings.end();
  }
}

bool saveGaugeLayout(const GaugeKind *layout)
{
  Preferences settings;
  if (!settings.begin("mui-display", false))
    return false;
  const uint32_t packed = packGaugeLayout(layout);
  const bool saved = settings.getUInt("layout", 0) == packed || settings.putUInt("layout", packed) == sizeof(packed);
  settings.end();
  return saved;
}

void loadAlertSettings()
{
  Preferences settings;
  if (!settings.begin("mui-display", true))
    return;
  AlertSettings stored{};
  if (settings.getBytesLength("alerts") == sizeof(stored) &&
      settings.getBytes("alerts", &stored, sizeof(stored)) == sizeof(stored) && validAlertSettings(stored))
    alertSettings = stored;
  settings.end();
}

bool saveAlertSettings(const AlertSettings &selected)
{
  Preferences settings;
  if (!settings.begin("mui-display", false))
    return false;
  const bool saved = settings.putBytes("alerts", &selected, sizeof(selected)) == sizeof(selected);
  settings.end();
  return saved;
}

String alertPreviewConfig()
{
  String json = "{\"rules\":{";
  for (unsigned i = 0; i < ALERT_METRIC_COUNT; ++i)
  {
    const AlertMetric &metric = ALERT_METRICS[i];
    const AlertThreshold &rule = alertSettings.thresholds[i];
    if (i) json += ',';
    json += "\"";
    json += metric.key;
    json += "\":[";
    json += rule.warning;
    json += ',';
    json += rule.danger;
    json += ',';
    json += rule.descending ? "true" : "false";
    json += ",\"";
    json += alertLabel(metric, rule, AlertLevel::Warning);
    json += "\",\"";
    json += alertLabel(metric, rule, AlertLevel::Danger);
    json += "\"]";
  }
  json += "},\"panels\":[";
  for (unsigned i = 0; i < PANEL_COUNT; ++i)
  {
    if (i) json += ',';
    json += '[';
    json += unsigned(alertSettings.panels[i].bar);
    json += ',';
    json += unsigned(alertSettings.panels[i].minimum);
    json += ']';
  }
  json += "]}";
  return json;
}

String gaugeOptionsHtml(GaugeKind selected)
{
  static constexpr const char *groupLabels[] = {"ความเร็ว", "หลายค่าในจอเดียว", "ค่าเดียว"};
  String html;
  html.reserve(1600);
  for (unsigned group = 0; group < sizeof(groupLabels) / sizeof(groupLabels[0]); ++group)
  {
    html += "<optgroup label=\"";
    html += groupLabels[group];
    html += "\">";
    for (unsigned i = 0; i < GAUGE_OPTION_COUNT; ++i)
    {
      const GaugeOption &option = GAUGE_OPTIONS[i];
      if (unsigned(option.group) != group)
        continue;
      html += "<option value=\"";
      html += option.id;
      html += i == unsigned(selected) ? "\" selected>" : "\">";
      html += option.label;
      html += "</option>";
    }
    html += "</optgroup>";
  }
  return html;
}

void sendSetupPage(int status, const char *message, const GaugeKind *layout)
{
  String page(WIFI_SETUP_PAGE);
  page.replace("{{LEFT}}", gaugeOptionsHtml(layout[0]));
  page.replace("{{CENTER}}", gaugeOptionsHtml(layout[1]));
  page.replace("{{RIGHT}}", gaugeOptionsHtml(layout[2]));
  page.replace("{{NOTICE}}", message);
  page.replace("{{SPEED_MAX}}", String(MAX_SPEED));
  page.replace("{{ALERT_CONFIG}}", alertPreviewConfig());
  setupServer.sendHeader("Cache-Control", "no-store");
  setupServer.send(status, "text/html; charset=UTF-8", page);
}

void sendWiFiSetupPage(int status, const char *message, String ssid, InvalidWiFiField invalidField)
{
  String page(WIFI_NETWORK_PAGE);
  page.replace("{{WIFI_ERROR}}", message);
  page.replace("{{SSID_INVALID}}", invalidField == InvalidWiFiField::Ssid ? "aria-invalid=\"true\" aria-describedby=\"ssid-help network-error\"" : "aria-describedby=\"ssid-help\"");
  page.replace("{{PASSWORD_ERROR_ID}}", invalidField == InvalidWiFiField::Password ? " network-error" : "");
  page.replace("{{PASSWORD_INVALID}}", invalidField == InvalidWiFiField::Password ? "aria-invalid=\"true\"" : "");
  // Only the SSID is returned to the form, escaped for a double-quoted HTML attribute.
  ssid.replace("&", "&amp;");
  ssid.replace("\"", "&quot;");
  ssid.replace("<", "&lt;");
  ssid.replace(">", "&gt;");
  page.replace("{{SSID}}", ssid);
  setupServer.sendHeader("Cache-Control", "no-store");
  setupServer.send(status, "text/html; charset=UTF-8", page);
}

void finishSetup()
{
  setupServer.send_P(200, "text/html; charset=UTF-8", WIFI_SETTINGS_SAVED_PAGE);
  delay(1000);
  ESP.restart();
}

void appendSelectOption(String &html, const char *label, unsigned value, unsigned selected)
{
  html += "<option value=\"";
  html += value;
  html += value == selected ? "\" selected>" : "\">";
  html += label;
  html += "</option>";
}

void appendAlertNumber(String &html, const AlertMetric &metric, const char *field, int value, int defaults)
{
  html += "<label>";
  html += field;
  html += "<input type=\"number\" required step=\"1\" name=\"";
  html += metric.key;
  html += field;
  html += "\" min=\"";
  html += metric.minimum;
  html += "\" max=\"";
  html += metric.maximum;
  html += "\" value=\"";
  html += value;
  html += "\" data-default=\"";
  html += defaults;
  html += "\"></label>";
}

void sendAlertSetupPage(int status, const char *message, const AlertSettings &selected)
{
  String html;
  html.reserve(4200);
  for (unsigned i = 0; i < ALERT_METRIC_COUNT; ++i)
  {
    const AlertMetric &metric = ALERT_METRICS[i];
    const AlertThreshold &rule = selected.thresholds[i];
    html += "<fieldset class=\"rule\"><legend>";
    html += metric.label;
    html += " (";
    html += metric.unit;
    html += ")</legend><div class=\"rule-controls\"><label>แจ้งเตือนเมื่อ<select name=\"";
    html += metric.key;
    html += "Direction\" data-default=\"";
    html += unsigned(metric.defaults.descending);
    html += "\">";
    appendSelectOption(html, "ค่าสูงขึ้น", 0, rule.descending);
    appendSelectOption(html, "ค่าต่ำลง", 1, rule.descending);
    html += "</select></label>";
    appendAlertNumber(html, metric, "Warning", rule.warning, metric.defaults.warning);
    appendAlertNumber(html, metric, "Danger", rule.danger, metric.defaults.danger);
    html += "<button type=\"button\" hidden aria-label=\"คืนค่าเริ่มต้น";
    html += metric.label;
    html += "\">คืนค่าเริ่มต้น</button></div><p class=\"ranges\" aria-live=\"polite\"></p></fieldset>";
  }
  String page(ALERT_SETUP_PAGE);
  page.replace("{{ALERT_ERROR}}", message);
  page.replace("{{ALERT_RULES}}", html);
  html = "";
  static constexpr const char *positions[] = {"จอซ้าย", "จอกลาง", "จอขวา"};
  for (unsigned i = 0; i < PANEL_COUNT; ++i)
  {
    const PanelAlertSettings &panel = selected.panels[i];
    html += "<fieldset class=\"panel-fields\"><legend>";
    html += positions[i];
    html += "</legend><div class=\"panel-controls\"><label>แสดงบนแถบ<select name=\"bar";
    html += i;
    html += "\">";
    appendSelectOption(html, "สถานะอัตโนมัติ", 0, unsigned(panel.bar));
    appendSelectOption(html, "ซ่อนแถบเมื่อไม่มีคำเตือน", 1, unsigned(panel.bar));
    for (unsigned j = 0; j < ALERT_METRIC_COUNT; ++j)
      appendSelectOption(html, ALERT_METRICS[j].label, j + unsigned(StatusBarMode::Speed), unsigned(panel.bar));
    html += "</select></label><label>ระดับที่ขึ้นแทนแถบ<select name=\"level";
    html += i;
    html += "\">";
    appendSelectOption(html, "Normal · ทุกระดับ", 0, unsigned(panel.minimum));
    appendSelectOption(html, "Warning · ขึ้นไป", 1, unsigned(panel.minimum));
    appendSelectOption(html, "Danger · เท่านั้น", 2, unsigned(panel.minimum));
    html += "</select></label></div></fieldset>";
  }
  page.replace("{{ALERT_PANELS}}", html);
  setupServer.sendHeader("Cache-Control", "no-store");
  setupServer.send(status, "text/html; charset=UTF-8", page);
}

bool readAlertField(const String &name, int minimum, int maximum, int &value)
{
  const String input = setupServer.arg(name);
  const char *start = input.c_str();
  char *end;
  const double parsed = strtod(start, &end);
  if (end == start || *end || !isfinite(parsed) || parsed < minimum || parsed > maximum || floor(parsed) != parsed)
    return false;
  value = int(parsed);
  return true;
}

void handleAlertSave()
{
  AlertSettings selected = alertSettings;
  const AlertMetric *invalidMetric = nullptr;
  for (unsigned i = 0; i < ALERT_METRIC_COUNT; ++i)
  {
    const AlertMetric &metric = ALERT_METRICS[i];
    const String key(metric.key);
    AlertThreshold &threshold = selected.thresholds[i];
    int field;
    const bool directionOk = readAlertField(key + "Direction", 0, 1, field);
    if (directionOk) threshold.descending = field;
    const bool warningOk = readAlertField(key + "Warning", metric.minimum, metric.maximum, field);
    if (warningOk) threshold.warning = field;
    const bool dangerOk = readAlertField(key + "Danger", metric.minimum, metric.maximum, field);
    if (dangerOk) threshold.danger = field;
    if ((!directionOk || !warningOk || !dangerOk || !validThreshold(metric, threshold)) && !invalidMetric)
      invalidMetric = &metric;
  }
  bool panelOk = true;
  for (unsigned i = 0; i < PANEL_COUNT; ++i)
  {
    int field;
    if (readAlertField(String("bar") + i, 0, unsigned(StatusBarMode::Throttle), field))
      selected.panels[i].bar = StatusBarMode(field);
    else
      panelOk = false;
    if (readAlertField(String("level") + i, 0, unsigned(AlertLevel::Danger), field))
      selected.panels[i].minimum = AlertLevel(field);
    else
      panelOk = false;
  }
  if (invalidMetric)
  {
    String message = "ตรวจสอบเกณฑ์ ";
    message += invalidMetric->label;
    message += " ให้ Warning และ Danger เรียงตามทิศทางที่เลือก";
    sendAlertSetupPage(400, message.c_str(), selected);
  }
  else if (!panelOk)
    sendAlertSetupPage(400, "ตรวจสอบตัวเลือกแถบสถานะของแต่ละจอ", selected);
  else if (!saveAlertSettings(selected))
    sendAlertSetupPage(500, "MUI บันทึกการแจ้งเตือนไม่สำเร็จ ลองบันทึกอีกครั้ง", selected);
  else
    finishSetup();
}

void handleWiFiSave()
{
  const String ssid = setupServer.arg("ssid");
  const String password = setupServer.arg("password");
  if (ssid.isEmpty() || ssid.length() > 32)
  {
    sendWiFiSetupPage(400, "กรอกชื่อเครือข่ายให้มีความยาว 1–32 ไบต์", ssid, InvalidWiFiField::Ssid);
    return;
  }
  if (password.length() > 63)
  {
    sendWiFiSetupPage(400, "รหัสผ่านยาวเกิน 63 ไบต์ ตรวจสอบแล้วลองอีกครั้ง", ssid, InvalidWiFiField::Password);
    return;
  }
  if (!saveWiFiSettings(ssid, password))
  {
    sendWiFiSetupPage(500, "MUI บันทึกการตั้งค่า Wi-Fi ไม่สำเร็จ หากใช้รหัสผ่าน ให้กรอกใหม่ก่อนลองอีกครั้ง", ssid, InvalidWiFiField::None);
    return;
  }
  finishSetup();
}

void handleGaugeSave()
{
  static constexpr const char *fields[PANEL_COUNT] = {"left", "center", "right"};
  GaugeKind selected[PANEL_COUNT];
  for (unsigned i = 0; i < PANEL_COUNT; ++i)
  {
    const String value = setupServer.arg(fields[i]);
    unsigned option = 0;
    while (option < GAUGE_OPTION_COUNT && value != GAUGE_OPTIONS[option].id)
      ++option;
    if (option == GAUGE_OPTION_COUNT)
    {
      sendSetupPage(400, "เลือกหน้าปัดให้ครบทั้งสามจอแล้วลองอีกครั้ง", gaugeLayout);
      return;
    }
    selected[i] = GaugeKind(option);
  }
  if (!saveGaugeLayout(selected))
  {
    sendSetupPage(500, "บันทึกหน้าปัดไม่ได้ ลองกดบันทึกอีกครั้ง", selected);
    return;
  }
  finishSetup();
}

void drawWiFiSetupScreen()
{
  if (!MIRROR_CENTER_DISPLAY)
  {
    rpmLcd.fillScreen(0);
    engineLcd.fillScreen(0);
  }
  canvas.fillScreen(rgb(9, 10, 12));
  canvas.drawCircle(120, 120, 118, rgb(40, 43, 48));
  drawLabel("MUI SETUP", SCREEN_CENTER, 76, 2, rgb(104, 227, 244));
  drawLabel("CONNECT TO MUI-SETUP", SCREEN_CENTER, 111, 1, rgb(245, 245, 245));
  drawLabel("OPEN 192.168.4.1", SCREEN_CENTER, 132, 1, rgb(145, 149, 155));
  drawLabel("SAVE TO RESTART", SCREEN_CENTER, 174, 1, rgb(35, 240, 155));
  pushCenterFrame();
}
void startWiFiSetupPortal()
{
  WiFi.setAutoReconnect(false);
  WiFi.mode(WIFI_OFF);
  prepareBluetoothSetup();
  WiFi.mode(WIFI_AP);
  WiFi.softAP("MUI-Setup");
  setupServer.on("/", HTTP_GET, []()
                 { sendSetupPage(200, "", gaugeLayout); });
  setupServer.on("/setup-font.woff2", HTTP_GET, []()
                 { setupServer.send_P(200, "font/woff2", reinterpret_cast<const char *>(MUI_SETUP_FONT), sizeof(MUI_SETUP_FONT)); });
  setupServer.on("/wifi", HTTP_GET, []()
                 { sendWiFiSetupPage(200, "", "", InvalidWiFiField::None); });
  setupServer.on("/alerts", HTTP_GET, []()
                 { sendAlertSetupPage(200, "", alertSettings); });
  setupServer.on("/alerts", HTTP_POST, handleAlertSave);
  setupServer.on("/gauges", HTTP_POST, handleGaugeSave);
  setupServer.on("/save", HTTP_POST, handleWiFiSave);
  registerBluetoothSetupRoutes(setupServer);
  setupServer.onNotFound([]()
                         {
    setupServer.sendHeader("Location", "/");
    setupServer.send(302); });
  setupServer.begin();
  while (true)
  {
    setupServer.handleClient();
    delay(2);
  }
}

bool handleWiFiSetupButton()
{
  static bool setupOpened = false;
  static bool lastPressed = false;
  static uint32_t changedAt = 0;
  if (setupOpened)
    return true;

  const uint32_t now = millis();
  const bool pressed = digitalRead(WIFI_SETUP_BUTTON_PIN) == LOW;
  if (pressed != lastPressed)
  {
    lastPressed = pressed;
    changedAt = now;
  }
  if (!pressed || now - changedAt < BUTTON_DEBOUNCE_MS)
    return false;

  setupOpened = true;
  drawWiFiSetupScreen();
  // The display retains the setup screen until restart. Release the drawing
  // buffer before Wi-Fi and Bluetooth reserve their internal memory.
  for (LGFX *panel : panels)
    panel->waitDMA();
  canvas.deleteSprite();
  xTaskNotifyGive(networkTaskHandle);
  return true;
}

// OBD transport and telemetry polling
Telemetry emptyTelemetry(ConnectionStatus status)
{
  return {NAN, NAN, NAN, NAN, NAN, status};
}

WiFiClient obd;

void publishTelemetry(const Telemetry &telemetry)
{
  xQueueOverwrite(telemetryQueue, &telemetry);
}

// Only the network task touches Wi-Fi and OBD. Keep the request latched
// while that task unwinds any in-progress adapter command.
bool waitForWiFiSetupRequest(TickType_t timeout = 0)
{
  static bool requested = false;
  if (!requested)
  {
    requested = ulTaskNotifyTake(pdTRUE, timeout) != 0;
  }
  return requested;
}

bool sendObdCommand(const char *command, char *response, size_t capacity)
{
  if (waitForWiFiSetupRequest())
    return false;
  obd.print(command);
  obd.write('\r');
  size_t length = 0;
  bool overflow = false;
  const uint32_t startedAt = millis();
  while (!waitForWiFiSetupRequest() && millis() - startedAt < 1500)
  {
    const int received = obd.read();
    if (received == '>')
    {
      response[length] = '\0';
      return !overflow;
    }
    if (received >= 0)
    {
      if (length + 1 < capacity)
      {
        response[length++] = char(received);
      }
      else
      {
        overflow = true;
      }
    }
    else
    {
      if (!obd.connected())
        break;
      delay(2);
    }
  }
  return false;
}
int hexDigitValue(char c)
{
  if (c >= '0' && c <= '9')
    return c - '0';
  if (c >= 'A' && c <= 'F')
    return c - 'A' + 10;
  if (c >= 'a' && c <= 'f')
    return c - 'a' + 10;
  return -1;
}
bool readPid(uint8_t id, int payloadBytes, float &value, float scale = 1, float offset = 0)
{
  char request[8];
  char reply[256];
  snprintf(request, sizeof(request), "01%02X", unsigned(id));
  if (!sendObdCommand(request, reply, sizeof(reply)))
    return false;

  // A completed exchange can still have no reading for this PID.
  value = NAN;
  const int expectedDigits = 4 + payloadBytes * 2;
  const int payloadBits = payloadBytes * 8;
  const uint32_t responseHeader = 0x4100u | id;
  const uint32_t payloadMask = (1u << payloadBits) - 1;
  const char *cursor = reply;
  while (*cursor)
  {
    uint32_t packedResponse = 0;
    int digits = 0;
    bool valid = true;
    while (*cursor && *cursor != '\r' && *cursor != '\n')
    {
      const char c = *cursor++;
      if (c == ' ' || c == '\t')
        continue;
      const int digit = hexDigitValue(c);
      if (digit < 0 || digits >= expectedDigits)
      {
        valid = false;
        continue;
      }
      packedResponse = (packedResponse << 4) | digit;
      digits++;
    }
    if (*cursor)
      cursor++;
    if (valid && digits == expectedDigits && (packedResponse >> payloadBits) == responseHeader)
    {
      value = (packedResponse & payloadMask) * scale + offset;
      break;
    }
  }
  return true;
}

bool initializeObdAdapter()
{
  char reply[256];
  for (const char *command : {"ATE0", "ATL0", "ATH0", "ATSP6"})
  {
    if (!sendObdCommand(command, reply, sizeof(reply)) || !strstr(reply, "OK"))
    {
      return false;
    }
  }
  return true;
}

void pollObdUntilWiFiSetup()
{
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(wifiSsid, wifiPassword);
  uint32_t lastWiFiRetryAt = millis();
  while (!waitForWiFiSetupRequest())
  {
    if (WiFi.status() != WL_CONNECTED)
    {
      obd.stop();
      publishTelemetry(emptyTelemetry(ConnectionStatus::ConnectingWiFi));
      if (millis() - lastWiFiRetryAt >= 10000)
      {
        WiFi.reconnect();
        lastWiFiRetryAt = millis();
      }
      waitForWiFiSetupRequest(pdMS_TO_TICKS(250));
      continue;
    }
    if (!obd.connected())
    {
      publishTelemetry(emptyTelemetry(ConnectionStatus::ConnectingObd));
      if (!obd.connect(OBD_IP, OBD_PORT, 3000))
      {
        publishTelemetry(emptyTelemetry(ConnectionStatus::ObdOffline));
        waitForWiFiSetupRequest(pdMS_TO_TICKS(1500));
        continue;
      }
      obd.setNoDelay(true);
      if (!initializeObdAdapter())
      {
        obd.stop();
        publishTelemetry(emptyTelemetry(ConnectionStatus::ObdOffline));
        waitForWiFiSetupRequest(pdMS_TO_TICKS(1000));
        continue;
      }
    }
    Telemetry reading = emptyTelemetry(ConnectionStatus::Connected);
    // Read the slower PIDs on the first pass, then at 1.5-second intervals.
    uint32_t lastSlowPollAt = millis() - 2000;
    while (WiFi.status() == WL_CONNECTED && obd.connected())
    {
      if (!readPid(0x0C, 2, reading.rpm, 0.25f) ||
          !readPid(0x0D, 1, reading.speed))
      {
        break;
      }
      publishTelemetry(reading);
      if (millis() - lastSlowPollAt >= 1500)
      {
        if (!readPid(0x05, 1, reading.temperature, 1, -40) ||
            !readPid(0x2F, 1, reading.fuel, 100.0f / 255) ||
            !readPid(0x11, 1, reading.throttle, 100.0f / 255))
        {
          break;
        }
        lastSlowPollAt = millis();
        publishTelemetry(reading);
      }
      if (waitForWiFiSetupRequest(pdMS_TO_TICKS(20)))
        break;
    }
    obd.stop();
    publishTelemetry(emptyTelemetry(ConnectionStatus::ObdOffline));
    waitForWiFiSetupRequest(pdMS_TO_TICKS(500));
  }
}

void networkTask(void *)
{
  if (wifiSsid[0] == '\0')
  {
    waitForWiFiSetupRequest(portMAX_DELAY);
  }
  else
  {
    pollObdUntilWiFiSetup();
  }

  obd.stop();
  startWiFiSetupPortal();
}

// Gauge drawing
uint16_t rgb(uint8_t r, uint8_t g, uint8_t b)
{
  return lcd.color565(r, g, b);
}
void drawLabel(const char *text, int x, int y, int size, uint16_t color)
{
  canvas.setFont(&fonts::Font0);
  canvas.setTextSize(size);
  canvas.setTextColor(color);
  canvas.setTextDatum(middle_center);
  canvas.drawString(text, x, y);
}

void drawLargeNumber(const char *text, int x, int y, uint16_t color)
{
  canvas.setFont(&fonts::FreeSansBold24pt7b);
  canvas.setTextSize(1.12f);
  canvas.setTextColor(color);
  canvas.setTextDatum(middle_center);
  canvas.drawString(text, x, y);
}

void gaugePoint(float degrees, float radius, int &x, int &y)
{
  const float radians = degrees * DEG_TO_RAD;
  x = lroundf(SCREEN_CENTER + radius * cosf(radians));
  y = lroundf(SCREEN_CENTER + radius * sinf(radians));
}
struct GaugeSegment
{
  int x1, y1, x2, y2, x3, y3, x4, y4;
};
GaugeSegment gaugeSegments[GAUGE_SEGMENT_COUNT];
struct GaugeLabel
{
  int x, y;
};
GaugeLabel gaugeLabels[GAUGE_TICK_COUNT];

void initGaugeGeometry()
{
  constexpr float startAngle = 140.0f;
  constexpr float sweepAngle = 260.0f;
  for (int i = 0; i < GAUGE_SEGMENT_COUNT; i++)
  {
    const float angle = startAngle + i * sweepAngle / GAUGE_SEGMENT_COUNT;
    GaugeSegment &segment = gaugeSegments[i];
    gaugePoint(angle, 104, segment.x1, segment.y1);
    gaugePoint(angle, 113, segment.x2, segment.y2);
    gaugePoint(angle + 4.4f, 113, segment.x3, segment.y3);
    gaugePoint(angle + 4.4f, 104, segment.x4, segment.y4);
  }
  for (int i = 0; i < GAUGE_TICK_COUNT; i++)
  {
    const float angle = startAngle + i * sweepAngle / (GAUGE_TICK_COUNT - 1);
    gaugePoint(angle, 92, gaugeLabels[i].x, gaugeLabels[i].y);
  }
}

void drawGaugeSegment(int index, uint16_t color)
{
  const GaugeSegment &segment = gaugeSegments[index];
  canvas.fillTriangle(segment.x1, segment.y1, segment.x2, segment.y2, segment.x3, segment.y3, color);
  canvas.fillTriangle(segment.x1, segment.y1, segment.x3, segment.y3, segment.x4, segment.y4, color);
}

void drawReadingBar(int x, int y, int width, float fraction, uint16_t color)
{
  canvas.fillRoundRect(x, y, width, 4, 2, rgb(42, 56, 68));
  if (!isnan(fraction))
  {
    const int filled = lroundf(width * constrain(fraction, 0.0f, 1.0f));
    if (filled > 0)
      canvas.fillRoundRect(x, y, filled, 4, 2, color);
  }
}
const char *connectionMessage(ConnectionStatus status, const char *connectedMessage)
{
  switch (status)
  {
  case ConnectionStatus::ConnectingWiFi:
    return wifiSsid[0] ? "CONNECTING WIFI" : "PRESS BOOT TO SET UP";
  case ConnectionStatus::ConnectingObd:
    return "CONNECTING OBD";
  case ConnectionStatus::ObdOffline:
    return "OBD OFFLINE";
  case ConnectionStatus::Connected:
    return connectedMessage;
  }
  return "OBD OFFLINE";
}

uint16_t toneColor(GaugeTone tone)
{
  switch (tone)
  {
  case GaugeTone::Live: return rgb(104, 227, 244);
  case GaugeTone::Unavailable: return rgb(154, 173, 189);
  case GaugeTone::Warning: return rgb(255, 197, 116);
  case GaugeTone::Critical: return rgb(255, 119, 127);
  }
  return rgb(154, 173, 189);
}

uint16_t connectionColor(ConnectionStatus status)
{
  return toneColor(status == ConnectionStatus::Connected ? GaugeTone::Live :
                   status == ConnectionStatus::ObdOffline ? GaugeTone::Unavailable : GaugeTone::Warning);
}

void drawStartupArc(int litSegments, uint16_t track)
{
  const uint16_t green = rgb(35, 240, 155);
  const uint16_t yellow = rgb(255, 200, 40);
  const uint16_t red = rgb(255, 40, 60);
  for (int i = 0; i < GAUGE_SEGMENT_COUNT; i++)
  {
    const uint16_t zoneColor = i < 25 ? green : (i < 34 ? yellow : red);
    drawGaugeSegment(i, i < litSegments ? zoneColor : track);
  }
}

constexpr int MISSING_READING = -32768;

struct GaugeMetricInfo
{
  const char *label;
  const char *unit;
  float maximum;
  const char *ticks[GAUGE_TICK_COUNT];
};

constexpr GaugeMetricInfo METRICS[] = {
    {"SPEED", "km/h", MAX_SPEED, {"0", "", ""}},
    {"RPM", "RPM", MAX_RPM, {"0", "4k", "8k"}},
    {"COOLANT", "C", 120, {"0", "60", "120"}},
    {"FUEL", "%", 100, {"0", "50", "100"}},
    {"THROTTLE", "%", 100, {"0", "50", "100"}},
};
static_assert(sizeof(METRICS) / sizeof(METRICS[0]) == unsigned(GaugeMetric::None), "Every metric needs a scale");

float gaugeFraction(GaugeMetric metric, int value)
{
  return value == MISSING_READING ? 0 : constrain(value / METRICS[unsigned(metric)].maximum, 0.0f, 1.0f);
}

int displayValue(float value)
{
  return isfinite(value) ? lroundf(value) : MISSING_READING;
}

GaugeFrame gaugeFrame(GaugeKind kind, const Telemetry &reading, uint32_t now, const PanelAlertSettings &panel)
{
  GaugeFrame frame = {{MISSING_READING, MISSING_READING, MISSING_READING, MISSING_READING},
                      reading.status, false, MISSING_READING, GaugeMetric::None, AlertLevel::Normal};
  if (reading.status != ConnectionStatus::Connected)
    return frame;
  const int readings[] = {displayValue(reading.speed), displayValue(reading.rpm), displayValue(reading.temperature),
                          displayValue(reading.fuel), displayValue(reading.throttle)};
  const GaugeOption &option = GAUGE_OPTIONS[unsigned(kind)];
  for (unsigned i = 0; i < GAUGE_METRIC_SLOTS && option.metrics[i] != GaugeMetric::None; ++i)
    frame.values[i] = readings[unsigned(option.metrics[i])];
  const GaugeMetric barMetric = statusBarMetric(panel.bar);
  if (barMetric != GaugeMetric::None)
    frame.barValue = readings[unsigned(barMetric)];
  const AlertThreshold &rpm = alertSettings.thresholds[unsigned(GaugeMetric::Rpm)];
  frame.shiftFlash = option.style == GaugeStyle::Race && frame.values[0] != MISSING_READING &&
                     !rpm.descending && alertLevel(rpm, frame.values[0]) == AlertLevel::Danger && (now / 160) % 2 == 0;
  // Equal-severity warnings about the vehicle take priority over driving inputs.
  static constexpr GaugeMetric priority[] = {GaugeMetric::Coolant, GaugeMetric::Fuel, GaugeMetric::Rpm,
                                             GaugeMetric::Speed, GaugeMetric::Throttle};
  for (GaugeMetric metric : priority)
  {
    const unsigned index = unsigned(metric);
    if (readings[index] == MISSING_READING)
      continue;
    const AlertLevel level = alertLevel(alertSettings.thresholds[index], readings[index]);
    if (level >= panel.minimum && level > frame.alert)
    {
      frame.alert = level;
      frame.alertMetric = metric;
    }
  }
  return frame;
}

GaugeStatus metricAlert(GaugeMetric metric, AlertLevel level)
{
  const unsigned index = unsigned(metric);
  const GaugeTone tone = level == AlertLevel::Danger ? GaugeTone::Critical :
                        level == AlertLevel::Warning ? GaugeTone::Warning : GaugeTone::Live;
  return {alertLabel(ALERT_METRICS[index], alertSettings.thresholds[index], level), tone};
}

GaugeStatus readingStatus(GaugeMetric metric, int value)
{
  if (value == MISSING_READING)
    return {"NO DATA", GaugeTone::Unavailable};
  return metricAlert(metric, alertLevel(alertSettings.thresholds[unsigned(metric)], value));
}

GaugeStatus frameStatus(GaugeKind kind, const GaugeFrame &frame, const PanelAlertSettings &panel,
                        char *text, size_t size)
{
  if (frame.connection != ConnectionStatus::Connected)
    return {connectionMessage(frame.connection, ""),
            frame.connection == ConnectionStatus::ObdOffline ? GaugeTone::Unavailable : GaugeTone::Warning};
  if (frame.alertMetric != GaugeMetric::None)
    return metricAlert(frame.alertMetric, frame.alert);
  if (panel.bar == StatusBarMode::Hidden)
    return {"", GaugeTone::Live};
  const GaugeMetric barMetric = statusBarMetric(panel.bar);
  if (barMetric != GaugeMetric::None)
  {
    const GaugeMetricInfo &info = METRICS[unsigned(barMetric)];
    if (frame.barValue == MISSING_READING)
    {
      snprintf(text, size, "%s --", info.label);
      return {text, GaugeTone::Unavailable};
    }
    if (barMetric == GaugeMetric::Rpm)
      snprintf(text, size, "%d RPM", frame.barValue);
    else
      snprintf(text, size, "%s %d%s%s", info.label, frame.barValue, barMetric == GaugeMetric::Fuel ||
               barMetric == GaugeMetric::Throttle ? "" : " ", info.unit);
    return {text, GaugeTone::Live};
  }

  const GaugeOption &option = GAUGE_OPTIONS[unsigned(kind)];
  unsigned missing = 0;
  unsigned count = 0;
  for (; count < GAUGE_METRIC_SLOTS && option.metrics[count] != GaugeMetric::None; ++count)
    if (frame.values[count] == MISSING_READING)
      ++missing;
  if (missing == count)
    return {"NO DATA", GaugeTone::Unavailable};
  if (missing)
    return {"PARTIAL DATA", GaugeTone::Unavailable};
  return {"LIVE", GaugeTone::Live};
}

void drawGaugeShell()
{
  canvas.fillScreen(rgb(5, 9, 13));
  canvas.fillCircle(SCREEN_CENTER, SCREEN_CENTER, 117, rgb(13, 21, 29));
  canvas.drawCircle(SCREEN_CENTER, SCREEN_CENTER, 117, rgb(52, 70, 85));
  canvas.drawCircle(SCREEN_CENTER, SCREEN_CENTER, 114, rgb(24, 37, 48));
}

void drawGaugeStatus(GaugeStatus status)
{
  if (!*status.label)
    return;
  const int width = int(strlen(status.label)) * 6 + 18;
  const uint16_t color = toneColor(status.tone);
  canvas.drawRoundRect(SCREEN_CENTER - width / 2, 186, width, 20, 6, color);
  drawLabel(status.label, SCREEN_CENTER, 196, 1, color);
}

int litGaugeSegments(float fraction)
{
  return lroundf(fraction * GAUGE_SEGMENT_COUNT);
}

void drawGaugeArc(float fraction, uint16_t color, GaugeMetric metric, bool racing)
{
  const int lit = litGaugeSegments(fraction);
  const uint16_t track = rgb(46, 62, 75);
  const uint16_t lead = racing && color != toneColor(GaugeTone::Critical) ? rgb(101, 231, 196) : color;
  for (int i = 0; i < GAUGE_SEGMENT_COUNT; ++i)
  {
    if (racing || i < lit || i % 2 == 0)
      drawGaugeSegment(i, i < lit ? (i < 27 ? lead : color) : track);
  }
  for (int i = 0; i < GAUGE_TICK_COUNT; ++i)
  {
    char speedTick[8];
    const char *tick = METRICS[unsigned(metric)].ticks[i];
    if (metric == GaugeMetric::Speed)
    {
      snprintf(speedTick, sizeof(speedTick), "%d", MAX_SPEED * i / (GAUGE_TICK_COUNT - 1));
      tick = speedTick;
    }
    drawLabel(tick, gaugeLabels[i].x, gaugeLabels[i].y, 1, rgb(168, 189, 204));
  }
}

void formatReading(char *text, size_t size, int value, const char *suffix)
{
  if (value == MISSING_READING)
    snprintf(text, size, "--");
  else
    snprintf(text, size, "%d%s", value, suffix);
}

uint16_t metricValueColor(GaugeMetric metric, GaugeTone tone)
{
  return metric == GaugeMetric::Speed || tone != GaugeTone::Live ? toneColor(tone) : rgb(242, 248, 252);
}

void drawMetricRow(GaugeMetric metric, int value, int y, bool highlight)
{
  const GaugeMetricInfo &info = METRICS[unsigned(metric)];
  const GaugeTone tone = readingStatus(metric, value).tone;
  const char *suffix = metric == GaugeMetric::Coolant ? " C" : metric == GaugeMetric::Rpm ? "" : info.unit;
  char text[16];
  formatReading(text, sizeof(text), value, suffix);
  drawLabel(info.label, 77, y, 1, rgb(168, 189, 204));
  drawLabel(text, 157, y, 2, highlight ? metricValueColor(metric, tone) : rgb(242, 248, 252));
  drawReadingBar(51, y + 13, 138, gaugeFraction(metric, value), toneColor(tone));
}

void drawSpeedNeedle(float fraction, uint16_t color)
{
  const float angle = 140.0f + 260.0f * fraction;
  int tipX, tipY, leftX, leftY, rightX, rightY;
  gaugePoint(angle, 103, tipX, tipY);
  gaugePoint(angle - 7, 69, leftX, leftY);
  gaugePoint(angle + 7, 69, rightX, rightY);
  canvas.fillTriangle(tipX, tipY, leftX, leftY, rightX, rightY, color);
}

void drawSpeedBands(int speed)
{
  constexpr int left = 44;
  constexpr int width = 152;
  const AlertThreshold &rule = alertSettings.thresholds[unsigned(GaugeMetric::Speed)];
  const int boundaries[] = {0, min(int(rule.descending ? rule.danger + 1 : rule.warning), MAX_SPEED),
                             min(int(rule.descending ? rule.warning + 1 : rule.danger), MAX_SPEED), MAX_SPEED};
  for (unsigned i = 0; i < 3; ++i)
  {
    if (boundaries[i] == boundaries[i + 1])
      continue;
    const int start = left + width * boundaries[i] / MAX_SPEED;
    const int end = left + width * boundaries[i + 1] / MAX_SPEED;
    const float fill = float(speed - boundaries[i]) / (boundaries[i + 1] - boundaries[i]);
    if (end > start)
      drawReadingBar(start, 69, max(1, end - start - 3), fill,
                     toneColor(readingStatus(GaugeMetric::Speed, boundaries[i]).tone));
  }
}

void drawMainReading(GaugeMetric metric, int value, int numberY, bool highlight)
{
  const GaugeMetricInfo &info = METRICS[unsigned(metric)];
  const GaugeTone tone = readingStatus(metric, value).tone;
  char text[12];
  formatReading(text, sizeof(text), value, "");
  const uint16_t muted = rgb(168, 189, 204);
  drawLabel(metric == GaugeMetric::Rpm ? "ENGINE" : info.label, SCREEN_CENTER, numberY - 32, 1, muted);
  drawLargeNumber(text, SCREEN_CENTER, numberY, highlight ? metricValueColor(metric, tone) : rgb(242, 248, 252));
  drawLabel(info.unit, SCREEN_CENTER, numberY + 33, 2, muted);
}

void drawCompactMetrics(const GaugeOption &option, const GaugeFrame &frame)
{
  if (option.style == GaugeStyle::Grid)
  {
    static constexpr const char *labels[] = {"SPEED km/h", "RPM", "COOLANT C", "FUEL %"};
    constexpr int x[] = {76, 164, 76, 164};
    constexpr int y[] = {86, 86, 149, 149};
    const uint16_t line = rgb(52, 70, 85);
    canvas.drawFastHLine(40, 113, 160, line);
    canvas.drawFastVLine(120, 54, 113, line);
    for (unsigned i = 0; i < GAUGE_METRIC_SLOTS; ++i)
    {
      const GaugeMetric metric = option.metrics[i];
      const int value = frame.values[i];
      char text[12];
      formatReading(text, sizeof(text), value, "");
      drawLabel(labels[i], x[i], y[i] - 24, 1, rgb(168, 189, 204));
      drawLabel(text, x[i], y[i], 3, metricValueColor(metric, readingStatus(metric, value).tone));
    }
    return;
  }

  const bool threeMetrics = option.metrics[2] != GaugeMetric::None;
  drawMainReading(option.metrics[0], frame.values[0], threeMetrics ? 67 : 86, true);
  drawMetricRow(option.metrics[1], frame.values[1], threeMetrics ? 129 : 151, true);
  if (threeMetrics)
    drawMetricRow(option.metrics[2], frame.values[2], 164, true);
}

void drawGauge(GaugeKind kind, const GaugeFrame &frame, GaugeStatus status)
{
  const GaugeOption &option = GAUGE_OPTIONS[unsigned(kind)];
  const GaugeStyle style = option.style;
  const GaugeMetric metric = option.metrics[0];
  const int value = frame.values[0];
  const float fraction = gaugeFraction(metric, value);
  const uint16_t color = toneColor(frame.connection == ConnectionStatus::Connected
                                      ? readingStatus(metric, value).tone : status.tone);
  drawGaugeShell();
  if (style == GaugeStyle::Stack)
  {
    drawLabel("ENGINE", SCREEN_CENTER, 35, 1, rgb(168, 189, 204));
    for (unsigned i = 0; i < 3; ++i)
      drawMetricRow(option.metrics[i], frame.values[i], 68 + 40 * i, false);
  }
  else if (style == GaugeStyle::Hero || style == GaugeStyle::Grid)
    drawCompactMetrics(option, frame);
  else
  {
    if (style == GaugeStyle::Digital)
      drawReadingBar(74, 70, 92, fraction, color);
    else if (style == GaugeStyle::Zones)
      drawSpeedBands(value);
    else if (style == GaugeStyle::Needle)
    {
      drawGaugeArc(0, color, metric, false);
      if (value != MISSING_READING)
        drawSpeedNeedle(fraction, color);
    }
    else
      drawGaugeArc(fraction, color, metric, style == GaugeStyle::Race);
    drawMainReading(metric, value, 119, metric == GaugeMetric::Speed);
    if (frame.shiftFlash)
      canvas.fillRoundRect(96, 169, 48, 4, 2, color);
  }
  drawGaugeStatus(status);
}

void pushGaugeRegion(LGFX &display, int x, int y, int width, int height)
{
  // LovyanGFX offsets the source pixels when the destination clips the sprite.
  display.setClipRect(x, y, width, height);
  canvas.pushSprite(&display, 0, 0);
  display.clearClipRect();
}

void pushChangedGaugeArc(LGFX &display, int before, int after)
{
  if (before == after)
    return;
  int left = SCREEN_SIZE, top = SCREEN_SIZE, right = 0, bottom = 0;
  for (int i = min(before, after); i < max(before, after); ++i)
  {
    const GaugeSegment &segment = gaugeSegments[i];
    left = min(left, min(min(segment.x1, segment.x2), min(segment.x3, segment.x4)));
    right = max(right, max(max(segment.x1, segment.x2), max(segment.x3, segment.x4)));
    top = min(top, min(min(segment.y1, segment.y2), min(segment.y3, segment.y4)));
    bottom = max(bottom, max(max(segment.y1, segment.y2), max(segment.y3, segment.y4)));
  }
  pushGaugeRegion(display, left, top, right - left + 1, bottom - top + 1);
}

void updateGauge(LGFX &display, GaugeKind kind, const GaugeFrame &frame, const GaugeFrame *previous,
                 const PanelAlertSettings &panel)
{
  char statusText[28];
  const GaugeStatus status = frameStatus(kind, frame, panel, statusText, sizeof(statusText));
  drawGauge(kind, frame, status);
  if (MIRROR_CENTER_DISPLAY)
  {
    pushCenterFrame();
    return;
  }
  const GaugeOption &option = GAUGE_OPTIONS[unsigned(kind)];
  const GaugeMetric primary = option.metrics[0];
  if (!previous || previous->connection != frame.connection ||
      readingStatus(primary, previous->values[0]).tone != readingStatus(primary, frame.values[0]).tone)
  {
    canvas.pushSprite(&display, 0, 0);
    return;
  }

  char previousText[28];
  const GaugeStatus oldStatus = frameStatus(kind, *previous, panel, previousText, sizeof(previousText));
  if (oldStatus.tone != status.tone || strcmp(oldStatus.label, status.label) != 0)
    pushGaugeRegion(display, 24, 185, 192, 22);

  const GaugeStyle style = option.style;
  if (style == GaugeStyle::Stack)
  {
    for (unsigned i = 0; i < 3; ++i)
      if (previous->values[i] != frame.values[i])
        pushGaugeRegion(display, 37, 56 + 40 * i, 166, 30);
    return;
  }
  if (style == GaugeStyle::Hero || style == GaugeStyle::Grid)
  {
    if (memcmp(previous->values, frame.values, sizeof(frame.values)) != 0)
      pushGaugeRegion(display, 28, 26, 184, 158);
    return;
  }

  if (previous->values[0] != frame.values[0])
  {
    // Include the whole number so shrinking values also erase old digits.
    pushGaugeRegion(display, 20, 91, 200, 59);
    if (style == GaugeStyle::Digital)
      pushGaugeRegion(display, 74, 70, 92, 4);
    else if (style == GaugeStyle::Zones)
      pushGaugeRegion(display, 44, 69, 152, 4);
    else if (style == GaugeStyle::Needle)
      pushGaugeRegion(display, 16, 16, 208, 173);
    else
      pushChangedGaugeArc(display, litGaugeSegments(gaugeFraction(option.metrics[0], previous->values[0])),
                          litGaugeSegments(gaugeFraction(option.metrics[0], frame.values[0])));
  }
  if (previous->shiftFlash != frame.shiftFlash)
    pushGaugeRegion(display, 96, 169, 48, 4);
}

float smoothReading(float current, float target, float elapsedSeconds, float rate)
{
  if (isnan(current) || isnan(target))
    return target;
  return current + (target - current) * (1 - expf(-elapsedSeconds * rate));
}

bool sameGaugeFrame(const GaugeFrame &previous, const GaugeFrame &current)
{
  return memcmp(previous.values, current.values, sizeof(current.values)) == 0 &&
      previous.connection == current.connection &&
      previous.shiftFlash == current.shiftFlash && previous.barValue == current.barValue &&
      previous.alert == current.alert && previous.alertMetric == current.alertMetric;
}

// Idle and startup screens
void drawRobot(uint32_t now, ConnectionStatus status)
{
  const bool offline = status != ConnectionStatus::Connected;
  eyesDisplay.connection = status;
  eyesDisplay.statusMessage = connectionMessage(status, "STOPPED");
  eyes.setMood(offline ? TIRED : DEFAULT);
  // Keep the gaze near the center so the eyes remain inside the round panel.
  static const int gazeX[] = {58, 50, 66, 58};
  static const int gazeY[] = {88, 84, 84, 96};
  const int gaze = (now / 3000) % 4;
  eyes.eyeLxNext = gazeX[gaze];
  eyes.eyeLyNext = gazeY[gaze];
  eyes.update();
}

void startupAnimation()
{
  constexpr uint32_t minDurationMs = 2800;
  constexpr uint32_t sweepDurationMs = 1900;
  const uint32_t startedAt = millis();
  const uint16_t dark = rgb(9, 10, 12);
  const uint16_t track = rgb(35, 39, 43);
  const uint16_t green = rgb(35, 240, 155);
  const uint16_t red = rgb(255, 40, 60);
  const uint16_t white = rgb(245, 245, 245);
  uint32_t lastFrameAt = 0;
  int previousSegments = -1;

  for (;;)
  {
    if (handleWiFiSetupButton())
      return;

    const uint32_t elapsed = millis() - startedAt;
    Telemetry reading = emptyTelemetry(ConnectionStatus::ConnectingWiFi);
    xQueuePeek(telemetryQueue, &reading, 0);
    const bool hasVehicleData = reading.status == ConnectionStatus::Connected &&
                                (!isnan(reading.speed) || !isnan(reading.rpm));
    if (elapsed >= STARTUP_TIMEOUT_MS ||
        (elapsed >= minDurationMs && (wifiSsid[0] == '\0' || hasVehicleData)))
    {
      break;
    }
    if (previousSegments >= 0 && elapsed - lastFrameAt < DISPLAY_FRAME_INTERVAL_MS)
    {
      delay(1);
      continue;
    }

    const float progress = constrain(elapsed / float(sweepDurationMs), 0.0f, 1.0f);
    const float eased = progress * progress * (3.0f - 2.0f * progress);
    const int litSegments = ceilf(eased * GAUGE_SEGMENT_COUNT);
    canvas.fillScreen(dark);
    canvas.drawCircle(SCREEN_CENTER, SCREEN_CENTER, 118, track);
    drawStartupArc(litSegments, track);

    const bool flash = elapsed > sweepDurationMs && (elapsed / 150) % 2 == 0;
    for (int i = 0; i < SHIFT_LIGHT_COUNT; i++)
    {
      const uint16_t lightColor = flash ? red : (i < eased * SHIFT_LIGHT_COUNT ? green : track);
      canvas.fillRect(70 + i * 10, 57, 8, 5, lightColor);
    }

    drawLabel("R A C E  /", SCREEN_CENTER, 87, 2, white);
    drawLargeNumber("MUI", SCREEN_CENTER, 123, white);
    const char *message = elapsed < sweepDurationMs
                              ? "SYSTEM CHECK"
                              : connectionMessage(reading.status, hasVehicleData ? "READY" : "WAITING FOR DATA");
    drawLabel(message, SCREEN_CENTER, 169, 1, reading.status == ConnectionStatus::ObdOffline ? red : green);
    canvas.fillRect(72, 186, 96, 3, track);
    canvas.fillRect(72, 186, lroundf(96 * eased), 3, green);
    if (previousSegments < 0)
      pushAllFrames();
    else
    {
      // The logo and background stay fixed once painted on all three panels.
      for (LGFX *panel : panels)
      {
        pushChangedGaugeArc(*panel, previousSegments, litSegments);
        pushGaugeRegion(*panel, 70, 57, 98, 5);
        pushGaugeRegion(*panel, 48, 163, 144, 26);
      }
    }
    previousSegments = litSegments;
    lastFrameAt = elapsed;
    delay(1);
  }
}

// Arduino entry points
void setup()
{
  Serial.begin(115200);
  Serial.printf("[MUI] Reset reason: %d\n", int(esp_reset_reason()));
  pinMode(WIFI_SETUP_BUTTON_PIN, INPUT_PULLUP);
  initDisplays();
  prepareBluetoothSetup(true);
  canvas.setColorDepth(16);
  initGaugeGeometry();
  if (!canvas.createSprite(SCREEN_SIZE, SCREEN_SIZE))
  {
    Serial.println("Sprite allocation failed");
    while (true)
      delay(1000);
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
  loadGaugeLayout();
  loadAlertSettings();

  telemetryQueue = xQueueCreate(1, sizeof(Telemetry));
  if (!telemetryQueue)
  {
    Serial.println("Queue allocation failed");
    while (true)
      delay(1000);
  }
  publishTelemetry(emptyTelemetry(ConnectionStatus::ConnectingWiFi));
  if (xTaskCreatePinnedToCore(networkTask, "OBD", 8192, nullptr, 1, &networkTaskHandle, 0) != pdPASS)
  {
    Serial.println("Task creation failed");
    while (true)
      delay(1000);
  }

  startupAnimation();
}

void loop()
{
  if (handleWiFiSetupButton())
  {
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
  static uint32_t updatedAt[PANEL_COUNT] = {};
  static bool visible[PANEL_COUNT] = {};
  static GaugeFrame shown[PANEL_COUNT] = {};
  static unsigned nextPanel = 0;

  const uint32_t now = millis();
  if (now - lastFrameAt < DISPLAY_POLL_INTERVAL_MS)
  {
    delay(1);
    return;
  }
  const float elapsedSeconds = (now - lastFrameAt) / 1000.0f;
  lastFrameAt = now;
  xQueuePeek(telemetryQueue, &target, 0);

  const bool connected = target.status == ConnectionStatus::Connected;
  const bool stopped = connected && target.speed == 0;
  if (stopped && !timingStop)
    stoppedAt = now;
  timingStop = stopped;
  const bool idle = timingStop && now - stoppedAt >= ROBOT_IDLE_MS;

  // Keep recent readings briefly so smoothing can resume when OBD reconnects.
  if (connected)
  {
    lastLive = target;
    lastLiveAt = now;
    hasLiveReading = true;
  }
  else if (hasLiveReading && now - lastLiveAt < READING_HOLD_MS)
  {
    const ConnectionStatus status = target.status;
    target = lastLive;
    target.status = status;
  }

  displayed.speed = smoothReading(displayed.speed, target.speed, elapsedSeconds, 12);
  displayed.rpm = smoothReading(displayed.rpm, target.rpm, elapsedSeconds, 16);

  Telemetry visibleReading = target;
  visibleReading.speed = displayed.speed;
  visibleReading.rpm = displayed.rpm;
  for (unsigned offset = 0; offset < PANEL_COUNT; ++offset)
  {
    const unsigned i = (nextPanel + offset) % PANEL_COUNT;
    const bool isCenter = panels[i] == &lcd;
    if (MIRROR_CENTER_DISPLAY && !isCenter)
      continue;
    const GaugeKind kind = gaugeLayout[i];
    const PanelAlertSettings &panel = alertSettings.panels[i];
    const GaugeFrame frame = gaugeFrame(kind, visibleReading, now, panel);
    if (isCenter && (!connected || (idle && frame.alertMetric == GaugeMetric::None)))
    {
      if (!visible[i] && now - updatedAt[i] < DISPLAY_FRAME_INTERVAL_MS)
        continue;
      drawRobot(now, target.status);
      visible[i] = false;
    }
    else
    {
      if (visible[i] && (sameGaugeFrame(shown[i], frame) || now - updatedAt[i] < DISPLAY_FRAME_INTERVAL_MS))
        continue;
      updateGauge(*panels[i], kind, frame, visible[i] ? &shown[i] : nullptr, panel);
      shown[i] = frame;
      visible[i] = true;
    }
    updatedAt[i] = now;
    nextPanel = (i + 1) % PANEL_COUNT;
    break;
  }
}
