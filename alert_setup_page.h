#pragma once

constexpr char ALERT_SETUP_PAGE[] = R"HTML(<!doctype html>
<html lang="th">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>การแจ้งเตือน · MUI</title>
<style>
:root{color-scheme:dark;--page:#0b1016;--panel:#101821;--field:#0d151d;--ink:#f2f8fc;--muted:#afbfcc;--line:#405364;--field-line:#607589;--accent:#68e3f4;--warn:#ffc574;--danger:#ff777f;font:16px/1.6 system-ui,sans-serif}
*{box-sizing:border-box}
body{margin:0;background:var(--page);color:var(--ink)}
::selection{color:var(--page);background:var(--accent)}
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
h1,h2,p,legend{margin:0}
h1{font-size:2.15rem;line-height:1.3;font-weight:600}
h2{font-size:1.25rem;line-height:1.4;font-weight:600}
.intro,.help,.ranges{color:var(--muted)}
.intro{margin:8px 0 24px}
form{display:grid;gap:24px}
section{padding:20px;background:var(--panel);border:1px solid var(--line);border-radius:14px}
.section-head{display:flex;align-items:start;justify-content:space-between;flex-wrap:wrap;gap:12px;margin-bottom:16px}
.help{margin-top:4px;font-size:.9375rem}
fieldset{min-width:0;margin:0;padding:0;border:0}
legend,label{font-weight:600}
fieldset+fieldset{margin-top:16px}
.rule,.panel-fields{padding-top:12px;border-top:1px solid var(--line)}
.rule legend,.panel-fields legend{padding:0 8px 0 0}
.rule-controls,.panel-controls{display:grid;grid-template-columns:minmax(0,1.5fr) repeat(2,minmax(0,1fr)) auto;gap:12px;align-items:end}
.panel-controls{grid-template-columns:repeat(2,minmax(0,1fr))}
label{display:grid;gap:4px;font-size:.9375rem;min-width:0}
input,select,button{font:inherit;min-height:44px;border:1px solid var(--field-line);border-radius:8px;padding:8px 12px;color:var(--ink);background:var(--field)}
input,select{width:100%;min-width:0}
input{font-variant-numeric:tabular-nums}
button{font-weight:600;cursor:pointer}
button:hover:enabled{border-color:var(--accent)}
button:disabled{opacity:.7;cursor:progress}
.primary{background:var(--accent);color:#09202a;border-color:transparent}
.primary:hover:enabled{background:#a7eff8}
.ranges{font-size:.875rem;margin-top:8px}
.warning{color:var(--warn)}
.danger,.error{color:var(--danger)}
.error{border:1px solid var(--danger);border-radius:8px;padding:8px 12px}
.error:empty{display:none}
.footer{display:flex;align-items:center;flex-wrap:wrap;gap:8px 16px}
[hidden]{display:none!important}
@media(max-width:680px){
  .bar,main{width:calc(100% - 32px)}
  .bar,nav{gap:8px}
  nav a{padding-inline:0;font-size:.875rem}
  h1{font-size:1.75rem}
  main{padding-block:24px 32px}
  section{padding:16px}
  .rule-controls{grid-template-columns:repeat(2,minmax(0,1fr))}
  .rule-controls label:first-child{grid-column:1/-1}
  .panel-controls{grid-template-columns:1fr}
  .primary{width:100%}
}
</style>
</head>
<body>
<header><div class="bar"><a class="wordmark" href="/" aria-label="MUI หน้าตั้งค่า">MUI</a><nav aria-label="หน้าตั้งค่า"><a href="/">หน้าปัด</a><a href="/alerts" aria-current="page">แจ้งเตือน</a><a href="/wifi">Wi-Fi</a><a href="/bluetooth">Bluetooth</a></nav></div></header>
<main>
  <h1>ตั้งค่าการแจ้งเตือน</h1>
  <p class="intro">กำหนดเกณฑ์ Warning และ Danger ของแต่ละค่า ระบบคำนวณช่วง Normal ให้จากเกณฑ์ที่เลือก</p>
  <form method="post" action="/alerts">
    <p class="error" role="alert" tabindex="-1" autofocus>{{ALERT_ERROR}}</p>
    <section aria-labelledby="threshold-title">
      <div class="section-head">
        <h2 id="threshold-title">เกณฑ์ของแต่ละค่า</h2>
        <button type="button" id="reset-all" hidden>คืนค่าเกณฑ์ทั้งหมด</button>
      </div>
      {{ALERT_RULES}}
    </section>
    <section aria-labelledby="panels-title">
      <div class="section-head"><div><h2 id="panels-title">แถบสถานะของแต่ละจอ</h2><p class="help">เมื่อถึงระดับที่เลือก คำเตือนจะขึ้นแทนค่าบนแถบชั่วคราว สถานะขาดการเชื่อมต่อจะแสดงเสมอ</p></div></div>
      {{ALERT_PANELS}}
    </section>
    <div class="footer">
      <button type="submit" class="primary">บันทึกการแจ้งเตือน</button>
      <p class="help">การคืนค่าเกณฑ์จะมีผลเมื่อกดบันทึก จากนั้น MUI จะรีสตาร์ต</p>
    </div>
  </form>
</main>
<script>
const rules = [...document.querySelectorAll('.rule')];
function updateRange(rule) {
  const [direction, warning, danger] = rule.querySelectorAll('select,input');
  const ranges = rule.querySelector('.ranges');
  const start = warning.valueAsNumber;
  const end = danger.valueAsNumber;
  const down = direction.value === '1';
  const min = Number(warning.min);
  const max = Number(warning.max);
  const valid = start >= min && start <= max && end >= min && end <= max &&
    (down ? end < start && start < max : start < end && start > min);
  danger.setCustomValidity(valid || !warning.value || !danger.value ? '' :
    'เกณฑ์ Warning และ Danger ต้องเรียงตามทิศทางที่เลือก');
  if (!valid) {
    ranges.textContent = 'กรอกเกณฑ์ทั้งสองค่าให้เรียงตามทิศทางที่เลือกและอยู่ในช่วง ' + min + ' ถึง ' + max;
    return;
  }
  const format = (from, to) => from === to ? String(from) : from + ' ถึง ' + to;
  const normal = down ? format(start + 1, max) : format(min, start - 1);
  const caution = down ? format(end + 1, start) : format(start, end - 1);
  const critical = down ? format(min, end) : format(end, max);
  ranges.innerHTML = 'Normal ' + normal + ' · <span class="warning">Warning ' + caution +
    '</span> · <span class="danger">Danger ' + critical + '</span>';
}
function resetRule(rule) {
  for (const control of rule.querySelectorAll('select,input')) control.value = control.dataset.default;
  updateRange(rule);
}
for (const rule of rules) {
  const reset = rule.querySelector('button');
  reset.hidden = false;
  reset.addEventListener('click', () => resetRule(rule));
  rule.addEventListener('input', () => updateRange(rule));
  updateRange(rule);
}
const resetAll = document.querySelector('#reset-all');
resetAll.hidden = false;
resetAll.addEventListener('click', () => rules.forEach(resetRule));
const form = document.querySelector('form');
const save = form.querySelector('[type=submit]');
const label = save.textContent;
form.addEventListener('submit', () => {
  save.disabled = true;
  save.textContent = 'กำลังบันทึก';
});
addEventListener('pageshow', () => {
  save.disabled = false;
  save.textContent = label;
  rules.forEach(updateRange);
});
</script>
</body>
</html>)HTML";
