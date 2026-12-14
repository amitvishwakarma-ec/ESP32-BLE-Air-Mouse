#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLEHIDDevice.h>
#include <HIDTypes.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_ADDR 0x3C
#define MPU_ADDR  0x68
#define BTN_PIN   4

// 90-degree rotated upright orientation (1 or 3 depending on panel direction)
const uint8_t OLED_ROTATION = 1;

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// Standard 3-button + X/Y Mouse HID Report Descriptor
static const uint8_t MOUSE_REPORT_MAP[] = {
  0x05, 0x01,        // Usage Page (Generic Desktop Ctrls)
  0x09, 0x02,        // Usage (Mouse)
  0xA1, 0x01,        // Collection (Application)
  0x09, 0x01,        //   Usage (Pointer)
  0xA1, 0x00,        //   Collection (Physical)
  0x85, 0x01,        //     Report ID (1)
  0x05, 0x09,        //     Usage Page (Button)
  0x19, 0x01,        //     Usage Minimum (0x01)
  0x29, 0x03,        //     Usage Maximum (0x03)
  0x15, 0x00,        //     Logical Minimum (0)
  0x25, 0x01,        //     Logical Maximum (1)
  0x95, 0x03,        //     Report Count (3)
  0x75, 0x01,        //     Report Size (1)
  0x81, 0x02,        //     Input (Data,Var,Abs,No Wrap,Linear,Preferred State,No Null Position)
  0x95, 0x01,        //     Report Count (1)
  0x75, 0x05,        //     Report Size (5)
  0x81, 0x03,        //     Input (Const,Var,Abs,No Wrap,Linear,Preferred State,No Null Position)
  0x05, 0x01,        //     Usage Page (Generic Desktop Ctrls)
  0x09, 0x30,        //     Usage (X)
  0x09, 0x31,        //     Usage (Y)
  0x15, 0x81,        //     Logical Minimum (-127)
  0x25, 0x7F,        //     Logical Maximum (127)
  0x75, 0x08,        //     Report Size (8)
  0x95, 0x02,        //     Report Count (2)
  0x81, 0x06,        //     Input (Data,Var,Rel,No Wrap,Linear,Preferred State,No Null Position)
  0xC0,              //   End Collection (Physical)
  0xC0               // End Collection (Application)
};

BLEHIDDevice* hid;
BLECharacteristic* inputMouse;
volatile bool bleConnected = false;

class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) override {
    bleConnected = true;
  }
  void onDisconnect(BLEServer* pServer) override {
    bleConnected = false;
    BLEDevice::startAdvertising();
  }
};

// Orientation & Stability Tuning
const bool SWAP_XY                     = false;
const bool INVERT_X                    = false;
const bool INVERT_Y                    = true;
float sensitivity                      = 0.5;
const int DEADZONE                     = 420;
const float GYRO_DIV                   = 2800.0;
const unsigned long CLICK_SETTLE_MS    = 220;
const unsigned long DOUBLE_TAP_MS      = 320;

// Gyro Calibration Offsets
float gyroX_offset = 0, gyroY_offset = 0, gyroZ_offset = 0;

// Button, Radar & UI State
bool cursorActive = true;
bool lastBtnState = HIGH;
bool pendingSingleClick = false;
bool longPressHandled = false;
unsigned long btnPressTime = 0;
unsigned long lastTapReleaseTime = 0;
unsigned long lastBtnEventTime = 0;
unsigned long clickFlashUntil = 0;
unsigned long lastOledUpdate = 0;
String lastAction = "Ready";
int liveX = 0;
int liveY = 0;

// Live Radar Dot Position
float radarX = 0.0;
float radarY = 0.0;

void sendMouseReport(uint8_t buttons, int8_t x, int8_t y) {
  if (!bleConnected || inputMouse == nullptr) return;
  uint8_t report[3] = { buttons, (uint8_t)x, (uint8_t)y };
  inputMouse->setValue(report, sizeof(report));
  inputMouse->notify();
}

void performSingleClick() {
  sendMouseReport(0x01, 0, 0);
  delay(40);
  sendMouseReport(0x00, 0, 0);
}

void performDoubleClick() {
  performSingleClick();
  delay(75);
  performSingleClick();
}

