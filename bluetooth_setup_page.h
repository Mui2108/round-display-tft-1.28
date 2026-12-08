#pragma once

constexpr char BLUETOOTH_SETUP_PAGE[] = R"HTML(<!doctype html>
<html lang="th">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Bluetooth · MUI</title>
<style>
:root{color-scheme:dark;--page:#0b1016;--panel:#101821;--ink:#f2f8fc;--muted:#afbfcc;--line:#405364;--accent:#68e3f4;--action-ink:#09202a;--error:#ff777f;font:16px/1.6 system-ui,sans-serif}
*{box-sizing:border-box}
body{margin:0;background:var(--page);color:var(--ink)}
::selection{background:var(--accent);color:var(--page)}
:focus-visible{outline:2px solid var(--accent);outline-offset:3px}
header{border-bottom:1px solid var(--line)}
.bar,main{width:min(100% - 48px,60rem);margin-inline:auto}
.bar,nav{display:flex;align-items:center;gap:16px}
.bar{justify-content:space-between}
.wordmark{color:var(--ink);font-size:1.5rem;font-weight:600;text-decoration:none}
nav a{display:grid;place-items:center;min-height:56px;padding-inline:4px;border-bottom:2px solid transparent;color:var(--muted);text-decoration:none}
nav a:hover,nav a[aria-current]{color:var(--ink)}
nav a[aria-current]{border-color:var(--accent)}
main{padding-block:32px 48px}
h1,h2,p,ul{margin:0}
h1{font-size:2rem;font-weight:600;line-height:1.25}
h2{font-size:1.125rem;font-weight:600}
.intro,.hint,.status,code{color:var(--muted)}
.intro{margin-block:8px 24px;max-width:64ch}
.scan{padding:20px;background:var(--panel);border:1px solid var(--line);border-radius:14px}
.scan+.scan{margin-top:16px}
.scan-head{display:flex;align-items:center;justify-content:space-between;flex-wrap:wrap;gap:12px}
button{min-height:44px;padding:8px 16px;border:1px solid transparent;border-radius:8px;background:var(--accent);color:var(--action-ink);font:inherit;font-weight:600;cursor:pointer}
button:hover:enabled{background:#a7eff8}
button:disabled{opacity:.55;cursor:default}
.secondary{background:transparent;color:var(--ink);border-color:var(--line)}
.secondary:hover:enabled{background:#1c2a36}
.status{margin-top:12px}
.status[data-state=error]{color:var(--error)}
.devices{list-style:none;padding:0}
.devices:not(:empty){margin-top:16px}
.devices li{display:grid;grid-template-columns:minmax(0,1fr) auto;align-items:center;gap:12px;padding-block:12px;border-top:1px solid var(--line)}
strong{font-weight:600;overflow-wrap:anywhere}
code{display:block;font-size:.875rem}
.signal{white-space:nowrap;font-variant-numeric:tabular-nums}
.connect{grid-column:1/-1;justify-self:start}
.gatt{margin-top:16px;border-top:1px solid var(--line);padding-top:12px}
.gatt summary{min-height:44px;cursor:pointer}
.gatt ul{margin-block:6px 12px;padding-left:20px}
.gatt code{overflow-wrap:anywhere}
.hint{margin-top:16px;font-size:.875rem}
@media(min-width:681px){.connect{grid-column:auto}}
@media(min-width:681px){.devices li{grid-template-columns:minmax(0,1fr) auto 13rem}}
@media(max-width:680px){
  .bar,main{width:calc(100% - 32px)}
  .bar,nav{gap:8px}
  nav a{padding-inline:0;font-size:.875rem}
  main{padding-block:24px 32px}
  h1{font-size:1.75rem}
  .scan{padding:16px}
}
</style>
</head>
<body>
<header><div class="bar"><a class="wordmark" href="/" aria-label="MUI หน้าตั้งค่า">MUI</a><nav aria-label="หน้าตั้งค่า"><a href="/">หน้าปัด</a><a href="/alerts">แจ้งเตือน</a><a href="/wifi">Wi-Fi</a><a href="/bluetooth" aria-current="page">Bluetooth</a></nav></div></header>
<main>
  <h1>Bluetooth</h1>
  <p class="intro">เลือกอุปกรณ์ Bluetooth Low Energy (BLE) ให้ MUI เชื่อมต่อและจดจำได้ 1 เครื่อง</p>
  <section class="scan" aria-labelledby="saved-title">
    <div class="scan-head"><h2 id="saved-title">อุปกรณ์ที่จดจำ</h2><button class="secondary" type="button" id="forget" hidden>ลืมอุปกรณ์</button></div>
    <p class="status" id="connection" role="status">กำลังโหลดสถานะ</p>
    <code id="remembered" hidden></code>
    <p class="hint" id="connection-error" role="status" hidden></p>
    <p class="hint" id="private-address" hidden>อุปกรณ์นี้ใช้ที่อยู่ที่เปลี่ยนได้ ถ้าเชื่อมต่อกลับไม่ได้ ให้สแกนและเลือกอีกครั้ง</p>
    <details class="gatt" id="gatt" hidden>
      <summary>Service และ Characteristic UUID</summary>
      <p id="gatt-status" class="status" role="status"></p>
      <ul id="services"></ul>
    </details>
  </section>
  <section class="scan" aria-labelledby="results-title">
    <div class="scan-head"><h2 id="results-title">อุปกรณ์ใกล้เคียง</h2><button type="button" id="scan" disabled>เริ่มสแกน</button></div>
    <p class="status" id="status" role="status">กำลังโหลดสถานะ</p>
    <ul class="devices" id="devices" aria-label="ผลการสแกน"></ul>
  </section>
  <noscript><p class="hint">เปิด JavaScript ในเบราว์เซอร์เพื่อใช้หน้าสแกน</p></noscript>
</main>
<script>
const button = document.querySelector('#scan');
const status = document.querySelector('#status');
const list = document.querySelector('#devices');
const scanUrl = '/bluetooth/scan';
const deviceUrl = '/bluetooth/device';
const forget = document.querySelector('#forget');
const connection = document.querySelector('#connection');
const remembered = document.querySelector('#remembered');
const connectionError = document.querySelector('#connection-error');
const privateAddress = document.querySelector('#private-address');
const gatt = document.querySelector('#gatt');
const gattStatus = document.querySelector('#gatt-status');
const services = document.querySelector('#services');
let connectionState;
let lastServices = '';
let actionPending = false;
let statusRequest = false;
let actionError = '';

function nameOf(device) {
  return device.name.trim() || 'อุปกรณ์ไม่มีชื่อ';
}

async function getJson(url, options = {}) {
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 4500);
  try {
    const response = await fetch(url, {...options, cache: 'no-store', signal: controller.signal});
    if (!response.ok) throw new Error(response.status);
    return await response.json();
  } finally {
    clearTimeout(timeout);
  }
}

function updateActions() {
  const unavailable = !connectionState || connectionState.state === 'unavailable';
  const busy = actionPending || connectionState?.state === 'busy';
  forget.disabled = unavailable || busy;
  for (const action of list.querySelectorAll('button')) {
    const current = connectionState?.connected?.address === action.dataset.address &&
      connectionState?.remembered?.address === action.dataset.address;
    action.disabled = unavailable || busy || current;
    action.textContent = current ? 'เชื่อมต่อแล้ว' : 'เชื่อมต่อและจดจำ';
  }
}

function renderConnection(data) {
  connectionState = data;
  const saved = data.remembered;
  const active = data.connected;
  const message = data.state === 'unavailable' ? 'Bluetooth ใช้งานไม่ได้' :
    data.state === 'busy' && !active ? 'กำลังดำเนินการ…' :
    active ? 'เชื่อมต่อกับ ' + nameOf(active) :
    saved ? 'กำลังลองเชื่อมต่อกลับกับ ' + nameOf(saved) : 'ยังไม่มีอุปกรณ์ที่จดจำ';
  if (connection.textContent !== message) connection.textContent = message;
  remembered.hidden = !saved;
  remembered.textContent = saved ? nameOf(saved) + ' · ' + saved.address : '';
  privateAddress.hidden = !saved?.changingAddress;
  forget.hidden = !saved && !active;
  const error = actionError || (data.storageFailed ? 'บันทึกการเปลี่ยนแปลงไม่สำเร็จ ลองอีกครั้ง' :
    data.connectFailed ? 'เชื่อมต่ออุปกรณ์ที่เลือกไม่สำเร็จ ลองเปิดโหมดค้นหาบนอุปกรณ์แล้วสแกนใหม่' : '');
  if (connectionError.textContent !== error) connectionError.textContent = error;
  connectionError.hidden = !error;

  gatt.hidden = !active;
  if (!active) gatt.open = false;
  gattStatus.textContent = data.discovery === 'running' ? 'กำลังค้นหา UUID…' :
    data.discovery === 'partial' ? 'แสดง UUID ที่ค้นหาได้บางส่วน' :
    data.services.length ? '' : 'ไม่พบ Service';
  const signature = JSON.stringify(data.services);
  if (signature !== lastServices) {
    lastServices = signature;
    services.replaceChildren(...data.services.map(service => {
      const item = document.createElement('li');
      const uuid = document.createElement('code');
      uuid.textContent = service.uuid;
      item.append(uuid);
      if (service.characteristics.length) {
        const chars = document.createElement('ul');
        for (const value of service.characteristics) {
          const entry = document.createElement('li');
          const code = document.createElement('code');
          code.textContent = value;
          entry.append(code);
          chars.append(entry);
        }
        item.append(chars);
      }
      return item;
    }));
  }
  updateActions();
}

async function pollConnection() {
  if (statusRequest || actionPending) return;
  statusRequest = true;
  try {
    const data = await getJson(deviceUrl);
    if (!actionPending) renderConnection(data);
  } catch {
    if (!connectionState) connection.textContent = 'ติดต่อ MUI ไม่ได้';
  } finally {
    statusRequest = false;
  }
}

async function deviceAction(path, device) {
  if (actionPending) return;
  actionPending = true;
  actionError = '';
  updateActions();
  try {
    const body = device ? new URLSearchParams({address: device.address, type: device.type}) : undefined;
    renderConnection(await getJson('/bluetooth/' + path, {method: 'POST', body}));
  } catch (error) {
    actionError = error.message === '409'
      ? 'MUI กำลังดำเนินการหรือผลสแกนเปลี่ยนแล้ว ลองอีกครั้งหลังตรวจสถานะ'
      : 'ส่งคำสั่งไม่สำเร็จ ตรวจการเชื่อมต่อ MUI-Setup';
    if (connectionState) renderConnection(connectionState);
  } finally {
    actionPending = false;
    updateActions();
    pollConnection();
  }
}

function setStatus(text, state) {
  status.textContent = text;
  status.dataset.state = state;
}
function showDevices(devices) {
  const items = [...devices].sort((a, b) => (b.rssi ?? -128) - (a.rssi ?? -128)).map(device => {
    const row = document.createElement('li');
    const identity = document.createElement('div');
    const name = document.createElement('strong');
    const address = document.createElement('code');
    const signal = document.createElement('span');
    name.textContent = nameOf(device);
    address.textContent = device.address;
    signal.className = 'signal';
    signal.textContent = device.rssi === null ? '—' : device.rssi + ' dBm';
    identity.append(name, address);
    row.append(identity, signal);
    if (device.connectable) {
      const select = document.createElement('button');
      select.type = 'button';
      select.className = 'secondary connect';
      select.dataset.address = device.address;
      select.setAttribute('aria-label', 'เชื่อมต่อและจดจำ ' + nameOf(device) + ' ' + device.address);
      select.addEventListener('click', () => deviceAction('connect', device));
      row.append(select);
    } else {
      const scanOnly = document.createElement('span');
      scanOnly.className = 'connect';
      scanOnly.textContent = 'สแกนอย่างเดียว';
      row.append(scanOnly);
    }
    return row;
  });
  list.replaceChildren(...items);
  updateActions();
}
async function scan(method = 'GET') {
  button.disabled = true;
  list.replaceChildren();
  if (method === 'POST') setStatus('กำลังเริ่มสแกน', 'scanning');
  const expires = Date.now() + 16000;
  let unavailable = false;
  try {
    let nextMethod = method;
    while (true) {
      const data = await getJson(scanUrl, {method: nextMethod});
      if (data.state === 'complete') {
        showDevices(data.devices);
        setStatus(data.devices.length ?
          (data.limited ? 'แสดง ' + data.devices.length + ' อุปกรณ์ที่สัญญาณแรงที่สุด' : 'พบ ' + data.devices.length + ' อุปกรณ์') :
          'ไม่พบอุปกรณ์ BLE ลองเปิดโหมดค้นหาบนอุปกรณ์แล้วสแกนอีกครั้ง', 'complete');
        return;
      }
      if (data.state === 'idle') {
        setStatus('กดเริ่มสแกนเพื่อค้นหาอุปกรณ์', 'idle');
        return;
      }
      if (data.state === 'unavailable') {
        unavailable = true;
        setStatus('MUI เปิด Bluetooth ไม่สำเร็จ ดูรายละเอียดใน Serial Monitor', 'error');
        return;
      }
      if (data.state !== 'scanning' || Date.now() >= expires) {
        setStatus('สแกน Bluetooth ไม่สำเร็จ ลองอีกครั้ง', 'error');
        return;
      }
      setStatus('กำลังสแกน Bluetooth…', 'scanning');
      nextMethod = 'GET';
      await new Promise(resolve => setTimeout(resolve, 650));
    }
  } catch {
    setStatus('ติดต่อ MUI ไม่ได้ ตรวจว่าอุปกรณ์ยังเชื่อมกับ MUI-Setup แล้วลองอีกครั้ง', 'error');
  } finally {
    button.disabled = unavailable;
  }
}
button.addEventListener('click', () => scan('POST'));
forget.addEventListener('click', () => deviceAction('forget'));
pollConnection();
setInterval(pollConnection, 2500);
scan();
</script>
</body>
</html>)HTML";
