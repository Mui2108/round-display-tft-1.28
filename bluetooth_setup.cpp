#include <Arduino.h>
#include <Preferences.h>
#include <WebServer.h>
#include <esp_attr.h>
#include <esp_system.h>
#include <sdkconfig.h>
#include "bluetooth_setup.h"
#include "bluetooth_setup_page.h"

#if CONFIG_BT_NIMBLE_ENABLED
#include <host/ble_hs.h>
#include <host/ble_sm.h>
#include <host/util/util.h>
#include <nimble/hci_common.h>
#include <nimble/nimble_port.h>
#include <nimble/nimble_port_freertos.h>
extern "C" void ble_store_config_init(void);
#endif

namespace
{
constexpr uint32_t ScanMs = 4000;
constexpr unsigned DeviceLimit = 32;
enum class ScanState { Idle, Starting, Scanning, Complete, Error, Unavailable };

struct Device
{
  uint8_t address[6];
  uint8_t addressType;
  int8_t rssi;
  uint8_t nameLength;
  bool completeName;
  bool connectable;
  char name[48];
};

struct SavedDevice
{
  uint8_t version;
  uint8_t addressType;
  uint8_t address[6];
  uint8_t nameLength;
  char name[48];
};

constexpr unsigned ServiceLimit = 16;
constexpr unsigned CharacteristicLimit = 64;
constexpr uint16_t NoConnection = UINT16_MAX;
enum class Discovery { Idle, Running, Complete, Partial };
struct Service
{
  uint16_t start, end;
  char uuid[37];
};
struct Characteristic
{
  unsigned service;
  char uuid[37];
};

portMUX_TYPE scanLock = portMUX_INITIALIZER_UNLOCKED;
ScanState scanState = ScanState::Idle;
Device devices[DeviceLimit]{};
unsigned deviceCount = 0;
bool resultsLimited = false;
uint32_t scanRequestedAt = 0;
SavedDevice saved{}, target{}, requested{}, pendingSave{};
bool connectRequested = false, forgetRequested = false, connecting = false, manualConnect = false;
bool connectFailed = false, storageFailed = false, closing = false;
uint16_t connection = NoConnection;
uint32_t retryAt = 0;
Discovery discovery = Discovery::Idle;
Service services[ServiceLimit]{};
Characteristic characteristics[CharacteristicLimit]{};
unsigned serviceCount = 0, characteristicCount = 0, discoveryService = 0;
bool discoveryLimited = false;

bool sameAddress(const SavedDevice &a, const SavedDevice &b)
{
  return a.version && b.version && a.addressType == b.addressType &&
         memcmp(a.address, b.address, sizeof(a.address)) == 0;
}

bool changingAddress(const SavedDevice &device)
{
  return device.addressType == 1 && (device.address[5] & 0xc0) != 0xc0;
}

void resetDiscovery(Discovery state)
{
  discovery = state;
  serviceCount = characteristicCount = discoveryService = 0;
  discoveryLimited = false;
}

void changeState(ScanState state)
{
  portENTER_CRITICAL(&scanLock);
  scanState = state;
  portEXIT_CRITICAL(&scanLock);
}

#if CONFIG_BT_NIMBLE_ENABLED
constexpr uint32_t BluetoothInitMarker = 0x4D554942;
RTC_NOINIT_ATTR volatile uint32_t bluetoothInitInProgress;
int hostAddressType = -1;

void onBluetoothSync()
{
  uint8_t addressType;
  const int ensureResult = ble_hs_util_ensure_addr(0);
  const int result = ensureResult == 0 ? ble_hs_id_infer_auto(0, &addressType) : ensureResult;
  portENTER_CRITICAL(&scanLock);
  hostAddressType = result == 0 ? addressType : -1;
  if (result != 0 && scanState == ScanState::Starting)
    scanState = ScanState::Error;
  portEXIT_CRITICAL(&scanLock);
  Serial.printf("[BLE] Host sync: %d\n", result);
}

void onBluetoothReset(int reason)
{
  portENTER_CRITICAL(&scanLock);
  hostAddressType = -1;
  connectFailed = manualConnect || connectRequested;
  connectRequested = connecting = manualConnect = closing = false;
  connection = NoConnection;
  retryAt = millis() + 5000;
  resetDiscovery(Discovery::Idle);
  if (scanState == ScanState::Starting || scanState == ScanState::Scanning)
    scanState = ScanState::Error;
  portEXIT_CRITICAL(&scanLock);
  Serial.printf("[BLE] Host reset: %d\n", reason);
}

int signalStrength(int8_t rssi)
{
  return rssi == 127 ? -128 : rssi;
}

void recordAdvertisement(const ble_gap_disc_desc &report)
{
  ble_hs_adv_fields fields{};
  const bool hasName = ble_hs_adv_parse_fields(&fields, report.data, report.length_data) == 0 && fields.name_len;
  portENTER_CRITICAL(&scanLock);
  if (scanState != ScanState::Scanning)
  {
    portEXIT_CRITICAL(&scanLock);
    return;
  }

  unsigned slot = 0;
  while (slot < deviceCount && (devices[slot].addressType != report.addr.type ||
                                memcmp(devices[slot].address, report.addr.val, 6) != 0))
    ++slot;
  const bool newDevice = slot == deviceCount;
  if (newDevice)
  {
    if (deviceCount < DeviceLimit)
      ++deviceCount;
    else
    {
      resultsLimited = true;
      slot = 0;
      for (unsigned i = 1; i < DeviceLimit; ++i)
        if (signalStrength(devices[i].rssi) < signalStrength(devices[slot].rssi))
          slot = i;
      if (signalStrength(report.rssi) <= signalStrength(devices[slot].rssi))
      {
        portEXIT_CRITICAL(&scanLock);
        return;
      }
    }
    memcpy(devices[slot].address, report.addr.val, 6);
    devices[slot].addressType = report.addr.type;
    devices[slot].rssi = report.rssi;
    devices[slot].nameLength = 0;
    devices[slot].completeName = false;
    devices[slot].connectable = false;
  }
  Device &device = devices[slot];
  if (report.event_type == BLE_HCI_ADV_RPT_EVTYPE_ADV_IND ||
      report.event_type == BLE_HCI_ADV_RPT_EVTYPE_DIR_IND)
    device.connectable = true;
  if (signalStrength(report.rssi) > signalStrength(device.rssi))
    device.rssi = report.rssi;
  if (hasName && (!device.completeName || fields.name_is_complete))
  {
    device.nameLength = min(size_t(fields.name_len), sizeof(device.name));
    memcpy(device.name, fields.name, device.nameLength);
    device.completeName = fields.name_is_complete;
  }
  portEXIT_CRITICAL(&scanLock);
}

int onScanEvent(ble_gap_event *event, void *)
{
  if (event->type == BLE_GAP_EVENT_DISC)
    recordAdvertisement(event->disc);
  else if (event->type == BLE_GAP_EVENT_DISC_COMPLETE)
  {
    int count = -1;
    portENTER_CRITICAL(&scanLock);
    if (scanState == ScanState::Scanning)
    {
      scanState = event->disc_complete.reason == 0 || event->disc_complete.reason == BLE_HS_ETIMEOUT
                    ? ScanState::Complete : ScanState::Error;
      if (scanState == ScanState::Complete)
        count = int(deviceCount);
    }
    portEXIT_CRITICAL(&scanLock);
    if (count >= 0)
      Serial.printf("[BLE] Scan complete: %d devices\n", count);
  }
  return 0;
}

void discoverNextService(uint16_t handle);

int onCharacteristic(uint16_t handle, const ble_gatt_error *error, const ble_gatt_chr *chr, void *)
{
  char uuid[BLE_UUID_STR_LEN];
  if (error->status == 0)
    ble_uuid_to_str(&chr->uuid.u, uuid);
  portENTER_CRITICAL(&scanLock);
  const bool active = handle == connection && discovery == Discovery::Running;
  if (active && error->status == 0)
  {
    if (characteristicCount < CharacteristicLimit)
    {
      auto &item = characteristics[characteristicCount++];
      item.service = discoveryService;
      strcpy(item.uuid, uuid);
    }
    else
      discoveryLimited = true;
  }
  else if (active && error->status == BLE_HS_EDONE)
    ++discoveryService;
  else if (active)
    discovery = Discovery::Partial;
  portEXIT_CRITICAL(&scanLock);
  if (active && error->status == BLE_HS_EDONE)
    discoverNextService(handle);
  return 0;
}

void finishDiscovery(uint16_t handle, Discovery state)
{
  portENTER_CRITICAL(&scanLock);
  if (handle == connection && discovery == Discovery::Running)
    discovery = state;
  portEXIT_CRITICAL(&scanLock);
}

void discoverNextService(uint16_t handle)
{
  portENTER_CRITICAL(&scanLock);
  const bool active = handle == connection && discovery == Discovery::Running;
  while (active && discoveryService < serviceCount &&
         services[discoveryService].start == services[discoveryService].end)
    ++discoveryService;
  const bool hasService = active && discoveryService < serviceCount;
  const Service service = hasService ? services[discoveryService] : Service{};
  if (active && !hasService)
    discovery = discoveryLimited ? Discovery::Partial : Discovery::Complete;
  portEXIT_CRITICAL(&scanLock);
  if (hasService && ble_gattc_disc_all_chrs(handle, service.start, service.end, onCharacteristic, nullptr) != 0)
    finishDiscovery(handle, Discovery::Partial);
}

int onService(uint16_t handle, const ble_gatt_error *error, const ble_gatt_svc *service, void *)
{
  if (error->status == BLE_HS_EDONE)
  {
    discoverNextService(handle);
    return 0;
  }
  if (error->status != 0)
  {
    finishDiscovery(handle, Discovery::Partial);
    return 0;
  }
  Service item{service->start_handle, service->end_handle, {}};
  ble_uuid_to_str(&service->uuid.u, item.uuid);
  portENTER_CRITICAL(&scanLock);
  if (handle == connection && discovery == Discovery::Running)
  {
    if (serviceCount < ServiceLimit)
      services[serviceCount++] = item;
    else
      discoveryLimited = true;
  }
  portEXIT_CRITICAL(&scanLock);
  return 0;
}

ble_addr_t nativeAddress(const SavedDevice &device)
{
  ble_addr_t result{};
  result.type = device.addressType;
  memcpy(result.val, device.address, sizeof(result.val));
  return result;
}

void recordPeerIdentity(uint16_t handle)
{
  ble_gap_conn_desc peer{};
  if (ble_gap_conn_find(handle, &peer) != 0 || !peer.sec_state.bonded)
    return;
  SavedDevice identity{};
  portENTER_CRITICAL(&scanLock);
  if (handle == connection && !closing && !forgetRequested)
  {
    identity = target;
    identity.addressType = peer.peer_id_addr.type & 1;
    memcpy(identity.address, peer.peer_id_addr.val, sizeof(identity.address));
    if (!changingAddress(identity) && !sameAddress(identity, target))
    {
      target = identity;
      pendingSave = identity;
    }
  }
  portEXIT_CRITICAL(&scanLock);
}

void handleConnectFailure(int reason)
{
  portENTER_CRITICAL(&scanLock);
  connectFailed = manualConnect;
  connecting = manualConnect = false;
  retryAt = millis() + 5000;
  portEXIT_CRITICAL(&scanLock);
  Serial.printf("[BLE] Connection attempt failed: %d\n", reason);
}

int onConnectionEvent(ble_gap_event *event, void *)
{
  switch (event->type)
  {
    case BLE_GAP_EVENT_CONNECT:
    {
      if (event->connect.status != 0)
      {
        handleConnectFailure(event->connect.status);
        break;
      }
      const uint16_t handle = event->connect.conn_handle;
      portENTER_CRITICAL(&scanLock);
      connection = handle;
      const bool secure = changingAddress(target);
      if (manualConnect)
        pendingSave = target;
      connecting = manualConnect = false;
      resetDiscovery(Discovery::Running);
      portEXIT_CRITICAL(&scanLock);

      recordPeerIdentity(handle);
      if (ble_gattc_disc_all_svcs(handle, onService, nullptr) != 0)
        finishDiscovery(handle, Discovery::Partial);
      if (secure)
        ble_gap_security_initiate(handle);
      break;
    }
    case BLE_GAP_EVENT_DISCONNECT:
      portENTER_CRITICAL(&scanLock);
      connection = NoConnection;
      closing = false;
      resetDiscovery(Discovery::Idle);
      retryAt = millis() + 5000;
      portEXIT_CRITICAL(&scanLock);
      break;
    case BLE_GAP_EVENT_IDENTITY_RESOLVED:
      recordPeerIdentity(event->identity_resolved.conn_handle);
      break;
    case BLE_GAP_EVENT_ENC_CHANGE:
      if (event->enc_change.status == 0)
        recordPeerIdentity(event->enc_change.conn_handle);
      break;
    default:
      break;
  }
  return 0;
}

void runBluetoothHost(void *)
{
  nimble_port_run();
  nimble_port_freertos_deinit();
}
#endif

void startScan()
{
  portENTER_CRITICAL(&scanLock);
  if (scanState != ScanState::Starting && scanState != ScanState::Scanning && scanState != ScanState::Unavailable)
  {
    deviceCount = 0;
    resultsLimited = false;
    scanRequestedAt = millis();
    scanState = ScanState::Starting;
  }
  portEXIT_CRITICAL(&scanLock);
}

void appendJsonName(String &json, const char *name, size_t length)
{
  json += '"';
  for (unsigned i = 0; i < length; ++i)
  {
    const unsigned char byte = name[i];
    if (byte == '"' || byte == '\\')
      json += '\\';
    json += byte < 0x20 || byte == 0x7f ? ' ' : char(byte);
  }
  json += '"';
}

void formatAddress(char (&formatted)[18], const uint8_t *address)
{
  snprintf(formatted, sizeof(formatted), "%02X:%02X:%02X:%02X:%02X:%02X",
           unsigned(address[5]), unsigned(address[4]), unsigned(address[3]),
           unsigned(address[2]), unsigned(address[1]), unsigned(address[0]));
}

void sendJson(WebServer &server, int status, const String &json)
{
  server.sendHeader("Cache-Control", "no-store");
  server.send(status, "application/json; charset=UTF-8", json);
}

void sendScanStatus(WebServer &server, int status)
{
  // Copy only completed results. The BLE callback can keep recording while the
  // setup server answers requests during the scan.
  static Device snapshot[DeviceLimit];
  unsigned count = 0;
  bool limited = false;
  portENTER_CRITICAL(&scanLock);
  const ScanState state = scanState;
  if (state == ScanState::Complete)
  {
    count = deviceCount;
    limited = resultsLimited;
    memcpy(snapshot, devices, count * sizeof(Device));
  }
  portEXIT_CRITICAL(&scanLock);

  const char *stateName = "idle";
  if (state == ScanState::Starting || state == ScanState::Scanning) stateName = "scanning";
  if (state == ScanState::Complete) stateName = "complete";
  if (state == ScanState::Error) stateName = "error";
  if (state == ScanState::Unavailable) stateName = "unavailable";
  String json;
  json.reserve(64 + count * 150);
  json = "{\"state\":\"";
  json += stateName;
  json += "\",\"limited\":";
  json += limited ? "true" : "false";
  json += ",\"devices\":[";
  for (unsigned i = 0; i < count; ++i)
  {
    const Device &device = snapshot[i];
    char formatted[18];
    formatAddress(formatted, device.address);
    if (i) json += ',';
    json += "{\"address\":\"";
    json += formatted;
    json += "\",\"name\":";
    appendJsonName(json, device.name, device.nameLength);
    json += ",\"type\":";
    json += unsigned(device.addressType);
    json += ",\"connectable\":";
    json += device.connectable ? "true" : "false";
    json += ",\"rssi\":";
    if (device.rssi == 127) json += "null";
    else json += int(device.rssi);
    json += '}';
  }
  json += "]}";
  sendJson(server, status, json);
}

void appendDevice(String &json, const SavedDevice &device)
{
  if (!device.version)
  {
    json += "null";
    return;
  }
  char address[18];
  formatAddress(address, device.address);
  json += "{\"address\":\"";
  json += address;
  json += "\",\"name\":";
  appendJsonName(json, device.name, device.nameLength);
  json += ",\"changingAddress\":";
  json += changingAddress(device) ? "true}" : "false}";
}

void sendConnectionStatus(WebServer &server, int httpStatus = 200)
{
  static Service serviceSnapshot[ServiceLimit];
  static Characteristic characteristicSnapshot[CharacteristicLimit];
  portENTER_CRITICAL(&scanLock);
  const SavedDevice remembered = saved;
  const bool connected = connection != NoConnection && !closing && !forgetRequested;
  const SavedDevice active = connected ? target : SavedDevice{};
  const bool busy = manualConnect || connectRequested || forgetRequested || closing || pendingSave.version;
  const bool unavailable = scanState == ScanState::Unavailable;
  const bool failed = connectFailed;
  const bool storageError = storageFailed;
  const Discovery gatt = connected ? discovery : Discovery::Idle;
  const unsigned count = connected ? serviceCount : 0;
  const unsigned chars = connected ? characteristicCount : 0;
  memcpy(serviceSnapshot, services, count * sizeof(Service));
  memcpy(characteristicSnapshot, characteristics, chars * sizeof(Characteristic));
  portEXIT_CRITICAL(&scanLock);

  String json;
  json.reserve(340 + count * 76 + chars * 40);
  json = "{\"remembered\":";
  appendDevice(json, remembered);
  json += ",\"connected\":";
  appendDevice(json, active);
  json += ",\"state\":\"";
  json += unavailable ? "unavailable" : busy ? "busy" : connected ? "connected"
                       : remembered.version ? "retrying" : "idle";
  json += "\",\"connectFailed\":";
  json += failed ? "true" : "false";
  json += ",\"storageFailed\":";
  json += storageError ? "true" : "false";
  json += ",\"discovery\":\"";
  json += gatt == Discovery::Running ? "running" : gatt == Discovery::Complete ? "complete"
          : gatt == Discovery::Partial ? "partial" : "idle";
  json += "\",\"services\":[";
  unsigned chr = 0;
  for (unsigned i = 0; i < count; ++i)
  {
    if (i) json += ',';
    json += "{\"uuid\":\"";
    json += serviceSnapshot[i].uuid;
    json += "\",\"characteristics\":[";
    bool first = true;
    while (chr < chars && characteristicSnapshot[chr].service == i)
    {
      if (!first) json += ',';
      first = false;
      json += '"';
      json += characteristicSnapshot[chr++].uuid;
      json += '"';
    }
    json += "]}";
  }
  json += "]}";
  sendJson(server, httpStatus, json);
}

bool requestConnection(const String &address, const String &type)
{
  if (address.length() != 17 || type.length() != 1)
    return false;
  bool accepted = false;
  portENTER_CRITICAL(&scanLock);
  if (scanState == ScanState::Complete && !connectRequested && !forgetRequested &&
      !pendingSave.version && !closing && (!connecting || !manualConnect))
  {
    for (unsigned i = 0; i < deviceCount; ++i)
    {
      const auto &device = devices[i];
      if (!device.connectable || device.addressType > 3 || type[0] != '0' + device.addressType)
        continue;
      char formatted[18];
      formatAddress(formatted, device.address);
      if (address != formatted)
        continue;
      requested = {};
      requested.version = 1;
      requested.addressType = device.addressType & 1;
      memcpy(requested.address, device.address, sizeof(requested.address));
      requested.nameLength = device.nameLength;
      memcpy(requested.name, device.name, device.nameLength);
      connectRequested = accepted = true;
      connectFailed = storageFailed = false;
      break;
    }
  }
  portEXIT_CRITICAL(&scanLock);
  return accepted;
}

#if CONFIG_BT_NIMBLE_ENABLED
void closeConnection(uint16_t handle)
{
  const int result = ble_gap_terminate(handle, BLE_ERR_REM_USER_CONN_TERM);
  if (result == 0 || result == BLE_HS_EALREADY)
    return;
  portENTER_CRITICAL(&scanLock);
  closing = false;
  if (result == BLE_HS_ENOTCONN && connection == handle)
  {
    connection = NoConnection;
    resetDiscovery(Discovery::Idle);
  }
  else if (result != BLE_HS_ENOTCONN)
  {
    connectFailed = true;
    connectRequested = false;
  }
  portEXIT_CRITICAL(&scanLock);
  if (result != BLE_HS_ENOTCONN)
    Serial.printf("[BLE] Could not close connection: %d\n", result);
}

bool writeSavedDevice(const SavedDevice &device, bool remove)
{
  Preferences prefs;
  if (!prefs.begin("mui-ble", false))
    return false;
  if (remove)
    return !prefs.isKey("peer") || prefs.remove("peer");
  return prefs.putBytes("peer", &device, sizeof(device)) == sizeof(device);
}

void serviceConnection()
{
  portENTER_CRITICAL(&scanLock);
  const SavedDevice toSave = pendingSave;
  const bool forget = forgetRequested && !connecting && !closing && !toSave.version;
  const SavedDevice previous = forget && !saved.version ? target : saved;
  portEXIT_CRITICAL(&scanLock);

  if (toSave.version || forget)
  {
    const bool success = writeSavedDevice(toSave, forget);
    portENTER_CRITICAL(&scanLock);
    storageFailed = !success;
    if (success)
      saved = toSave;
    if (sameAddress(pendingSave, toSave))
      pendingSave = {};
    if (forget)
    {
      forgetRequested = false;
      closing = success && connection != NoConnection;
    }
    const uint16_t closeHandle = forget && closing ? connection : NoConnection;
    portEXIT_CRITICAL(&scanLock);
    if (closeHandle != NoConnection)
      closeConnection(closeHandle);
    if (success && previous.version && !changingAddress(previous) && !sameAddress(previous, toSave))
    {
      const auto address = nativeAddress(previous);
      if (ble_hs_synced())
        ble_gap_unpair(&address);
    }
    return;
  }

  const uint32_t now = millis();
  portENTER_CRITICAL(&scanLock);
  const int ownType = hostAddressType;
  const uint16_t handle = connection;
  const bool ready = ownType >= 0 && !connecting && !closing && !forgetRequested &&
                     scanState != ScanState::Starting && scanState != ScanState::Scanning;
  const bool selectActive = ready && connectRequested && handle != NoConnection &&
                            sameAddress(requested, target);
  if (selectActive)
  {
    if (!sameAddress(saved, target))
      pendingSave = target;
    connectRequested = false;
  }
  const bool replace = ready && connectRequested && handle != NoConnection;
  const bool start = ready && handle == NoConnection &&
                     (connectRequested || (saved.version && int32_t(now - retryAt) >= 0));
  if (replace)
    closing = true;
  if (start)
  {
    target = connectRequested ? requested : saved;
    manualConnect = connectRequested;
    connectRequested = false;
    connecting = true;
  }
  const SavedDevice peer = target;
  portEXIT_CRITICAL(&scanLock);
  if (replace)
    closeConnection(handle);
  if (start)
  {
    const auto address = nativeAddress(peer);
    ble_gap_conn_params parameters{};
    parameters.scan_itvl = 192;
    parameters.scan_window = 64;
    parameters.itvl_min = 24;
    parameters.itvl_max = 40;
    parameters.supervision_timeout = 400;
    const int result = ble_gap_connect(uint8_t(ownType), &address, 6000, &parameters,
                                       onConnectionEvent, nullptr);
    if (result != 0)
      handleConnectFailure(result);
  }
}

void serviceScan();

void runBluetoothWork(void *)
{
  while (true)
  {
    serviceScan();
    serviceConnection();
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}
#endif
}

void prepareBluetoothSetup(bool onlyRemembered)
{
#if CONFIG_BT_NIMBLE_ENABLED
  static bool attempted = false;
  if (attempted)
    return;
  {
    Preferences prefs;
    if (prefs.begin("mui-ble", true) && prefs.getBytesLength("peer") == sizeof(saved))
    {
      SavedDevice stored{};
      if (prefs.getBytes("peer", &stored, sizeof(stored)) == sizeof(stored) &&
          stored.version == 1 && stored.addressType <= 1 && stored.nameLength <= sizeof(stored.name))
        saved = stored;
    }
  }
  if (onlyRemembered && !saved.version)
    return;
  attempted = true;
  // A controller panic must not keep the rest of the setup portal offline.
  const bool recovering = bluetoothInitInProgress == BluetoothInitMarker && esp_reset_reason() == ESP_RST_PANIC;
  bluetoothInitInProgress = 0;
  if (recovering)
  {
    Serial.println("[BLE] Controller initialization panicked on the previous boot");
    changeState(ScanState::Unavailable);
    return;
  }
  Serial.printf("[BLE] Initializing before Wi-Fi, free heap %u, largest block %u\n",
                unsigned(ESP.getFreeHeap()), unsigned(ESP.getMaxAllocHeap()));
  bluetoothInitInProgress = BluetoothInitMarker;
  const esp_err_t result = nimble_port_init();
  bluetoothInitInProgress = 0;
  if (result != ESP_OK)
  {
    Serial.printf("[BLE] Init failed: %s\n", esp_err_to_name(result));
    changeState(ScanState::Unavailable);
    return;
  }
  ble_hs_cfg.reset_cb = onBluetoothReset;
  ble_hs_cfg.sync_cb = onBluetoothSync;
  ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
  ble_hs_cfg.sm_bonding = 1;
  ble_hs_cfg.sm_io_cap = BLE_HS_IO_NO_INPUT_OUTPUT;
  ble_hs_cfg.sm_our_key_dist |= BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
  ble_hs_cfg.sm_their_key_dist |= BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
  ble_store_config_init();
  nimble_port_freertos_init(runBluetoothHost);
  retryAt = millis();
  if (xTaskCreatePinnedToCore(runBluetoothWork, "BLE setup", 4096, nullptr, 1, nullptr, 0) != pdPASS)
    changeState(ScanState::Unavailable);
#else
  changeState(ScanState::Unavailable);
#endif
}

void registerBluetoothSetupRoutes(WebServer &server)
{
  server.on("/bluetooth", HTTP_GET, [&server]() {
    server.sendHeader("Cache-Control", "no-store");
    server.send_P(200, "text/html; charset=UTF-8", BLUETOOTH_SETUP_PAGE);
  });
  server.on("/bluetooth/scan", HTTP_POST, [&server]() {
    startScan();
    sendScanStatus(server, 202);
  });
  server.on("/bluetooth/scan", HTTP_GET, [&server]() { sendScanStatus(server, 200); });
  server.on("/bluetooth/device", HTTP_GET, [&server]() { sendConnectionStatus(server); });
  server.on("/bluetooth/connect", HTTP_POST, [&server]() {
    const bool accepted = requestConnection(server.arg("address"), server.arg("type"));
    sendConnectionStatus(server, accepted ? 202 : 409);
  });
  server.on("/bluetooth/forget", HTTP_POST, [&server]() {
    portENTER_CRITICAL(&scanLock);
    const bool accepted = scanState != ScanState::Unavailable && !forgetRequested && !connectRequested &&
                          !manualConnect && !pendingSave.version && !closing &&
                          (saved.version || connection != NoConnection);
    if (accepted)
    {
      forgetRequested = true;
      storageFailed = connectFailed = false;
    }
    portEXIT_CRITICAL(&scanLock);
    sendConnectionStatus(server, accepted ? 202 : 409);
  });
}

namespace
{
#if CONFIG_BT_NIMBLE_ENABLED
void serviceScan()
{
  portENTER_CRITICAL(&scanLock);
  const ScanState state = scanState;
  const uint32_t requestedAt = scanRequestedAt;
  portEXIT_CRITICAL(&scanLock);
  if (state == ScanState::Starting)
  {
    if (millis() - requestedAt >= 11000)
    {
      Serial.println("[BLE] Host sync timed out");
      changeState(ScanState::Error);
      return;
    }
    if (!ble_hs_synced())
      return;
    portENTER_CRITICAL(&scanLock);
    const int addressType = scanState == ScanState::Starting && !connecting ? hostAddressType : -1;
    if (addressType >= 0)
    {
      scanState = ScanState::Scanning;
      scanRequestedAt = millis();
    }
    portEXIT_CRITICAL(&scanLock);
    if (addressType < 0)
      return;

    ble_gap_disc_params parameters{};
    parameters.itvl = 192;   // 120 ms
    parameters.window = 64;  // 40 ms, leaving airtime for the setup access point
    parameters.filter_duplicates = 1;
    const int result = ble_gap_disc(uint8_t(addressType), ScanMs, &parameters, onScanEvent, nullptr);
    if (result != 0)
    {
      Serial.printf("[BLE] Scan start failed: %d\n", result);
      changeState(ScanState::Error);
    }
  }
  else if (state == ScanState::Scanning && millis() - requestedAt > ScanMs + 4000)
  {
    Serial.println("[BLE] Scan timed out");
    changeState(ScanState::Error);
    ble_gap_disc_cancel();
  }
}
#endif
}