void wakeMPU() {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x6B); // PWR_MGMT_1
  Wire.write(0x00); // Wake up MPU-6050
  Wire.endTransmission(true);
}

void readRawGyro(int16_t &gx, int16_t &gy, int16_t &gz) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x43); // GYRO_XOUT_H
  Wire.endTransmission(false);
  Wire.requestFrom(MPU_ADDR, 6, true);

  gx = (Wire.read() << 8) | Wire.read();
  gy = (Wire.read() << 8) | Wire.read();
  gz = (Wire.read() << 8) | Wire.read();
}

void calibrateGyro() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(2, 34);
  display.println("CAL GYRO");
  display.setCursor(2, 48);
  display.println("Keep flat");
  display.display();

  long sumX = 0, sumY = 0, sumZ = 0;
  int16_t gx, gy, gz;
  delay(400);

  for (int i = 0; i < 300; i++) {
    readRawGyro(gx, gy, gz);
    sumX += gx;
    sumY += gy;
    sumZ += gz;
    delay(3);
  }
  gyroX_offset = sumX / 300.0;
  gyroY_offset = sumY / 300.0;
  gyroZ_offset = sumZ / 300.0;
}

void setupBLEMouse() {
  BLEDevice::init("ESP32 Air Mouse");
  BLEServer* pServer = BLEDevice::createServer();
  pServer->setCallbacks(new ServerCallbacks());

  hid = new BLEHIDDevice(pServer);
  inputMouse = hid->inputReport(1); // Matches Report ID 1

  hid->manufacturer()->setValue("Amit Makers");
  hid->pnp(0x02, 0xE502, 0xA111, 0x0210);
  hid->hidInfo(0x00, 0x01);

  hid->reportMap((uint8_t*)MOUSE_REPORT_MAP, sizeof(MOUSE_REPORT_MAP));
  hid->startServices();

  BLEAdvertising* pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->setAppearance(HID_MOUSE);
  pAdvertising->addServiceUUID(hid->hidService()->getUUID());
  pAdvertising->start();
}

void formatAxisToken(char* buf, size_t len, char axis, int val) {
  int clamped = constrain(val, -99, 99);
  char sign = (clamped < 0) ? '-' : '+';
  snprintf(buf, len, "%c%c%d", axis, sign, abs(clamped));
}

void updateOLED(bool connected) {
  unsigned long now = millis();
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);

  // Upright 64x128 Layout: Top Status + Live X/Y + Bottom Tilt Radar
  display.setCursor(2, 2);
  display.print("AIR MOUSE");
  display.drawFastHLine(0, 12, 64, SSD1306_WHITE);

  display.setCursor(2, 15);
  display.print("BLE:");
  display.println(connected ? "OK" : "WAIT");

  display.setCursor(2, 25);
  display.print("MOD:");
  display.println(cursorActive ? "LIVE" : "PAUS");

  display.setCursor(2, 35);
  display.print("ACT:");
  display.println(lastAction);

  char xBuf[8], yBuf[8];
  formatAxisToken(xBuf, sizeof(xBuf), 'X', liveX);
  formatAxisToken(yBuf, sizeof(yBuf), 'Y', liveY);
  display.setCursor(2, 47);
  display.print(xBuf);
  display.print(" ");
  display.print(yBuf);

  // Bottom 56x56 Live Tilt Radar Box
  const int boxX = 4;
  const int boxY = 62;
  const int boxW = 56;
  const int boxH = 56;
  const int cx = boxX + boxW / 2;
  const int cy = boxY + boxH / 2;

  display.drawRect(boxX, boxY, boxW, boxH, SSD1306_WHITE);
  display.drawFastHLine(cx - 4, cy, 9, SSD1306_WHITE);
  display.drawFastVLine(cx, cy - 4, 9, SSD1306_WHITE);

  int dotX = cx + constrain((int)radarX, -22, 22);
  int dotY = cy + constrain((int)radarY, -22, 22);

  if (now < clickFlashUntil) {
    display.drawCircle(dotX, dotY, 6, SSD1306_WHITE);
    display.fillCircle(dotX, dotY, 3, SSD1306_WHITE);
  } else if (!cursorActive) {
    display.drawCircle(dotX, dotY, 3, SSD1306_WHITE);
  } else {
    display.fillCircle(dotX, dotY, 2, SSD1306_WHITE);
  }

  display.display();
}

