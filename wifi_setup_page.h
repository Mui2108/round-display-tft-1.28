#pragma once

// Pages served by the Wi-Fi setup portal. Save this file as UTF-8.
constexpr char WIFI_SETUP_PAGE[] = R"HTML(<!doctype html>
<html lang="th">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>MUI Wi-Fi Setup</title>
<style>
  body {
    margin: 0;
    background: #090a0c;
    color: #f5f5f5;
    font: 16px system-ui,sans-serif;
    display: grid;
    min-height: 100vh;
    place-items: center;
  }

  .card {
    width: min(360px,calc(100% - 40px));
    padding: 28px;
    border: 1px solid #282b30;
    border-radius: 22px;
    background: #181a1e;
    box-sizing: border-box;
  }

  h1 {
    margin: 0 0 8px;
    color: #23d2ff;
    font-size: 24px;
  }

  p {
    color: #91959b;
    line-height: 1.5;
  }

  label {
    display: block;
    margin: 20px 0 7px;
    font-size: 13px;
    color: #b9bdc3;
  }

  input {
    box-sizing: border-box;
    width: 100%;
    padding: 13px;
    border: 1px solid #40444b;
    border-radius: 10px;
    background: #090a0c;
    color: #fff;
    font: inherit;
  }

  input:focus {
    outline: 2px solid #23d2ff;
    border-color: transparent;
  }

  button {
    margin-top: 24px;
    width: 100%;
    padding: 14px;
    border: 0;
    border-radius: 10px;
    background: #23f09b;
    color: #07110d;
    font-weight: 800;
    font-size: 16px;
  }

  small {
    display: block;
    margin-top: 16px;
    color: #91959b;
  }
</style>
<main class="card">
  <h1>MUI Wi-Fi</h1>
  <p>ตั้งค่าเครือข่ายสำหรับเชื่อมต่อ OBD</p>
  <form method="post" action="/save">
    <label for="ssid">ชื่อ Wi-Fi (SSID)</label>
    <input id="ssid" name="ssid" maxlength="32" required autofocus>
    <label for="password">รหัสผ่าน</label>
    <input id="password" name="password" type="password" maxlength="63" autocomplete="current-password">
    <button type="submit">บันทึกและเชื่อมต่อ</button>
  </form>
  <small>ข้อมูลจะถูกบันทึกในอุปกรณ์</small>
</main>
</html>)HTML";

constexpr char WIFI_SETTINGS_SAVED_PAGE[] =
    "<meta name=viewport content='width=device-width,initial-scale=1'>"
    "<body style='font-family:system-ui;text-align:center;padding-top:20vh'>"
    "<h2>Saved</h2>"
    "<p>MUI is restarting and connecting to Wi-Fi.</p>"
    "</body>";
