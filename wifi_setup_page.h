#pragma once

// Self-contained because the setup access point does not provide internet access.
constexpr char WIFI_SETUP_PAGE[] = R"HTML(<!doctype html>
<html lang="th">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ตั้งค่าหน้าปัด · MUI</title>
<style>
:root{color-scheme:dark;--page:#0b1016;--panel:#101821;--dial:#0d151d;--ink:#f2f8fc;--muted:#afbfcc;--line:#405364;--track:#334555;--live:#68e3f4;--mint:#65e7c4;--warn:#ffc574;--critical:#ff777f;--unavailable:#9aadbd;font:16px/1.55 system-ui,sans-serif}
*{box-sizing:border-box}
body{margin:0;background:var(--page);color:var(--ink);accent-color:var(--live)}
::selection{background:var(--live);color:var(--page)}
:focus-visible{outline:2px solid var(--live);outline-offset:4px}
a{color:inherit}
header{border-bottom:1px solid var(--line)}
.bar,main{margin-inline:auto}
.bar{display:flex;justify-content:space-between;align-items:center;gap:1rem;width:min(100% - 48px,60rem)}
.wordmark{font-size:1.5rem;font-weight:600;text-decoration:none}
nav{display:flex;gap:16px;align-items:center}
nav a{display:grid;place-items:center;min-height:56px;padding-inline:4px;border-bottom:2px solid transparent;font-weight:500;text-decoration:none;color:var(--muted)}
nav a[aria-current],nav a:hover{color:var(--ink)}
nav a[aria-current]{border-color:var(--live)}
main{width:min(100% - 3rem,74rem);padding-block:1.65rem 2.5rem}
h1{font-size:2.15rem;letter-spacing:-.025em;line-height:1.2;margin:0 0 .45rem;font-weight:820}
p{margin:0;color:var(--muted)}
.intro{max-width:65ch;margin-block-end:1.3rem}
.notice{padding:.75rem 1rem;margin-block:0 1rem;border:1px solid var(--critical);border-radius:12px;color:var(--critical)}
.notice:empty{display:none}
.deck{background:var(--panel);border:1px solid var(--line);border-radius:14px}
.deck{padding:1.35rem 1.5rem 1.15rem}
.slots{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:1.55rem}
.slot{min-width:0;display:grid;justify-items:center;gap:.85rem}
.choice{width:min(100%,18.5rem);display:grid;gap:.35rem}
label{font-weight:700}
.choice label{text-align:center}
select,input,button{font:inherit;min-height:2.85rem;border-radius:8px}
select,input{width:100%;padding:.55rem .7rem;background:var(--dial);border:1px solid #607589;color:var(--ink);caret-color:var(--live)}
select:hover,input:hover{border-color:var(--live)}
button{border:1px solid transparent;padding:.55rem 1rem;font-weight:780;cursor:pointer;white-space:nowrap}
button:disabled{cursor:progress;opacity:.73}
.primary{background:var(--live);color:#09202a}
.primary:hover:enabled{background:#a7eff8}
.secondary{background:var(--dial);border-color:#607589;color:var(--ink)}
.secondary:hover:enabled{border-color:var(--live)}
.dial{--accent:var(--live);--sweep:0deg;--lead:0deg;position:relative;width:min(100%,18.5rem);aspect-ratio:1;background:var(--dial);border:1px solid #678397;border-radius:50%;box-shadow:inset 0 0 0 4px #172631;container-type:inline-size;overflow:hidden}
[data-tone=live]{--accent:var(--live)}
[data-tone=warning]{--accent:var(--warn)}
[data-tone=critical]{--accent:var(--critical)}
[data-tone=unavailable]{--accent:var(--unavailable)}
.scale{position:absolute;inset:6%;border-radius:50%;background:conic-gradient(from 230deg,var(--accent) var(--sweep),var(--track) var(--sweep) 260deg,transparent 260deg);mask:radial-gradient(farthest-side,transparent 91%,#000 92%),repeating-conic-gradient(from 230deg,#000 0 2deg,transparent 2deg 8deg);mask-composite:intersect}
[data-style=race] .scale{background:conic-gradient(from 230deg,var(--mint) var(--lead),var(--accent) var(--lead) var(--sweep),var(--track) var(--sweep) 260deg,transparent 260deg);mask:radial-gradient(farthest-side,transparent 88%,#000 89%),repeating-conic-gradient(from 230deg,#000 0 5deg,transparent 5deg 7deg);mask-composite:intersect}
[data-style=digital] .scale{inset:24% 30% auto;height:4px;border-radius:4px;background:linear-gradient(90deg,var(--accent) var(--meter),var(--track) var(--meter));mask:none}
[data-style=digital] .tick,[data-style=zones] .tick{display:none}
[data-style=needle] .scale{background:conic-gradient(from 230deg,var(--track) 0 260deg,transparent 260deg)}
.needle-pointer{position:absolute;inset:0;transform:rotate(var(--needle));background:var(--accent);clip-path:polygon(50% 7%,54% 22%,46% 22%)}
.speed-bands{position:absolute;inset:23% 18% auto;display:flex;gap:2px;height:max(2px,1.7cqi)}
.speed-bands span{flex:var(--band) 1 0;border-radius:2px;background:linear-gradient(90deg,var(--accent) var(--fill),var(--track) var(--fill))}
.tick{position:absolute;color:var(--muted);font-size:6cqi;font-weight:650;font-variant-numeric:tabular-nums}
.tick.mid{top:15%;left:50%;translate:-50%}
.tick.min{top:73%;left:22%}
.tick.max{top:73%;right:22%}
.readout{position:absolute;inset:28% 5% auto;display:grid;justify-items:center;gap:.1rem;text-align:center}
.metric,.unit{color:var(--muted);font-size:7cqi;font-weight:680}
.number{font-size:25cqi;line-height:1.04;font-weight:820;letter-spacing:-.035em;font-variant-numeric:tabular-nums}
.number[data-metric=speed],.number[data-tone=warning],.number[data-tone=critical],.number[data-tone=unavailable]{color:var(--accent)}
.gauge-status{position:absolute;bottom:10%;left:50%;translate:-50%;white-space:nowrap;color:var(--accent);border:1px solid currentColor;border-radius:6px;padding:0 .4em;font:750 5.2cqi/1.5 system-ui,sans-serif}
.engine-readout{position:absolute;inset:22% 15% auto;display:grid;gap:5.5cqi;color:var(--muted);font:680 6.6cqi/1.3 system-ui,sans-serif}
.engine-readout[hidden]{display:none}
.engine-row{display:grid;grid-template-columns:1fr auto;align-items:center;gap:.25rem}
.engine-row strong{color:var(--ink);font-weight:760;font-variant-numeric:tabular-nums}
.engine-row i{grid-column:1/-1;display:block;height:1.4cqi;border-radius:3px;background:linear-gradient(90deg,var(--accent) var(--row),var(--track) var(--row))}
.compact-readout{position:absolute;inset:12% 20% auto;display:grid;text-align:center;line-height:1.15}
.compact-readout .number{font-size:22cqi}
.compact-readout .unit{font-size:5.5cqi}
[data-style=hero][data-count="2"] .compact-readout{inset-block-start:22%}
.engine-readout.compact-metrics{inset:51% 21% auto;gap:3cqi}
.compact-metrics .engine-row{gap:2cqi}
[data-count="2"] .engine-readout.compact-metrics{inset-block-start:60%}
.compact-metrics strong[data-tone=warning],.compact-metrics strong[data-tone=critical]{color:var(--accent)}
.metrics-grid{position:absolute;inset:21% 14% 28%;display:grid;grid-template-columns:repeat(2,minmax(0,1fr));text-align:center}
.metrics-grid span{display:grid;align-content:center;gap:1cqi;color:var(--muted);font-size:5.2cqi}
.metrics-grid span:nth-child(odd){border-inline-end:1px solid var(--line)}
.metrics-grid span:nth-child(-n+2){border-block-end:1px solid var(--line)}
.metrics-grid .number{font-size:12cqi;color:var(--ink)}
.metrics-grid .number[data-metric=speed],.metrics-grid .number[data-tone=warning],.metrics-grid .number[data-tone=critical]{color:var(--accent)}
.deck-footer{display:flex;justify-content:space-between;align-items:center;gap:1rem;flex-wrap:wrap;border-top:1px solid var(--line);padding-top:1rem;margin-top:1.25rem}
.key{display:flex;flex-wrap:wrap;align-items:center;gap:.45rem .95rem;margin:0;padding:0;list-style:none;font-size:.86rem;color:var(--muted)}
.key li{display:flex;align-items:center;gap:.4rem}
.key li::before{content:"";width:.58rem;height:.58rem;border-radius:2px;background:var(--swatch)}
.choice[hidden]{display:none}
.screen-picker,.preset{display:grid;justify-items:center;width:100%;min-width:0;gap:.6rem;text-align:center;white-space:normal;background:transparent;color:var(--ink);border:1px solid transparent;padding:.35rem;border-radius:10px}
.screen-picker:hover,.screen-picker:focus-visible,.preset:hover,.preset[aria-pressed=true]{border-color:var(--live);background:#172630}
.screen-caption{display:grid;gap:.12rem;min-width:0}
.screen-caption span{color:var(--muted);font-size:.9rem;font-weight:550}
.picker{width:min(100% - 1.5rem,56rem);max-height:calc(100% - 1.5rem);padding:0;scroll-padding-top:88px;background:var(--panel);color:var(--ink);border:1px solid var(--line);border-radius:14px}
.picker::backdrop{background:#05090ed9}
.picker-head{position:sticky;top:0;z-index:1;display:flex;justify-content:space-between;align-items:center;gap:12px;padding:16px 20px;background:var(--panel);border-bottom:1px solid var(--line)}
.picker-head h2{font-size:1.35rem;margin:0 0 .2rem}
.presets{display:grid;gap:24px;padding:16px 20px 20px}
.preset-group h3{margin:0 0 8px;font-size:1rem;font-weight:600}
.preset-grid{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:8px}
.speed-key{margin:-4px 0 12px;font-size:.875rem}
.preset{padding:.65rem;background:var(--dial);border-color:var(--line);font-size:.86rem;font-weight:650}
.preset .dial{max-width:8.5rem}
.preset small{color:var(--live);font-weight:700;font-size:.74rem;min-height:1.1em}
@media(min-width:1050px){main{width:min(100% - 3rem,88rem)}h1{font-size:2.55rem}.intro{font-size:1.06rem}.dial,.choice{width:min(100%,25.5rem)}.deck{padding:1.55rem 1.75rem 1.25rem}.key{font-size:.95rem}.primary{padding-inline:1.45rem}}
@media(max-width:680px){.bar{width:calc(100% - 32px)}main{width:calc(100% - 1.5rem);padding-block-start:1.1rem}h1{font-size:1.78rem}.intro{margin-bottom:1rem}.deck{padding:.85rem}.slots{grid-template-columns:1fr;gap:.55rem}.slot{grid-template-columns:minmax(6.3rem,38%) minmax(0,1fr);align-items:center;justify-items:stretch;gap:.7rem;padding:.35rem 0}.slot+.slot{border-top:1px solid var(--line);padding-top:.8rem}.choice label{text-align:start}.dial{width:100%}.deck-footer{gap:.8rem}.primary{width:100%}.engine-readout{gap:4.6cqi}}
@media(max-width:680px){.bar,nav{gap:8px}nav a{padding-inline:0;font-size:.875rem}.slot.enhanced{display:block}.screen-picker{grid-template-columns:minmax(5rem,38%) minmax(0,1fr);align-items:center;justify-items:stretch;text-align:start}.screen-caption{padding-inline:.3rem}.picker-head,.presets{padding:12px}.preset-grid{grid-template-columns:repeat(2,minmax(0,1fr))}.preset .dial{width:min(100%,8rem)}}
@font-face{font-family:MuiPlex;src:url('/setup-font.woff2') format('woff2');font-weight:400;font-display:swap}
:root{color-scheme:light;--page:#f5f5f1;--panel:#fcfcf9;--plate:#e8e9e3;--ink:#252720;--muted:#555a50;--line:#d5d7cd;--ui-accent:#933d2f;--critical:#9c3834;--dial:#fffefa;font-family:MuiPlex,system-ui,sans-serif;font-synthesis:none}
:focus-visible{outline-color:var(--ui-accent)}
body{accent-color:var(--ui-accent)}
header .bar,main{width:min(calc(100% - 4rem),70rem)}
header .bar{min-height:4rem}
.wordmark{display:inline-flex;align-items:center;gap:.5rem;font:700 1.25rem/1 system-ui,sans-serif;letter-spacing:-.05em}
.mark{font-size:.8rem;color:var(--ui-accent);letter-spacing:.1em}
.setup-menu{position:relative}
.setup-menu summary{display:flex;min-height:44px;align-items:center;padding:0 .75rem;border:1px solid var(--line);border-radius:8px;cursor:pointer;list-style:none}
.setup-menu summary::-webkit-details-marker{display:none}
.setup-menu nav{position:absolute;z-index:2;inset-inline-end:0;top:calc(100% + .5rem);width:12rem;display:block;padding:.25rem .75rem;border:1px solid var(--line);border-radius:8px;background:var(--panel)}
.setup-menu nav a{display:flex;min-height:44px;border:0;color:var(--ink);font-weight:400}
.setup-menu nav a:hover{color:var(--ui-accent)}
.setup-menu nav a+a{border-top:1px solid var(--line)}
main{padding-block:2.25rem 2rem}
h1{font-size:2.5rem;font-weight:400;letter-spacing:0}
.intro{font-size:.95rem;margin-block-end:1.5rem}
.deck{background:none;border:0;padding:0}
.workspace{display:grid;grid-template-columns:minmax(0,2.1fr) minmax(17rem,1fr);gap:1.25rem;align-items:start}
.stage,.inspector{border:1px solid var(--line);border-radius:12px;min-width:0}
.stage{background:var(--plate)}
.stage-head,.stage-foot{display:flex;justify-content:space-between;align-items:center;gap:.5rem;padding:.875rem 1.25rem;font-size:.875rem}
.stage-head h2{font-size:1rem;font-weight:400;margin:0}
.stage-foot{border-top:1px solid var(--line);color:var(--muted)}
.slots{grid-template-columns:repeat(3,minmax(0,1fr));gap:.75rem;padding:1rem 1.25rem}
.slot{gap:.5rem}
.slot:not(.enhanced) select{min-width:0}
.screen-picker,.screen-picker:hover,.screen-picker:focus-visible{display:grid;grid-template-columns:1fr;justify-items:center;align-items:start;text-align:center;background:transparent;border-color:transparent;padding:4px 2px;gap:.5rem}
.screen-picker:hover .screen-caption strong,.screen-picker[aria-pressed=true] .screen-caption strong{color:var(--ui-accent)}
.screen-picker[aria-pressed=true]>.dial{outline:2px solid var(--ui-accent);outline-offset:3px}
.screen-caption{padding:0;text-align:center}
.screen-caption strong,.screen-caption span,label,button,.primary{font-weight:400}
.screen-caption span{font-size:.75rem}
.screen-caption .draft-state{color:var(--ui-accent);min-height:1.15em}
.dial{--dial:#0d151d;--ink:#f2f8fc;--muted:#afbfcc;--line:#405364;--critical:#ff777f;color:var(--ink);font-family:system-ui,sans-serif}
.inspector{background:var(--panel);padding:1.25rem}
.inspector h2,.picker-head h2{font-size:1.4rem;margin:0;font-weight:400}
.edit-caption,.save-note{font-size:.85rem;margin:.25rem 0 .75rem}
.editor-tools{display:grid;gap:.5rem}
.editor-tools select,.editor-tools button{min-height:44px}
.editor-tools select{border-color:#888d81}
.editor-tools select:hover,.editor-tools button:hover:enabled{border-color:var(--ui-accent)}
.editor-tools button{justify-self:start}
.editor-tools .speed-key{font-size:.8rem;margin:0}
.deck-footer{padding-top:.875rem;margin-top:1.25rem}
.deck-footer .save-note{margin:0}
.primary,.primary:hover:enabled{color:#fffdfa;background:var(--ui-accent);white-space:normal}
.secondary{border-color:var(--line)}
.picker{width:min(calc(100% - 2rem),26rem);scroll-padding-top:.5rem}
.picker::backdrop{background:#17191162}
.picker .detail-preview{width:7rem;margin:1rem auto}
.picker-body{padding:0 1.25rem 1.25rem}
.picker-body .sheet-save{margin-top:1rem;width:100%}
[hidden]{display:none!important}
@media(max-width:760px){header .bar,main{width:calc(100% - 2rem)}main{padding-block:1.5rem}h1{font-size:1.95rem}.workspace{display:block}.inspector{display:none}.slots{gap:.5rem;padding:.75rem}.slot,.slot.enhanced{display:grid;grid-template-columns:1fr;border:0;padding:0;justify-items:center}.stage-head,.stage-foot{padding:.625rem .75rem}.screen-caption span:not(.draft-state){display:none}.dial{width:100%}.deck-footer{display:grid}.primary{width:100%}.picker{inset:auto 0 0;margin:0;width:100%;max-width:none;max-height:90dvh;border-radius:16px 16px 0 0}.picker-body{padding-bottom:max(1rem,env(safe-area-inset-bottom))}.sheet-save{white-space:normal}}
</style>
</head>
<body>
<header><div class="bar"><a class="wordmark" href="/" aria-label="MUI หน้าตั้งค่า"><span class="mark" aria-hidden="true">○●○</span>MUI</a><details class="setup-menu"><summary>ตั้งค่าอื่น</summary><nav aria-label="ตั้งค่าอื่น"><a href="/wifi">Wi-Fi</a><a href="/bluetooth">Bluetooth</a><a href="/alerts">แจ้งเตือน</a></nav></details></div></header>
<main id="gauges">
  <h1>ตั้งค่าหน้าปัด</h1>
  <p class="intro" id="guide">เลือกหน้าปัดให้แต่ละจอ ภาพด้านล่างใช้ค่าตัวอย่าง เมื่อบันทึกแล้ว MUI จะรีสตาร์ต</p>
  <p class="notice" role="alert">{{NOTICE}}</p>
  <form class="deck" method="post" action="/gauges" aria-label="หน้าปัดทั้งสามจอ">
    <div class="workspace"><section class="stage" aria-labelledby="stage-title">
    <div class="stage-head"><h2 id="stage-title">แผงหน้าปัด</h2><span>240 × 240 px ต่อจอ</span></div>
    <div class="slots">
      <div class="slot"><div class="dial" aria-hidden="true"></div><div class="choice"><label for="left">จอซ้าย</label><select id="left" name="left">{{LEFT}}</select></div></div>
      <div class="slot"><div class="dial" aria-hidden="true"></div><div class="choice"><label for="center">จอกลาง</label><select id="center" name="center">{{CENTER}}</select></div></div>
      <div class="slot"><div class="dial" aria-hidden="true"></div><div class="choice"><label for="right">จอขวา</label><select id="right" name="right">{{RIGHT}}</select></div></div>
    </div>
    <div class="stage-foot"><span>ค่าบนหน้าปัดเป็นตัวอย่าง</span></div>
    </section><aside class="inspector" id="desktop-inspector" aria-labelledby="inspector-title" hidden>
      <h2 id="inspector-title">จอกลาง</h2><p class="edit-caption" id="inspector-status"></p>
      <div class="editor-tools"><label for="desktop-preset">รูปแบบหน้าปัด</label><select id="desktop-preset"></select><p class="speed-key" id="desktop-speed"></p><button class="secondary" id="desktop-revert" type="button">คืนค่าจอนี้</button></div>
    </aside></div>
    <div class="deck-footer">
      <ul class="key" aria-label="ความหมายของสีบนหน้าปัด"><li style="--swatch:var(--live)">ปกติ</li><li style="--swatch:var(--warn)">เตือน / กำลังเชื่อมต่อ</li><li style="--swatch:var(--critical)">วิกฤต</li><li style="--swatch:var(--unavailable)">ไม่มีข้อมูล / ออฟไลน์</li></ul>
      <p class="save-note" id="save-note" role="status">การบันทึกจะรีสตาร์ต MUI</p>
      <button class="primary" type="submit">บันทึกทั้งสามจอและรีสตาร์ต</button>
    </div>
  </form>
</main>
<dialog class="picker" id="picker" aria-labelledby="picker-title">
  <div class="picker-head">
    <h2 id="picker-title">เลือกหน้าปัด</h2>
    <button class="secondary" id="picker-close" type="button">ปิด</button>
  </div>
  <div class="picker-body">
    <div class="dial detail-preview" id="detail-preview" aria-hidden="true"></div>
    <div class="editor-tools"><label for="mobile-preset">รูปแบบหน้าปัด</label><select id="mobile-preset"></select><p class="speed-key" id="mobile-speed"></p><button class="secondary" id="mobile-revert" type="button">คืนค่าจอนี้</button></div>
    <button class="primary sheet-save" id="mobile-save" type="button">บันทึกทั้งสามจอและรีสตาร์ต</button>
  </div>
</dialog>
<script>
const alertConfig = {{ALERT_CONFIG}};
const speedMaximum = {{SPEED_MAX}};
const sampleReadings = {speed: 64, rpm: 2400, coolant: 96, fuel: 37, throttle: 38};
const metrics = {
  speed: ['SPEED', 'km/h', speedMaximum, [0, Math.floor(speedMaximum / 2), speedMaximum]],
  rpm: ['RPM', 'RPM', 8000, ['0', '4k', '8k']],
  coolant: ['COOLANT', 'C', 120, ['0', '60', '120']],
  fuel: ['FUEL', '%', 100, ['0', '50', '100']],
  throttle: ['THROTTLE', '%', 100, ['0', '50', '100']]
};
const previews = {
  'speed-arc':     ['arc', ['speed', 64]],
  'speed-digital': ['digital', ['speed', 100]],
  'speed-needle':  ['needle', ['speed', 136]],
  'speed-zones':   ['zones', ['speed', 136]],
  rpm:            ['race', ['rpm', 6400]],
  coolant:        ['arc', ['coolant', 112]],
  fuel:           ['arc', ['fuel', 16]],
  throttle:       ['arc', ['throttle', 68]],
  engine:         ['stack', ['coolant', 96], ['fuel', 37], ['throttle', 68]],
  'speed-rpm':    ['hero', ['speed', 100], ['rpm', 3200]],
  'speed-road':   ['hero', ['speed', 64], ['fuel', 37], ['coolant', 96]],
  'drive-overview': ['grid', ['speed', 100], ['rpm', 3200], ['coolant', 96], ['fuel', 37]],
  power:          ['hero', ['rpm', 4100], ['throttle', 68]],
  cooling:        ['hero', ['coolant', 104], ['rpm', 2400]]
};
function metricStatus(metric, value) {
  const [warning, danger, descending, warningLabel, dangerLabel] = alertConfig.rules[metric];
  if (descending ? value <= danger : value >= danger) return [dangerLabel, 'critical', 2];
  if (descending ? value <= warning : value >= warning) return [warningLabel, 'warning', 1];
  return ['LIVE', 'live', 0];
}
function readoutMarkup(metric, value, compact = false) {
  const [label, unit] = metrics[metric];
  const tone = compact || metric === 'speed' ? metricStatus(metric, value)[1] : 'live';
  return '<span class="' + (compact ? 'compact-readout' : 'readout') + '"><span class="metric">' +
    (metric === 'rpm' ? 'ENGINE' : label) + '</span><strong class="number" data-metric="' + metric +
    '" data-tone="' + tone + '">' + value + '</strong><span class="unit">' + unit + '</span></span>';
}
function rowMarkup([metric, value], highlight = true) {
  const [label, unit, max] = metrics[metric];
  const tone = metricStatus(metric, value)[1];
  const suffix = metric === 'coolant' ? ' C' : metric === 'rpm' ? '' : unit;
  return '<span class="engine-row"><span>' + label + '</span><strong data-tone="' +
    (highlight ? tone : 'live') + '">' + value + suffix + '</strong><i data-tone="' + tone +
    '" style="--row:' + (value / max * 100) + '%"></i></span>';
}
function speedBands(value) {
  const [warning, danger, descending] = alertConfig.rules.speed;
  const limits = [0, Math.min(descending ? danger + 1 : warning, speedMaximum),
    Math.min(descending ? warning + 1 : danger, speedMaximum), speedMaximum];
  return '<span class="speed-bands">' + limits.slice(0, -1).map((start, index) => {
    const width = limits[index + 1] - start;
    if (!width) return '';
    const tone = metricStatus('speed', start)[1];
    const fill = Math.max(0, Math.min((value - start) / width * 100, 100));
    return '<span data-tone="' + tone + '" style="--band:' + width + ';--fill:' + fill + '%"></span>';
  }).join('') + '</span>';
}
function previewBar(readings, [mode, minimum]) {
  const values = {...sampleReadings, ...Object.fromEntries(readings)};
  let status = 'LIVE';
  let tone = 'live';
  let strongest = 0;
  for (const metric of ['coolant', 'fuel', 'rpm', 'speed', 'throttle']) {
    const [label, color, level] = metricStatus(metric, values[metric]);
    if (level >= minimum && level > strongest) {
      [status, tone, strongest] = [label, color, level];
    }
  }
  if (strongest) return [status, tone];
  if (mode === 0) return ['LIVE', 'live'];
  if (mode === 1) return ['', 'live'];
  const metric = Object.keys(metrics)[mode - 2];
  const [label, unit] = metrics[metric];
  const value = values[metric];
  if (metric === 'rpm') return [value + ' RPM', 'live'];
  return [label + ' ' + value + (unit === '%' ? '' : ' ') + unit, 'live'];
}
function renderDial(dial, id, panel) {
  const [style, ...readings] = previews[id] || previews['speed-arc'];
  const [metric, value] = readings[0];
  const [, , max, ticks] = metrics[metric];
  const [status, statusTone] = previewBar(readings, panel);
  dial.dataset.style = style;
  dial.dataset.tone = metricStatus(metric, value)[1];
  dial.dataset.count = readings.length;
  let content;
  if (style === 'stack') {
    content = '<span class="engine-readout">' + readings.map(reading => rowMarkup(reading, false)).join('') + '</span>';
  } else if (style === 'hero') {
    content = readoutMarkup(metric, value, true) + '<span class="engine-readout compact-metrics">' +
      readings.slice(1).map(reading => rowMarkup(reading)).join('') + '</span>';
  } else if (style === 'grid') {
    const titles = {speed: 'SPEED km/h', rpm: 'RPM', coolant: 'COOLANT C', fuel: 'FUEL %'};
    content = '<span class="metrics-grid">' + readings.map(([key, number]) =>
      '<span>' + titles[key] + '<strong class="number" data-metric="' + key + '" data-tone="' +
      metricStatus(key, number)[1] + '">' + number + '</strong></span>').join('') + '</span>';
  } else {
    const fraction = Math.min(value / max, 1);
    dial.style.setProperty('--sweep', (260 * fraction) + 'deg');
    dial.style.setProperty('--lead', (260 * Math.min(fraction, 27 / 44)) + 'deg');
    dial.style.setProperty('--meter', (100 * fraction) + '%');
    dial.style.setProperty('--needle', (260 * fraction - 130) + 'deg');
    const scale = style === 'zones' ? speedBands(value) : '<span class="scale"></span>';
    const needle = style === 'needle' ? '<span class="needle-pointer"></span>' : '';
    content = scale + needle + ticks.map((tick, index) =>
      '<span class="tick ' + ['min', 'mid', 'max'][index] + '">' + tick + '</span>').join('') + readoutMarkup(metric, value);
  }
  dial.innerHTML = content + (status ? '<span class="gauge-status" data-tone="' + statusTone + '">' + status + '</span>' : '');
}
const picker = document.getElementById('picker');
const inspector = document.getElementById('desktop-inspector');
const closePicker = document.getElementById('picker-close');
const form = document.querySelector('.deck');
const mobile = matchMedia('(max-width:760px)');
const fields = [...form.querySelectorAll('.choice select')];
const initial = fields.map(select => select.value);
const editors = ['desktop', 'mobile'].map(prefix => ({
  select: document.getElementById(prefix + '-preset'),
  revert: document.getElementById(prefix + '-revert'),
  speed: document.getElementById(prefix + '-speed')
}));
const [warning, danger, descending] = alertConfig.rules.speed;
const comparison = descending ? 'ไม่เกิน ' : 'ตั้งแต่ ';
const speedHint = 'ความเร็ว (km/h) · เตือน ' + comparison + warning + ' · วิกฤต ' + comparison + danger;
const screens = [];
let active = 1;
let editorSource;
closePicker.addEventListener('click', () => picker.close());
picker.addEventListener('close', () => {
  if (!picker.open && mobile.matches) screens[active].button?.focus({preventScroll:true});
});
function syncEditor() {
  const count = fields.filter((select, index) => select.value !== initial[index]).length;
  document.getElementById('save-note').textContent = count ?
    'ยังไม่บันทึก ' + count + ' จอ · การบันทึกจะรีสตาร์ต MUI' : 'การบันทึกจะรีสตาร์ต MUI';
  screens.forEach(({button, dirty, position}, index) => {
    const select = fields[index];
    const pending = select.value !== initial[index];
    if (button) {
      button.setAttribute('aria-pressed', String(index === active));
      button.setAttribute('aria-label', position + ' · ' + select.options[select.selectedIndex].textContent +
        (pending ? ' · ยังไม่บันทึก' : ''));
    }
    dirty.textContent = pending ? 'ยังไม่บันทึก' : '';
  });
  if (inspector.hidden) return;
  const source = fields[active];
  const changed = source.value !== initial[active];
  document.getElementById('inspector-title').textContent = screens[active].position;
  document.getElementById('picker-title').textContent = screens[active].position;
  document.getElementById('inspector-status').textContent = changed ? 'ยังไม่บันทึก' : 'ค่าที่เปิดจากเครื่อง';
  const showsSpeed = previews[source.value]?.some(reading => Array.isArray(reading) && reading[0] === 'speed');
  for (const {select, revert, speed} of editors) {
    if (editorSource !== source) select.replaceChildren(...Array.from(source.children, item => item.cloneNode(true)));
    select.value = source.value;
    revert.disabled = !changed;
    speed.hidden = !showsSpeed;
    speed.textContent = speedHint;
  }
  editorSource = source;
  if (picker.open) {
    renderDial(document.getElementById('detail-preview'), source.value, alertConfig.panels[active]);
  }
}
for (const [index, select] of fields.entries()) {
  const slot = select.closest('.slot');
  const dial = slot.querySelector('.dial');
  const choice = select.closest('.choice');
  const position = choice.querySelector('label').textContent;
  const panel = alertConfig.panels[index];
  const button = document.createElement('button');
  const name = document.createElement('span');
  const dirty = document.createElement('span');
  dirty.className = 'draft-state';
  const render = () => {
    renderDial(dial, select.value, panel);
    name.textContent = select.options[select.selectedIndex].textContent;
  };
  const screen = {button: null, position, dirty, render};
  screens.push(screen);
  select.addEventListener('change', () => { render(); syncEditor(); });
  if (typeof picker.showModal === 'function') {
    const caption = document.createElement('span');
    const label = document.createElement('strong');
    button.type = 'button';
    button.className = 'screen-picker';
    caption.className = 'screen-caption';
    label.textContent = position;
    caption.append(label, name, dirty);
    button.append(dial, caption);
    slot.append(button);
    slot.classList.add('enhanced');
    choice.hidden = true;
    screen.button = button;
    button.addEventListener('click', () => {
      active = index;
      syncEditor();
      if (mobile.matches) {
        picker.showModal();
        picker.scrollTop = 0;
        syncEditor();
      }
    });
  }
  render();
}
if (typeof picker.showModal === 'function') {
  inspector.hidden = false;
  for (const {select, revert} of editors) {
    select.addEventListener('change', () => {
      fields[active].value = select.value;
      screens[active].render();
      syncEditor();
    });
    revert.addEventListener('click', () => {
      fields[active].value = initial[active];
      screens[active].render();
      syncEditor();
      select.focus();
    });
  }
  document.getElementById('mobile-save').addEventListener('click', () => {
    picker.close();
    form.querySelector('button[type="submit"]').click();
  });
  const syncViewport = () => {
    if (!mobile.matches && picker.open) picker.close();
    for (const {button} of screens) {
      if (mobile.matches) button.setAttribute('aria-haspopup', 'dialog');
      else button.removeAttribute('aria-haspopup');
    }
  };
  if (mobile.addEventListener) mobile.addEventListener('change', syncViewport);
  else mobile.addListener(syncViewport);
  syncViewport();
}
addEventListener('pageshow', () => { screens.forEach(screen => screen.render()); syncEditor(); });
syncEditor();
function openLegacyNetworkLink() {
  if (location.hash === '#network') location.replace('/wifi');
}
addEventListener('hashchange', openLegacyNetworkLink);
openLegacyNetworkLink();
for (const form of document.querySelectorAll('form')) {
  const button = form.querySelector('button[type="submit"]');
  const label = button.textContent;
  form.addEventListener('submit', () => {
    button.disabled = true;
    button.textContent = 'กำลังบันทึก';
    form.setAttribute('aria-busy', 'true');
  });
  addEventListener('pageshow', () => {
    button.disabled = false;
    button.textContent = label;
    form.removeAttribute('aria-busy');
  });
}
</script>
</body>
</html>)HTML";

constexpr char WIFI_NETWORK_PAGE[] = R"HTML(<!doctype html>
<html lang="th">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ตั้งค่า Wi-Fi · MUI</title>
<style>
:root{color-scheme:dark;--page:#0b1016;--panel:#101821;--field:#0d151d;--ink:#f2f8fc;--muted:#afbfcc;--line:#405364;--field-line:#607589;--accent:#68e3f4;--action-ink:#09202a;--error:#ff777f;font:16px/1.6 system-ui,sans-serif}
*{box-sizing:border-box}
body{margin:0;background:var(--page);color:var(--ink)}
::selection{background:var(--accent);color:var(--page)}
:focus-visible{outline:2px solid var(--accent);outline-offset:4px}
header{border-bottom:1px solid var(--line)}
.bar,main{width:min(100% - 48px,60rem);margin-inline:auto}
.bar,nav{display:flex;align-items:center;gap:16px}
.bar{justify-content:space-between}
.wordmark{color:var(--ink);font-size:1.5rem;font-weight:600;text-decoration:none}
nav a{display:grid;place-items:center;min-height:56px;padding-inline:4px;border-bottom:2px solid transparent;color:var(--muted);font-weight:500;text-decoration:none}
nav a:hover,nav a[aria-current]{color:var(--ink)}
nav a[aria-current]{border-bottom-color:var(--accent)}
main{padding-block:48px}
h1,h2,p,dl,dd{margin:0}
h1{font-size:2.25rem;font-weight:600;line-height:1.25}
h2{font-size:1.125rem;font-weight:600;line-height:1.4}
.intro,.return-note,.hint,.action p{color:var(--muted)}
.intro{max-width:65ch;margin-block:8px 28px}
.network-layout{display:grid;grid-template-columns:minmax(0,1.6fr) minmax(0,1fr);align-items:start;gap:40px}
form{display:grid;gap:20px;padding:24px;background:var(--panel);border:1px solid var(--line);border-radius:14px}
.field{display:grid;gap:4px}
label,button{font-weight:600}
input,button{min-height:48px;border:1px solid;border-radius:8px;font:inherit}
input{width:100%;padding:8px 12px;background:var(--field);border-color:var(--field-line);color:var(--ink);caret-color:var(--accent)}
input:hover{border-color:var(--muted)}
input[aria-invalid=true]{border-color:var(--error)}
.hint,.action p{font-size:.875rem}
.action{display:grid;gap:12px;padding-top:16px;border-top:1px solid var(--line)}
button{justify-self:start;padding:8px 16px;background:var(--accent);border-color:transparent;color:var(--action-ink);font-weight:600;cursor:pointer}
button:hover:enabled{background:#a7eff8}
button:active:enabled{border-color:var(--action-ink)}
button:disabled{opacity:.72;cursor:progress}
.network-error{padding:8px 12px;border:1px solid var(--error);border-radius:8px;color:var(--error);overflow-wrap:anywhere}
.network-error:empty{display:none}
.return-guide{padding-block:12px 0;border-top:1px solid var(--line)}
.return-note{margin-block:8px 16px}
.return-guide dl div{display:flex;flex-wrap:wrap;justify-content:space-between;gap:4px 12px;padding-block:8px;border-top:1px solid var(--line)}
dt{color:var(--muted)}
dd{font-weight:500}
code,kbd{font-size:.9375rem;font-variant-numeric:tabular-nums}
@media(max-width:680px){
  .bar,main{width:calc(100% - 32px)}
  .bar,nav{gap:8px}
  nav a{padding-inline:0;font-size:.875rem}
  main{padding-block:28px 32px}
  h1{font-size:1.75rem}
  .intro{margin-block-end:20px}
  .network-layout{grid-template-columns:1fr;gap:24px}
  form{padding:16px}
  button{justify-self:stretch}
}
</style>
</head>
<body>
<header><div class="bar"><a class="wordmark" href="/" aria-label="MUI หน้าตั้งค่า">MUI</a><nav aria-label="หน้าตั้งค่า"><a href="/">หน้าปัด</a><a href="/alerts">แจ้งเตือน</a><a href="/wifi" aria-current="page">Wi-Fi</a><a href="/bluetooth">Bluetooth</a></nav></div></header>
<main>
  <h1>ตั้งค่า Wi-Fi</h1>
  <p class="intro">ให้ MUI รับข้อมูลรถจากอะแดปเตอร์ OBD ผ่าน Wi-Fi</p>
  <div class="network-layout">
    <form method="post" action="/save" aria-label="เครือข่ายของอะแดปเตอร์ OBD">
      <p class="network-error" id="network-error" role="alert" tabindex="-1" autofocus>{{WIFI_ERROR}}</p>
      <div class="field">
        <label for="ssid">ชื่อเครือข่าย (SSID)</label>
        <input id="ssid" name="ssid" value="{{SSID}}" dir="auto" required maxlength="32" autocapitalize="none" autocomplete="off" spellcheck="false" {{SSID_INVALID}}>
        <p class="hint" id="ssid-help">กรอกชื่อเครือข่ายที่อะแดปเตอร์ OBD ใช้อยู่</p>
      </div>
      <div class="field">
        <label for="password">รหัสผ่าน Wi-Fi</label>
        <input id="password" name="password" type="password" maxlength="63" autocomplete="current-password" aria-describedby="password-help{{PASSWORD_ERROR_ID}}" {{PASSWORD_INVALID}}>
        <p class="hint" id="password-help">เว้นว่างได้ถ้าเครือข่ายไม่มีรหัสผ่าน</p>
      </div>
      <div class="action">
        <button type="submit">บันทึก Wi-Fi</button>
        <p>หลังบันทึก MUI จะรีสตาร์ตแล้วลองเชื่อมต่อ Wi-Fi</p>
      </div>
    </form>
    <aside class="return-guide" aria-labelledby="return-title">
      <h2 id="return-title">กลับเข้าโหมดตั้งค่า</h2>
      <p class="return-note">กดปุ่ม <kbd>BOOT</kbd> บน MUI แล้วเชื่อมต่อ Wi-Fi สำหรับตั้งค่า จากนั้นเปิดเว็บตามที่อยู่ด้านล่าง</p>
      <dl>
        <div><dt>Wi-Fi สำหรับตั้งค่า</dt><dd><code>MUI-Setup</code></dd></div>
        <div><dt>ที่อยู่หน้าตั้งค่า</dt><dd><code>192.168.4.1</code></dd></div>
      </dl>
    </aside>
  </div>
</main>
<script>
const form = document.querySelector('form');
const button = form.querySelector('button');
const label = button.textContent;
form.addEventListener('submit', () => {
  button.disabled = true;
  button.textContent = 'กำลังบันทึก';
  form.setAttribute('aria-busy', 'true');
});
addEventListener('pageshow', () => {
  button.disabled = false;
  button.textContent = label;
  form.removeAttribute('aria-busy');
});
</script>
</body>
</html>)HTML";

constexpr char WIFI_SETTINGS_SAVED_PAGE[] = R"HTML(<!doctype html>
<html lang="th">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>บันทึกแล้ว · MUI</title>
<style>:root{color-scheme:dark}body{background:#0b1016;color:#f2f8fc;font:1rem/1.6 system-ui,sans-serif;margin:0;padding:48px 16px}main{max-width:33rem;margin:auto;border-top:1px solid #405364;padding-top:16px}h1{font-size:1.75rem;font-weight:600;line-height:1.35;margin:0}p{margin:8px 0 0;color:#afbfcc}</style>
<main><h1>MUI กำลังรีสตาร์ต</h1><p>บันทึกการตั้งค่าแล้ว เครือข่าย MUI-Setup จะปิดเมื่อออกจากโหมดตั้งค่า</p></main>
</html>)HTML";
