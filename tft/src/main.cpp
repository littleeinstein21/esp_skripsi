#include <Arduino.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <WiFiManager.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

// =======================
// WIFI ICON STATUS
// =======================
bool wifiConnected = false;
#define WIFI_CONNECTED_COLOR TFT_GREEN
#define WIFI_DISCONNECTED_COLOR TFT_RED

// =======================
// SOLENOID + TFT
// =======================
#define SELENOID_1 26
#define SELENOID_2 27

TFT_eSPI tft = TFT_eSPI();

#define TOUCH_CS 15
XPT2046_Touchscreen ts(TOUCH_CS);

#define TFT_GREY 0x5AEB
#define TFT_DARKBLUE 0x0011
#define TFT_LIGHTGREY 0xC618

// Keypad
#define KEY_W 100
#define KEY_H 45
#define KEY_SPACING 6
#define KEY_START_X 40
#define KEY_START_Y 105

String phoneNumber = "";
#define MAX_PHONE_LENGTH 15

String otpNumber = "";
#define MAX_OTP_LENGTH 6

#define BTN_WIDTH  220
#define BTN_HEIGHT 60
#define BTN_RADIUS 10
#define BACKLIGHT 4

enum ScreenState { MENU, PENGAMBILAN, PENGEMBALIAN, INPUT_OTP };
ScreenState currentScreen = MENU;
ScreenState previousScreen = MENU;
ScreenState otpRequestScreen = MENU;

bool solenoidState1 = false;
bool solenoidState2 = false;
#define SOLENOID_ON_MS 5000
unsigned long solenoid1OffMillis = 0;
unsigned long solenoid2OffMillis = 0;

int btnX, btnY1, btnY2;

// ======================
// FIRESTORE CONFIG (REST API)
// ======================
String projectID   = "appuser-thesis";   // GANTI DENGAN PUNYAMU
String apiKey      = "AIzaSyBsGm7Oc4pDiFgUiDF_47YA5TVnZu3EFmM";  
String firestoreURL = "https://firestore.googleapis.com/v1/projects/appuser-thesis/databases/(default)/documents/users";

// =============================================================
//  WIFI MANAGER
// =============================================================
void setupWifiManager() {
  WiFiManager wm;

  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(TC_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Setup WiFi...", tft.width()/2, tft.height()/2 - 20, 4);
  tft.drawString("Open AP: ESP32-LOCKER", tft.width()/2, tft.height()/2 + 20, 2);

  if (!wm.autoConnect("ESP32-LOCKER")) {
    wifiConnected = false;
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_RED);
    tft.drawString("WiFi Failed!", tft.width()/2, tft.height()/2, 4);
    delay(2000);
    ESP.restart();
  }

  wifiConnected = true;
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_GREEN);
  tft.drawString("WiFi Connected!", tft.width()/2, tft.height()/2, 4);
  delay(1500);
}

// =============================================================
// DRAW WIFI ICON
// =============================================================
void drawWifiIcon() {
  int x = tft.width() - 30;
  int y = 20;

  uint16_t color = wifiConnected ? WIFI_CONNECTED_COLOR : WIFI_DISCONNECTED_COLOR;
  tft.fillCircle(x, y + 10, 3, color);
  tft.drawLine(x - 8, y + 6, x + 8, y + 6, color);
  tft.drawLine(x - 12, y + 2, x + 12, y + 2, color);
  tft.drawLine(x - 16, y - 2, x + 16, y - 2, color);
}

// =============================================================
// UI
// =============================================================
void drawButton(int x, int y, const char* label) {
  tft.fillRoundRect(x, y, BTN_WIDTH, BTN_HEIGHT, BTN_RADIUS, TFT_BLACK);
  tft.drawRoundRect(x, y, BTN_WIDTH, BTN_HEIGHT, BTN_RADIUS, TFT_BLACK);

  tft.setTextColor(TFT_WHITE);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(label, x + BTN_WIDTH / 2, y + BTN_HEIGHT / 2, 4);

  drawWifiIcon();
}

void drawMenu() {
  tft.fillScreen(TFT_GREY);
  int screenW = tft.width();
  int screenH = tft.height();

  btnX = (screenW - BTN_WIDTH) / 2;
  btnY1 = screenH/2 - BTN_HEIGHT - 10;
  btnY2 = screenH/2 + 10;

  drawButton(btnX, btnY1, "PENGAMBILAN");
  drawButton(btnX, btnY2, "PENGEMBALIAN");

  drawWifiIcon();
}

void drawTextBox(const String &text) {
  int boxX = 20;
  int boxY = 60;
  int boxW = tft.width() - 40;
  int boxH = 40;

  tft.fillRoundRect(boxX, boxY, boxW, boxH, 5, TFT_WHITE);
  tft.drawRoundRect(boxX, boxY, boxW, boxH, 5, TFT_BLACK);

  tft.setTextColor(TFT_BLACK);
  tft.setTextDatum(ML_DATUM);
  tft.drawString(text, boxX + 10, boxY + boxH / 2, 4);

  drawWifiIcon();
}