void setup() {
  Serial.begin(115200);
  pinMode(BTN_PIN, INPUT_PULLUP);
  Wire.begin(21, 22);

  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    while (true);
  }

  display.setRotation(OLED_ROTATION);
  wakeMPU();
  calibrateGyro();
  setupBLEMouse();
  updateOLED(false);
}

void loop() {
  bool connected = bleConnected;
  unsigned long now = millis();

  // Button Handling: Single Tap = Left Click, Double Tap = Double Click, Long Hold (>600ms) = Pause/Resume
  bool btnState = digitalRead(BTN_PIN);
  if (lastBtnState == HIGH && btnState == LOW) {
    btnPressTime = now;
    lastBtnEventTime = now;
    longPressHandled = false;
  } else if (btnState == LOW && !longPressHandled && (now - btnPressTime > 600)) {
    pendingSingleClick = false;
    cursorActive = !cursorActive;
    lastAction = cursorActive ? "LIVE" : "PAUSED";
    longPressHandled = true;
    lastBtnEventTime = now;
    updateOLED(connected);
  } else if (lastBtnState == LOW && btnState == HIGH) {
    lastBtnEventTime = now;
    if (!longPressHandled && (now - btnPressTime > 30)) {
      if (pendingSingleClick && (now - lastTapReleaseTime <= DOUBLE_TAP_MS)) {
        pendingSingleClick = false;
        if (connected) {
          performDoubleClick();
          lastAction = "2X CLK";
          clickFlashUntil = millis() + 280;
        } else {
          lastAction = "NO BLE";
        }
        lastBtnEventTime = millis();
        updateOLED(connected);
      } else {
        pendingSingleClick = true;
        lastTapReleaseTime = now;
      }
    }
  }
  lastBtnState = btnState;

  // Dispatch single click once double-tap window expires
  if (pendingSingleClick && (now - lastTapReleaseTime > DOUBLE_TAP_MS)) {
    pendingSingleClick = false;
    if (connected) {
      performSingleClick();
      lastAction = "CLICK";
      clickFlashUntil = millis() + 240;
    } else {
      lastAction = "NO BLE";
    }
    lastBtnEventTime = millis();
    updateOLED(connected);
  }

  // Motion to Cursor + Live Radar Dot + Live X/Y Readout
  bool settlingFromClick = (btnState == LOW) || ((millis() - lastBtnEventTime) < CLICK_SETTLE_MS);

  if (cursorActive) {
    int16_t gx, gy, gz;
    readRawGyro(gx, gy, gz);

    float netX = (gz - gyroZ_offset);
    float netY = (gx - gyroX_offset);

    if (abs(netX) < DEADZONE) netX = 0;
    if (abs(netY) < DEADZONE) netY = 0;

    int moveX = (int)(-netX / GYRO_DIV * sensitivity * 10);
    int moveY = (int)( netY / GYRO_DIV * sensitivity * 10);

    if (SWAP_XY) {
      int temp = moveX;
      moveX = moveY;
      moveY = temp;
    }
    if (INVERT_X) moveX = -moveX;
    if (INVERT_Y) moveY = -moveY;

    moveX = constrain(moveX, -127, 127);
    moveY = constrain(moveY, -127, 127);
    liveX = moveX;
    liveY = moveY;ESP32-BLE-Air-Mouse

    if (moveX != 0 || moveY != 0) {
      radarX = constrain(radarX + moveX * 0.45f, -22.0f, 22.0f);
      radarY = constrain(radarY + moveY * 0.45f, -22.0f, 22.0f);
      if (connected && !settlingFromClick) {
        sendMouseReport(0x00, (int8_t)moveX, (int8_t)moveY);
      }
    } else {
      radarX *= 0.82f;
      radarY *= 0.82f;
    }
  } else {
    liveX = 0;
    liveY = 0;
    radarX *= 0.85f;
    radarY *= 0.85f;
  }

  if (millis() - lastOledUpdate > 60) {
    updateOLED(connected);
    lastOledUpdate = millis();
  }

  delay(12);
}