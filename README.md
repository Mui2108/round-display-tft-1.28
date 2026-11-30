# MUI — ESP32-S3 OBD Dashboard

แดชบอร์ดรถยนต์ขนาด 240 × 240 px สำหรับ **ESP32-S3** และจอกลม **GC9A01** อ่านข้อมูลจากอะแดปเตอร์ OBD-II ผ่าน Wi-Fi แล้วแสดงความเร็ว รอบเครื่องยนต์ อุณหภูมิน้ำหล่อเย็น ระดับน้ำมันเชื้อเพลิง และตำแหน่งคันเร่ง

## ความสามารถ

- มาตรวัดความเร็ว 0–200 km/h พร้อมไฟเปลี่ยนเกียร์ที่ 7,400 RPM
- อ่าน OBD-II PIDs มาตรฐาน: RPM (`010C`), speed (`010D`), coolant temperature (`0105`), fuel level (`012F`) และ throttle (`0111`)
- แสดงสถานะกำลังเชื่อมต่อ Wi-Fi / OBD และไอคอนเมื่อ OBD ออฟไลน์
- หน้าจอ RoboEyes เมื่อรถหยุดนิ่งเกิน 10 วินาที หรืออุปกรณ์ออฟไลน์
- ตั้งค่า Wi-Fi ผ่าน access point โดยไม่ต้องใส่รหัสผ่านไว้ในซอร์สโค้ด

## อุปกรณ์ที่ต้องใช้

- บอร์ด ESP32-S3
- จอ IPS กลม GC9A01 แบบ SPI ความละเอียด 240 × 240
- อะแดปเตอร์ OBD-II ที่รับคำสั่ง ELM327 ผ่าน TCP/Wi-Fi
- เครือข่าย Wi-Fi เดียวกับอะแดปเตอร์ OBD

## การต่อจอ

| GC9A01 | ESP32-S3 |
| --- | --- |
| SCL / SCK | GPIO 12 |
| SDA / MOSI | GPIO 11 |
| DC | GPIO 9 |
| CS | GPIO 10 |
| RST | GPIO 8 |
| VCC / GND | ต่อไฟเลี้ยงและกราวด์ตามสเปกของจอและบอร์ด |

ปุ่ม **BOOT (GPIO 0)** ใช้เปิดหน้า Wi-Fi Setup โดยโค้ดกำหนดเป็น active-low และเปิด `INPUT_PULLUP` ไว้แล้ว

## ไลบรารี

ติดตั้งรายการต่อไปนี้ผ่าน Arduino IDE: **Sketch → Include Library → Manage Libraries…**

| ไลบรารี | ใช้สำหรับ | วิธีติดตั้ง |
| --- | --- | --- |
| [LovyanGFX](https://github.com/lovyan03/LovyanGFX) | ขับจอ GC9A01, SPI และ sprite สำหรับวาดหน้าจอ | ค้นหา `LovyanGFX` ใน Library Manager |
| [FluxGarage RoboEyes](https://github.com/FluxGarage/RoboEyes) | แอนิเมชันดวงตาในโหมด idle/offline | ค้นหา `FluxGarage RoboEyes` ใน Library Manager หรือใช้ไลบรารีจาก GitHub |

ไลบรารีต่อไปนี้มากับ **Arduino-ESP32 core by Espressif Systems** ไม่ต้องติดตั้งเพิ่มจาก Library Manager:

- `Arduino.h`
- `WiFi.h`
- `WebServer.h`
- `Preferences.h`

ให้ติดตั้งบอร์ดแพ็กเกจ **esp32 by Espressif Systems** ผ่าน **Tools → Board → Boards Manager…** แล้วเลือกบอร์ด ESP32-S3 ที่ใช้งานจริงก่อนอัปโหลด

## ตั้งค่าและอัปโหลด

1. เปิดไฟล์ `mui.ino` ด้วย Arduino IDE
2. ติดตั้งบอร์ดแพ็กเกจและไลบรารีตามหัวข้อด้านบน
3. เลือกบอร์ด ESP32-S3 และพอร์ต USB ให้ถูกต้อง
4. อัปโหลดสเก็ตช์
5. ครั้งแรก หรือเมื่อต้องเปลี่ยนเครือข่าย ให้กดปุ่ม BOOT บนบอร์ด
6. เชื่อมโทรศัพท์หรือคอมพิวเตอร์กับ Wi-Fi ชื่อ **`MUI-Setup`**
7. เปิด `http://192.168.4.1` แล้วกรอก SSID และรหัสผ่านของเครือข่ายที่อะแดปเตอร์ OBD อยู่
8. กดบันทึก อุปกรณ์จะรีสตาร์ตและเชื่อมต่ออัตโนมัติ

ข้อมูล Wi-Fi ถูกเก็บใน NVS ของ ESP32 ภายใต้ namespace `mui-wifi` จึงไม่ถูกเก็บไว้ใน repository

## การตั้งค่าอะแดปเตอร์ OBD

ค่าปัจจุบันใน `mui.ino` คือ:

```cpp
const IPAddress OBD_IP(192, 168, 1, 3);
constexpr uint16_t OBD_PORT = 35000;
```

แก้สองค่านี้ให้ตรงกับ IP และ TCP port ของอะแดปเตอร์ของคุณ แล้วอัปโหลดใหม่หากอะแดปเตอร์ไม่ได้ใช้ `192.168.1.3:35000` อะแดปเตอร์ต้องรองรับคำสั่ง ELM327 และโปรโตคอล CAN (`ATSP6`) ด้วย

## โครงสร้างไฟล์

| ไฟล์ | รายละเอียด |
| --- | --- |
| `mui.ino` | โปรแกรมหลัก: จอ, Wi-Fi, TCP/OBD และ UI |
| `wifi_setup_page.h` | HTML ของหน้าตั้งค่า Wi-Fi |
| `wifi_off_icon.h` | ไอคอน Wi-Fi ออฟไลน์ในรูปแบบ RGB565 |
| `wifi_off.svg` | ต้นฉบับไอคอน SVG |
| `generate_wifi_icon.py` | สคริปต์สำหรับสร้าง header ไอคอน |

## หมายเหตุ

- ช่วงความเร็วของหน้าปัดกำหนดที่ `MAX_SPEED = 200` และจุด shift อยู่ที่ `SHIFT_RPM = 7400` ปรับได้ใน `mui.ino`
- การใช้งาน OBD ระหว่างขับขี่ควรทำโดยผู้โดยสารหรือเมื่อจอดรถอย่างปลอดภัย