void drawKeypad() {
  const char* keys[12] = {"1","2","3","4","5","6","7","8","9","*","0","#"};

  for (int i = 0; i < 12; i++) {
    int row = i / 3;
    int col = i % 3;
    int x = KEY_START_X + col * (KEY_W + KEY_SPACING);
    int y = KEY_START_Y + row * (KEY_H + KEY_SPACING);

    tft.fillRoundRect(x, y, KEY_W, KEY_H, 8, TFT_DARKBLUE);
    tft.drawRoundRect(x, y, KEY_W, KEY_H, 8, TFT_WHITE);

    tft.setTextColor(TFT_WHITE);
    tft.setTextDatum(MC_DATUM);
    tft.drawString(keys[i], x + KEY_W/2, y + KEY_H/2, 4);
  }

  int delX = KEY_START_X + 3 * (KEY_W + KEY_SPACING);
  int delY = KEY_START_Y;

  tft.fillRoundRect(delX, delY, KEY_W, KEY_H, 8, TFT_RED);
  tft.drawString("DEL", delX + KEY_W/2, delY + KEY_H/2, 4);

  int okY = KEY_START_Y + KEY_H + KEY_SPACING;
  tft.fillRoundRect(delX, okY, KEY_W, KEY_H, 8, TFT_GREEN);
  tft.drawString("OK", delX + KEY_W/2, okY + KEY_H/2, 4);

  int backY = KEY_START_Y + 2*(KEY_H + KEY_SPACING);
  tft.fillRoundRect(delX, backY, KEY_W, KEY_H, 8, TFT_ORANGE);
  tft.drawString("BACK", delX + KEY_W/2, backY + KEY_H/2, 4);

  drawWifiIcon();
}

int getTouchedKey(int x, int y) {
  for (int i = 0; i < 12; i++) {
    int row = i / 3;
    int col = i % 3;
    int keyX = KEY_START_X + col * (KEY_W + KEY_SPACING);
    int keyY = KEY_START_Y + row * (KEY_H + KEY_SPACING);

    if (x>=keyX && x<keyX+KEY_W && y>=keyY && y<keyY+KEY_H) {
      return i;
    }
  }

  int delX = KEY_START_X + 3*(KEY_W + KEY_SPACING);
  int delY = KEY_START_Y;
  if (x>=delX && x<delX+KEY_W && y>=delY && y<delY+KEY_H) return 12;

  int okY = KEY_START_Y + KEY_H + KEY_SPACING;
  if (x>=delX && x<delX+KEY_W && y>=okY && y<okY+KEY_H) return 13;

  int backY = KEY_START_Y + 2*(KEY_H + KEY_SPACING);
  if (x>=delX && x<delX+KEY_W && y>=backY && y<backY+KEY_H) return 14;

  return -1;
}

// =============================================================
// FIRESTORE: CARI NOMOR TELEPON
// =============================================================
bool checkPhoneFirestore(String phone) {
  if (WiFi.status() != WL_CONNECTED) return false;

  HTTPClient http;
  String url = firestoreURL + "?key=" + apiKey;

  http.begin(url);
  int code = http.GET();

  if (code != 200) {
    Serial.println("Firestore Error: " + String(code));
    http.end();
    return false;
  }

  String payload = http.getString();
  http.end();

  Serial.println("Firestore Response:");
  Serial.println(payload);

  DynamicJsonDocument doc(8192);
  deserializeJson(doc, payload);

  JsonArray docs = doc["documents"];

  if (docs.isNull()) return false;

  for (JsonVariant v : docs) {
    String phoneDB = v["fields"]["phone"]["stringValue"].as<String>();
    if (phoneDB == phone) return true;
  }

  return false;
}

