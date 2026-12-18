# ESP32 BLE Air Mouse

A wireless Bluetooth Low Energy (BLE) HID air mouse built on a breadboard using an **ESP32**, **MPU-6050** gyroscope, **128x64 SSD1306 OLED** display, and a single tactile push button (`GPIO 4`).

![ESP32 BLE Air Mouse Setup](air-mouse-setup.jpg)



https://github.com/user-attachments/assets/85a8d84a-7909-4b27-8431-60cd5f7a27e9


## Features
- **Wireless BLE HID Mouse:** Connects directly as a standard Bluetooth mouse with custom HID report descriptor (`Report ID 1`).
- **Motion-to-Cursor Control:** Translates MPU-6050 gyroscope tilt/rotation into smooth relative `X` and `Y` cursor movement with deadzone filtering, axis inversion/swap options, and sensitivity tuning.
- **Post-Click Settling Window (`CLICK_SETTLE_MS`):** Dampens cursor movement briefly right after button press/release so finger taps do not throw the cursor off target.
- **90° Rotated OLED HUD & Live Tilt Radar:** Runs in a vertical `64x128` (`OLED_ROTATION = 1`) layout showing connection status (`BLE`), mode (`LIVE` / `PAUS`), last action (`CLICK`, `2X CLK`, `PAUSED`), live `X` / `Y` telemetry, and a real-time tilt radar box with click pulse feedback.
- **Single-Button Gesture Controls (`GPIO 4`):**
  - **Single Tap:** Left Click (`CLICK`)
  - **Double Tap:** Double Click (`2X CLK`)
  - **Long Hold (`> 600ms`):** Toggle Cursor Pause / Resume (`LIVE` / `PAUS`)

## Hardware & Pinout
| Component | ESP32 Pin | Notes |
| :--- | :--- | :--- |
| SSD1306 OLED (`SDA`) | `GPIO 21` | I2C (`0x3C`) |
| SSD1306 OLED (`SCL`) | `GPIO 22` | I2C |
| MPU-6050 (`SDA`) | `GPIO 21` | Shared I2C (`0x68`) |
| MPU-6050 (`SCL`) | `GPIO 22` | Shared I2C |
| Tactile Button | `GPIO 4` | Configured with `INPUT_PULLUP` (active LOW to GND) |

## Usage
1. Place the breadboard flat on a steady surface and power on the ESP32 (`CAL GYRO` runs for ~2–3 seconds).
2. Pair and connect to **`ESP32 Air Mouse`** in your device's Bluetooth settings (`BLE: OK`).
3. Tilt or rotate the board gently to move the cursor and watch the live radar dot + `X`/`Y` values.
4. Use a single tap to click, double tap to double-click, or hold `GPIO 4` (`> 600ms`) to pause/resume cursor motion.

## Tuning Parameters
- `OLED_ROTATION`: Set to `1` or `3` depending on physical panel orientation.
- `sensitivity` & `GYRO_DIV`: Adjust overall cursor speed and responsiveness.
- `DEADZONE`: Filters out minor hand shake and breadboard vibration.
- `CLICK_SETTLE_MS`: Sets post-click stabilization time in milliseconds.
