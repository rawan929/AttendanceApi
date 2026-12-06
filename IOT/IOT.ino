#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <SPI.h>
#include <MFRC522.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// ================= وضع الديباج (Serial Monitor) =================
// خليه false بعد ما تخلصي تيست عشان الـ Green LED على TX يشتغل
#define DEBUG_SERIAL false

// ================= تعريف الأطراف (أرقام GPIO المباشرة) =================
#define SS_PIN     15  // D8
#define RST_PIN    0   // D3
#define PIN_SDA    4   // D2
#define PIN_SCL    5   // D1
#define PIN_BTN    2   // D4 (Mute Button)
#define PIN_BUZZER 3   // RX
#define PIN_RED    16  // D0
#define PIN_GREEN  1   // TX
#define PIN_BLUE   10  // SD3

MFRC522 rfid(SS_PIN, RST_PIN);
LiquidCrystal_I2C lcd(0x27, 16, 2); // غيري 0x27 إلى 0x3F إذا لم تظهر كتابة

// ================= إعدادات الشبكة والـ API =================
const char* AP_SSID     = "AttendanceESP8266";
const char* AP_PASSWORD = "Attend123";
const char* PC_IP       = "192.168.4.100";
const uint16_t API_PORT = 5000;
const char* API_KEY     = "dev_341eb9a095b67f08b55adf12e7e6f4bb74c5c1ccf7384bef993640d94e81aebc";
const char* API_PATH    = "/api/device/scan";

bool isMuted = false;

// ================= أيقونات مخصصة للشاشة =================
byte iconCheck[8] = {0x0, 0x1, 0x3, 0x16, 0x1c, 0x8, 0x0, 0x0};
byte iconCross[8] = {0x0, 0x1b, 0xe, 0x4, 0xe, 0x1b, 0x0, 0x0};
byte iconCard[8]  = {0x1f, 0x11, 0x17, 0x11, 0x1f, 0x0, 0x0, 0x0};
byte iconWifi[8]  = {0x0, 0xe, 0x11, 0x4, 0xa, 0x0, 0x4, 0x0};
byte iconWarn[8]  = {0x0, 0x4, 0x4, 0xe, 0xe, 0x1f, 0x0, 0x4};

// ================= دوال التحكم في الألوان والصوت =================
void setRgb(bool r, bool g, bool b) {
  digitalWrite(PIN_RED, r);
  #if !DEBUG_SERIAL
    digitalWrite(PIN_GREEN, g);
  #endif
  digitalWrite(PIN_BLUE, b);
}

void smartTone(int freq, int duration) {
  if (isMuted) return;
  tone(PIN_BUZZER, freq);
  unsigned long start = millis();
  while (millis() - start < (unsigned long)duration) {
    if (digitalRead(PIN_BTN) == LOW) {
      noTone(PIN_BUZZER);
      isMuted = true;
      return;
    }
    delay(10);
  }
  noTone(PIN_BUZZER);
}

// استخراج قيمة أي حقل نصي من رد الـ JSON
String extractJsonValue(const String& json, const String& key) {
  String pattern = "\"" + key + "\":\"";
  int idx = json.indexOf(pattern);
  if (idx == -1) return "";
  int start = idx + pattern.length();
  int end = json.indexOf("\"", start);
  if (end == -1) return "";
  return json.substring(start, end);
}

// ================= واجهات الشاشة والحالات =================
void showIdleScreen() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.write(byte(2));
  lcd.print(" ATTENDANCE SYS");

  lcd.setCursor(0, 1);
  if (WiFi.softAPgetStationNum() > 0) {
    lcd.write(byte(3));
    lcd.print(" Tap Your Card ");
    setRgb(LOW, LOW, HIGH); // أزرق: جاهز ومتصل
  } else {
    lcd.write(byte(1));
    lcd.print(" No PC Link!   ");
    setRgb(HIGH, LOW, LOW); // أحمر: الجهاز غير متصل
  }
}

void showVerifyingScreen(const String& uid) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(" Checking Card..");
  lcd.setCursor(0, 1);
  lcd.print(" ID: " + uid);
  setRgb(HIGH, HIGH, HIGH); // أبيض أثناء الفحص
}

void showSuccessScreen(const String& studentName) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.write(byte(0));
  lcd.print(" WELCOME!");
  lcd.setCursor(0, 1);
  lcd.print(" " + studentName.substring(0, 15));

  setRgb(LOW, HIGH, LOW); // أخضر
  smartTone(2000, 140);
  delay(60);
  smartTone(2800, 220);
}

void showDuplicateScreen(const String& studentName) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.write(byte(4));
  lcd.print(" ALREADY HERE");
  lcd.setCursor(0, 1);
  lcd.print(" " + studentName.substring(0, 15));

  setRgb(LOW, HIGH, HIGH); // سماوي (Cyan)
  smartTone(1500, 120);
  delay(80);
  smartTone(1500, 120);
}

void showNoSessionScreen() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.write(byte(4));
  lcd.print(" NO SESSION!");
  lcd.setCursor(0, 1);
  lcd.print(" Ask Your Doctor");

  setRgb(HIGH, LOW, HIGH); // بنفسجي (Purple)
  smartTone(1000, 150);
  delay(60);
  smartTone(800, 150);
  delay(60);
  smartTone(600, 200);
}