// =============================================================
// PHONE INPUT
// =============================================================
void handlePhoneNumberInput() {
  tft.fillScreen(TFT_LIGHTGREY);
  tft.setTextDatum(TC_DATUM);
  tft.setTextColor(TFT_BLACK);
  tft.drawString("Enter Phone Number:", tft.width()/2, 20, 4);

  phoneNumber = "";
  drawTextBox(phoneNumber);
  drawKeypad();

  while (true) {
    if (!ts.touched()) continue;

    TS_Point p = ts.getPoint();
    int x = map(p.x, 3800, 200, 0, tft.width());
    int y = map(p.y, 3800, 200, 0, tft.height());

    int key = getTouchedKey(x, y);

    if (key >= 0 && key <= 11) {
      const char* keys[12] = {"1","2","3","4","5","6","7","8","9","*","0","#"};
      if (phoneNumber.length() < MAX_PHONE_LENGTH) phoneNumber += keys[key];
      drawTextBox(phoneNumber);
      delay(200);
    }
    else if (key == 12) {
      if (phoneNumber.length() > 0) phoneNumber.remove(phoneNumber.length()-1);
      drawTextBox(phoneNumber);
      delay(200);
    }
    else if (key == 13) {

      if (checkPhoneFirestore(phoneNumber)) {
        tft.fillScreen(TFT_GREEN);
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(TFT_WHITE);
        tft.drawString("Nomor ditemukan!", tft.width()/2, tft.height()/2, 4);
        delay(1500);

        previousScreen = currentScreen;
        otpRequestScreen = currentScreen;
        currentScreen = INPUT_OTP;
        return;
      } else {
        tft.fillScreen(TFT_RED);
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(TFT_WHITE);
        tft.drawString("Nomor tidak terdaftar!", tft.width()/2, tft.height()/2, 4);
        delay(1500);

        handlePhoneNumberInput();
        return;
      }
    }
    else if (key == 14) {
      currentScreen = MENU;
      drawMenu();
      return;
    }
  }
}

// =============================================================
// OTP INPUT
// =============================================================
void handleOTPInput() {
  tft.fillScreen(TFT_LIGHTGREY);
  tft.setTextDatum(TC_DATUM);
  tft.drawString("Enter OTP Number:", tft.width()/2, 20, 4);

  otpNumber = "";
  drawTextBox(otpNumber);
  drawKeypad();

  while (true) {
    if (!ts.touched()) continue;

    TS_Point p = ts.getPoint();
    int x = map(p.x, 3800, 200, 0, tft.width());
    int y = map(p.y, 3800, 200, 0, tft.height());

    int key = getTouchedKey(x, y);

    if (key >= 0 && key <= 11) {
      const char* keys[12] = {"1","2","3","4","5","6","7","8","9","*","0","#"};
      if (otpNumber.length() < MAX_OTP_LENGTH) otpNumber += keys[key];
      drawTextBox(otpNumber);
      delay(200);
    }
    else if (key == 12) {
      if (otpNumber.length() > 0) otpNumber.remove(otpNumber.length()-1);
      drawTextBox(otpNumber);
      delay(200);
    }
    else if (key == 13) {
      if (otpRequestScreen == PENGAMBILAN) {
        solenoidState1 = true;
        digitalWrite(SELENOID_1, LOW);
        solenoid1OffMillis = millis() + SOLENOID_ON_MS;
      }
      else if (otpRequestScreen == PENGEMBALIAN) {
        solenoidState2 = true;
        digitalWrite(SELENOID_2, LOW);
        solenoid2OffMillis = millis() + SOLENOID_ON_MS;
      }

      currentScreen = MENU;
      drawMenu();
      return;
    }
    else if (key == 14) {
      currentScreen = MENU;
      drawMenu();
      return;
    }
  }
}

// =============================================================
// SETUP
// =============================================================
void setup() {
  Serial.begin(115200);

  pinMode(BACKLIGHT, OUTPUT);
  digitalWrite(BACKLIGHT, HIGH);

  pinMode(SELENOID_1, OUTPUT);
  pinMode(SELENOID_2, OUTPUT);

  digitalWrite(SELENOID_1, HIGH);
  digitalWrite(SELENOID_2, HIGH);

  tft.init();
  tft.setRotation(3);
  tft.fillScreen(TFT_GREY);

  ts.begin();
  ts.setRotation(3);

  setupWifiManager();
  drawMenu();
}

// =============================================================
// LOOP
// =============================================================
void loop() {
  unsigned long now = millis();

  if (solenoidState1 && now >= solenoid1OffMillis) {
    solenoidState1 = false;
    digitalWrite(SELENOID_1, HIGH);
  }

  if (solenoidState2 && now >= solenoid2OffMillis) {
    solenoidState2 = false;
    digitalWrite(SELENOID_2, HIGH);
  }

  if (currentScreen == MENU) {
    if (!ts.touched()) return;

    TS_Point p = ts.getPoint();
    int x = map(p.x, 3800, 200, 0, tft.width());
    int y = map(p.y, 3800, 200, 0, tft.height());

    if (x>btnX && x<btnX+BTN_WIDTH && y>btnY1 && y<btnY1+BTN_HEIGHT) {
      currentScreen = PENGAMBILAN;
      delay(300);
    }
    else if (x>btnX && x<btnX+BTN_WIDTH && y>btnY2 && y<btnY2+BTN_HEIGHT) {
      currentScreen = PENGEMBALIAN;
      delay(300);
    }
  }
  else if (currentScreen == PENGAMBILAN) {
    handlePhoneNumberInput();
  }
  else if (currentScreen == PENGEMBALIAN) {
    handlePhoneNumberInput();
  }
  else if (currentScreen == INPUT_OTP) {
    handleOTPInput();
  }
}