void showUnknownCardScreen(const String& uid) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.write(byte(1));
  lcd.print(" UNKNOWN CARD");
  lcd.setCursor(0, 1);
  lcd.print(" ID: " + uid.substring(0, 11));

  setRgb(HIGH, HIGH, LOW); // أصفر (Yellow)
  smartTone(550, 200);
  delay(80);
  smartTone(400, 250);
}

void showErrorScreen(const String& title, const String& detail) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.write(byte(1));
  lcd.print(" " + title.substring(0, 14));
  lcd.setCursor(0, 1);
  lcd.print(" " + detail.substring(0, 15));

  setRgb(HIGH, LOW, LOW); // أحمر
  smartTone(300, 650);
}

// ================= الإعداد والتشغيل =================
void setup() {
  #if DEBUG_SERIAL
    Serial.begin(115200);
    delay(500);
    Serial.println("\n=== System Booting ===");
  #endif

  pinMode(PIN_BTN, INPUT_PULLUP);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_RED, OUTPUT);
  #if !DEBUG_SERIAL
    pinMode(PIN_GREEN, OUTPUT);
  #endif
  pinMode(PIN_BLUE, OUTPUT);

  Wire.begin(PIN_SDA, PIN_SCL);
  lcd.init();
  lcd.backlight();

  lcd.createChar(0, iconCheck);
  lcd.createChar(1, iconCross);
  lcd.createChar(2, iconCard);
  lcd.createChar(3, iconWifi);
  lcd.createChar(4, iconWarn);

  lcd.setCursor(1, 0);
  lcd.print("System Booting");
  lcd.setCursor(2, 1);
  lcd.print("Please Wait..");

  SPI.begin();
  rfid.PCD_Init();

  WiFi.mode(WIFI_AP);
  IPAddress apIP(192, 168, 4, 1);
  WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
  WiFi.softAP(AP_SSID, AP_PASSWORD);

  delay(800);
  showIdleScreen();
}

void loop() {
  // زر إيقاف البازر
  if (digitalRead(PIN_BTN) == LOW) {
    noTone(PIN_BUZZER);
    isMuted = true;
    delay(150);
  }

  // تحديث حالة الاتصال كل ثانيتين
  static unsigned long lastUiRefresh = 0;
  if (millis() - lastUiRefresh > 2000) {
    lastUiRefresh = millis();
    if (!rfid.PICC_IsNewCardPresent()) {
      showIdleScreen();
    }
  }

  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) {
    delay(30);
    return;
  }

  isMuted = false; // إعادة تفعيل الصوت مع كل كارت جديد

  String uid = "";
  for (byte i = 0; i < rfid.uid.size; i++) {
    if (rfid.uid.uidByte[i] < 0x10) uid += "0";
    uid += String(rfid.uid.uidByte[i], HEX);
  }
  uid.toUpperCase();

  #if DEBUG_SERIAL
    Serial.println("\n---------------------------");
    Serial.print("[RFID] UID: ");
    Serial.println(uid);
  #endif

  sendUID(uid);

  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();

  delay(1800);
  showIdleScreen();
}

void sendUID(const String& uid) {
  if (WiFi.softAPgetStationNum() == 0) {
    showErrorScreen("NO CONNECTION", "Connect PC WiFi");
    return;
  }

  showVerifyingScreen(uid);

  WiFiClient client;
  HTTPClient http;
  String url = String("http://") + PC_IP + ":" + String(API_PORT) + API_PATH;

  if (!http.begin(client, url)) {
    showErrorScreen("SYSTEM ERROR", "HTTP Init Fail");
    return;
  }

  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Api-Key", API_KEY);

  String body = "{\"uid\":\"" + uid + "\"}";
  int status = http.POST(body);
  String payload = http.getString();

  #if DEBUG_SERIAL
    Serial.print("[HTTP] Status: ");
    Serial.println(status);
    Serial.print("[HTTP] Payload: ");
    Serial.println(payload);
  #endif

  if (status == 200) {
    String result = extractJsonValue(payload, "result");
    result.toLowerCase();
    String studentName = extractJsonValue(payload, "studentName");
    if (studentName.length() == 0) studentName = "UID: " + uid;

    if (result.indexOf("unknown") != -1 || result.indexOf("not_found") != -1) {
      showUnknownCardScreen(uid);
    } else if (result.indexOf("no_session") != -1 || result.indexOf("no_open") != -1 || result.indexOf("closed") != -1) {
      showNoSessionScreen();
    } else if (result.indexOf("already") != -1 || result.indexOf("duplicate") != -1) {
      showDuplicateScreen(studentName);
    } else if (result.indexOf("blocked") != -1) {
      showErrorScreen("CARD BLOCKED", studentName);
    } else if (result.indexOf("not_enrolled") != -1) {
      showErrorScreen("NOT ENROLLED", studentName);
    } else {
      // تم تسجيل الحضور بنجاح
      showSuccessScreen(studentName);
    }
  } else if (status == 401) {
    showErrorScreen("BAD API KEY", "Check Device Key");
  } else if (status > 0) {
    showErrorScreen("ACCESS DENIED", "HTTP Code: " + String(status));
  } else {
    showErrorScreen("SERVER OFFLINE", "Check PC API");
  }

  http.end();
}