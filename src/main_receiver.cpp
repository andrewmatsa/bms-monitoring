/*
 * JK-BMS TFT Display Receiver для ESP32 S3
 * Отримує дані з JK-BMS через WiFi і відображає на TFT дисплеї ST7789 (240x280)
 * 
 * Підключення ESP32 S3:
 * TFT: CS=5, DC=12, RST=13, MOSI=4, SCLK=2, BL=14
 */

#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <SPI.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <FS.h>
#include <LittleFS.h>
#include <cmath>
#include "frontend_handler.h"
#include "config.h"

// Піни для TFT дисплею ST7789 (ESP32 S3)
#define TFT_CS    5
#define TFT_DC    12
#define TFT_RST   13
#define TFT_MOSI  4
#define TFT_SCLK  2
#define TFT_BL    14

#define TFT_WIDTH   240
#define TFT_HEIGHT  280

// Конфігурація Receiver
const char* AP_SSID = "ESP32-Receiver";
const char* MDNS_HOSTNAME = "esp_rec";

// ============================================

// Створюємо об'єкт TFT дисплею
Adafruit_ST7789 tft = Adafruit_ST7789(TFT_CS, TFT_DC, TFT_RST);

// Web сервер
WebServer server(WEB_SERVER_PORT);

// Налаштування WiFi (будуть зберігатися в Preferences)
#include <Preferences.h>
Preferences preferences;

// Значення за замовчуванням (використовуються тільки якщо немає збережених)
const char* defaultSSID = "";
const char* defaultPassword = "";
const char* defaultServerHost = "";

String ssid = "";
String password = "";
String serverHost = "";

// Структура для даних BMS
struct BMSData {
  float voltage = 0;
  float current = 0;
  float power = 0;
  uint8_t soc = 0;
  uint16_t cycles = 0;
  float powerTemp = 0;
  float boxTemp = 0;
  float batteryTemp = 0;
  uint8_t numCells = 0;
  float minCell = 0;
  float maxCell = 0;
  float delta = 0;
  bool charging = false;
  bool discharging = false;
  bool chargeEnabled = false;
  bool dischargeEnabled = false;
  bool valid = false;
};

BMSData bmsData;

// Змінні для відстеження оновлення
unsigned long lastUpdate = 0;
unsigned long lastWiFiCheck = 0;
unsigned long lastSuccessfulConnection = 0; // Час останнього успішного підключення до BMS
int connectionFailures = 0;
bool isClientConnected = false; // Чи receiver підключений до transmitter
bool isBMSDataValid = false; // Чи є валідні дані від BMS
const unsigned long UPDATE_INTERVAL = 5000; // Оновлення кожні 5 секунд (зменшено для зниження нагріву)
const unsigned long WIFI_CHECK_INTERVAL = 10000; // Перевірка WiFi кожні 10 секунд (збільшено для зниження нагріву)

void displayNoData();
void displayBMSData();
void displaySetupSteps();
bool fetchBMSData();

void setup() {
  // Ініціалізація Serial для відладки
  Serial.begin(115200);
  delay(2000);
  
  // НАЙПЕРШ створюємо AP - щоб він був доступний одразу (як у transmitter)
  WiFi.mode(WIFI_AP);
  delay(100);
  
  // Створюємо AP з явними параметрами для кращої сумісності
  bool apResult = WiFi.softAP(AP_SSID, AP_PASSWORD, AP_CHANNEL, 0, AP_MAX_CONNECTIONS);
  delay(500);
  
  if (apResult) {
    // AP started
  } else {
    // Failed to start AP
  }
  
  // СПОЧАТКУ ініціалізуємо дисплей, щоб він завжди працював
  
  // Ініціалізація TFT дисплею для ESP32 S3
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, LOW);  // Спочатку вимкнений
  delay(50);
  
  pinMode(TFT_RST, OUTPUT);
  digitalWrite(TFT_RST, LOW);
  delay(20);
  digitalWrite(TFT_RST, HIGH);
  delay(50);
  
  // Ініціалізація SPI з явним вказанням пінів для ESP32 S3
  SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  delay(100);
  
  // Ініціалізація TFT дисплею ST7789 240x280
  tft.init(TFT_WIDTH, TFT_HEIGHT);
  delay(200);
  
  // Встановлення орієнтації
  // 0 = нормальна, 1 = 90°, 2 = 180° (перевернута), 3 = 270°
  tft.setRotation(2); // Перевернута на 180°
  tft.fillScreen(ST77XX_BLACK);
  delay(50);
  
  // Тестовий екран - перевірка роботи дисплею
  tft.fillScreen(ST77XX_BLUE);
  delay(200);
  tft.fillScreen(ST77XX_BLACK);
  delay(100);
  
  // Вмикаємо backlight
  digitalWrite(TFT_BL, HIGH);
  delay(100);
  
  tft.setTextColor(ST77XX_WHITE);
  tft.setTextWrap(false);
  
  // Показуємо setup сторінку одразу
  displaySetupSteps();
  
  // Завантажуємо налаштування з Preferences
  preferences.begin("wifi", true);
  ssid = preferences.getString("ssid", defaultSSID);
  password = preferences.getString("password", defaultPassword);
  serverHost = preferences.getString("serverHost", defaultServerHost);
  preferences.end();
  
  // Перевіряємо чи є налаштування WiFi
  bool wifiConfigured = (ssid.length() > 0);
  
  // НАЛАШТУВАННЯ ВЕБ-СЕРВЕРА (ПЕРЕД підключенням до WiFi)
  // Головна сторінка - мобільний інтерфейс
  server.on("/", []() {
    bool isAPMode = (WiFi.getMode() == WIFI_AP || (WiFi.getMode() == WIFI_AP_STA && WiFi.status() != WL_CONNECTED));
    String ipAddress = isAPMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
    
    preferences.begin("wifi", true);
    String currentSSID = preferences.getString("ssid", "");
    String currentPassword = preferences.getString("password", "");
    String currentServerHost = preferences.getString("serverHost", "");
    preferences.end();
    
    bool isWiFiConnected = (WiFi.status() == WL_CONNECTED);
    
    String extraInfo = "";
    if (isWiFiConnected) {
      extraInfo += "<p><strong>WiFi IP:</strong> " + WiFi.localIP().toString() + "</p>";
      extraInfo += "<p><strong>mDNS:</strong> <a href='http://" + String(MDNS_HOSTNAME) + ".local'>" + String(MDNS_HOSTNAME) + ".local</a></p>";
    }
    if (isAPMode || WiFi.getMode() == WIFI_AP_STA) {
      extraInfo += "<p><strong>AP IP:</strong> " + WiFi.softAPIP().toString() + "</p>";
    }
    
    String statusInfo = "<div class='data-row'><span class='data-label'>Device:</span><span class='data-value'>JK-BMS Receiver</span></div>";
    statusInfo += "<div class='data-row'><span class='data-label'>IP Address:</span><span class='data-value'>" + ipAddress + "</span></div>";
    if (isWiFiConnected) {
      statusInfo += "<div class='data-row'><span class='data-label'>WiFi Status:</span><span class='data-value' style='color:#28a745;'>Connected</span></div>";
      statusInfo += "<div class='data-row'><span class='data-label'>WiFi IP:</span><span class='data-value'>" + WiFi.localIP().toString() + "</span></div>";
      statusInfo += "<div class='data-row'><span class='data-label'>RSSI:</span><span class='data-value'>" + String(WiFi.RSSI()) + " dBm</span></div>";
      statusInfo += "<div class='data-row'><span class='data-label'>mDNS:</span><span class='data-value'>" + String(MDNS_HOSTNAME) + ".local</span></div>";
    } else {
      statusInfo += "<div class='data-row'><span class='data-label'>WiFi Status:</span><span class='data-value' style='color:#dc3545;'>Disconnected</span></div>";
    }
    if (isAPMode || WiFi.getMode() == WIFI_AP_STA) {
      statusInfo += "<div class='data-row'><span class='data-label'>AP IP:</span><span class='data-value'>" + WiFi.softAPIP().toString() + "</span></div>";
      statusInfo += "<div class='data-row'><span class='data-label'>AP SSID:</span><span class='data-value'>" + String(AP_SSID) + "</span></div>";
    }
    if (currentServerHost.length() > 0) {
      statusInfo += "<div class='data-row'><span class='data-label'>Transmitter:</span><span class='data-value'>" + currentServerHost + "</span></div>";
    }
    statusInfo += "<div class='data-row'><span class='data-label'>BMS Data:</span><span class='data-value' style='color:" + String(bmsData.valid ? "#28a745" : "#dc3545") + ";'>" + String(bmsData.valid ? "Valid" : "Invalid") + "</span></div>";
    
    String html = buildMobileHTML(
      "JK-BMS Receiver",
      ipAddress,
      currentSSID,
      currentPassword,
      currentServerHost,
      extraInfo,
      "No client information available.",
      statusInfo,
      false // isTransmitter = false для receiver
    );
    
    if (html.length() == 0) {
      server.send(500, "text/plain", "Error: HTML template is empty");
      return;
    }
    
    server.send(200, "text/html", html);
  });
  
  // Статична змінна для відстеження успішного збереження (не використовується, але залишено для сумісності)
  static unsigned long lastSettingsSave = 0;
  
  // GET endpoint для форми налаштувань - просто перенаправляємо на головну
  // (форма відправляється через AJAX, тому GET не повинен викликатися після POST)
  server.on("/settings", HTTP_GET, []() {
    server.sendHeader("Location", "/", true);
    server.send(302, "text/plain", "");
  });
  
  // POST endpoint для збереження налаштувань
  server.on("/settings", HTTP_POST, []() {
    if (server.hasArg("ssid")) {
      String newSSID = server.arg("ssid");
      String newPassword = "";
      String newServerHost = "";
      
      // Отримуємо пароль (якщо поле передано)
      if (server.hasArg("password")) {
        newPassword = server.arg("password");
      }
      
      // Отримуємо serverHost (якщо поле передано)
      if (server.hasArg("serverHost")) {
        newServerHost = server.arg("serverHost");
      }
      
      preferences.begin("wifi", false);
      preferences.putString("ssid", newSSID);
      // Завжди зберігаємо пароль (навіть якщо порожній, щоб очистити старе значення)
      if (newPassword.length() > 0) {
        preferences.putString("password", newPassword);
      } else {
        // Якщо пароль порожній, видаляємо старе значення
        preferences.remove("password");
      }
      // Завжди зберігаємо serverHost (навіть якщо порожній, щоб очистити старе значення)
      preferences.putString("serverHost", newServerHost);
      preferences.end();
      
      lastSettingsSave = millis();
      
      server.sendHeader("Content-Type", "application/json");
      server.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
      server.send(200, "application/json", "{\"success\":true,\"message\":\"Settings saved\"}");
      
      delay(2000);
      ESP.restart();
    } else {
      server.send(400, "text/plain", "Missing SSID");
    }
  });
  
  // Endpoint для отримання даних BMS в JSON форматі
  server.on("/api/data", []() {
    fetchBMSData(); // Оновлюємо дані перед відправкою
    String json = "{";
    json += "\"voltage\":" + String(bmsData.voltage, 2) + ",";
    json += "\"current\":" + String(bmsData.current, 2) + ",";
    json += "\"power\":" + String(bmsData.power, 2) + ",";
    json += "\"soc\":" + String(bmsData.soc) + ",";
    json += "\"cycles\":" + String(bmsData.cycles) + ",";
    json += "\"powerTemp\":" + String(bmsData.powerTemp, 1) + ",";
    json += "\"boxTemp\":" + String(bmsData.boxTemp, 1) + ",";
    json += "\"batteryTemp\":" + String(bmsData.batteryTemp, 1) + ",";
    json += "\"numCells\":" + String(bmsData.numCells) + ",";
    json += "\"minCell\":" + String(bmsData.minCell, 3) + ",";
    json += "\"maxCell\":" + String(bmsData.maxCell, 3) + ",";
    json += "\"delta\":" + String(bmsData.delta, 3) + ",";
    json += "\"charging\":" + String(bmsData.charging ? "true" : "false") + ",";
    json += "\"discharging\":" + String(bmsData.discharging ? "true" : "false") + ",";
    json += "\"chargeEnabled\":" + String(bmsData.chargeEnabled ? "true" : "false") + ",";
    json += "\"dischargeEnabled\":" + String(bmsData.dischargeEnabled ? "true" : "false") + ",";
    json += "\"valid\":" + String(bmsData.valid ? "true" : "false");
    json += "}";
    server.send(200, "application/json", json);
  });
  
  // Endpoint для отримання статусу (для вкладки Info)
  server.on("/api/status", []() {
    bool isAPMode = (WiFi.getMode() == WIFI_AP || (WiFi.getMode() == WIFI_AP_STA && WiFi.status() != WL_CONNECTED));
    String ipAddress = isAPMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
    bool isWiFiConnected = (WiFi.status() == WL_CONNECTED);
    
    preferences.begin("wifi", true);
    String currentServerHost = preferences.getString("serverHost", "");
    preferences.end();
    
    String json = "{";
    json += "\"wifiConnected\":" + String(isWiFiConnected ? "true" : "false") + ",";
    json += "\"wifiIP\":\"" + (isWiFiConnected ? WiFi.localIP().toString() : "") + "\",";
    json += "\"rssi\":" + String(isWiFiConnected ? WiFi.RSSI() : 0) + ",";
    json += "\"apIP\":\"" + ipAddress + "\",";
    if (isWiFiConnected) {
      json += "\"mdns\":\"" + String(MDNS_HOSTNAME) + ".local\",";
    }
    if (currentServerHost.length() > 0) {
      json += "\"transmitter\":\"" + currentServerHost + "\",";
    }
    json += "\"bmsValid\":" + String(bmsData.valid ? "true" : "false") + ",";
    json += "\"clientsCount\":0";
    json += "}";
    server.send(200, "application/json", json);
  });
  
  // Endpoint для отримання інформації про клієнтів (для receiver завжди порожній)
  server.on("/api/clients", []() {
    String json = "{\"clients\":[]}";
    server.send(200, "application/json", json);
  });
  
  // Обробники для статичних файлів з frontend/ (з fallback)
  server.on("/frontend/mobile.css", []() {
    serveStaticFile(server, "/frontend/mobile.css");
  });
  
  server.on("/frontend/mobile.js", []() {
    serveStaticFile(server, "/frontend/mobile.js");
  });
  
  // Ініціалізація LittleFS
  if (LittleFS.begin()) {
    // LittleFS mounted
  } else {
    // LittleFS mount failed - using fallback
  }
  
  // Запускаємо веб-сервер ЗАВЖДИ (працює в AP режимі)
  server.begin();
  if (!wifiConfigured) {
    // Показуємо повідомлення на дисплеї
    tft.fillScreen(ST77XX_BLACK);
    tft.setTextColor(ST77XX_YELLOW);
    tft.setTextSize(2);
    tft.setCursor(20, 10);
    tft.print("AP Mode");
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_WHITE);
    tft.setCursor(10, 50);
    tft.print("WiFi: ");
    tft.print(AP_SSID);
    tft.setCursor(10, 70);
    tft.print("Password: ");
    tft.print(AP_PASSWORD);
    tft.setCursor(10, 90);
    tft.print("IP: ");
    tft.setTextColor(ST77XX_GREEN);
    tft.print(WiFi.softAPIP().toString());
    tft.setTextColor(ST77XX_WHITE);
    tft.setCursor(10, 120);
    tft.print("Configure WiFi");
    tft.setCursor(10, 140);
    tft.print("via browser");
  }
  
  // Підключення до WiFi (тільки якщо налаштовано)
  if (wifiConfigured) {
    // Переходимо в комбінований режим AP+STA (AP залишається активним)
    WiFi.mode(WIFI_AP_STA);
    // Переконаємося, що AP все ще активний з тими ж параметрами
    WiFi.softAP(AP_SSID, AP_PASSWORD, AP_CHANNEL, 0, AP_MAX_CONNECTIONS);
    delay(500);
    
    WiFi.setSleep(true); // УВІМКНУТИ Power Save для зниження нагріву (WiFi_POWER_SAVE)
    WiFi.disconnect(); // Відключаємося перед підключенням
    delay(1000); // Чекаємо 1 секунду після відключення
  
    // Обробник подій WiFi для відстеження помилок
    WiFi.onEvent([](WiFiEvent_t event) {
      if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
        Serial.println();
        Serial.println("[RECEIVER] WiFi disconnected - will retry...");
      }
    });
  
    WiFi.begin(ssid.c_str(), password.c_str());
  
    int attempts = 0;
    const int MAX_ATTEMPTS = 20; // 10 секунд між спробами, максимум 20 спроб = 200 секунд
    unsigned long lastRetryTime = 0;
    const unsigned long RETRY_INTERVAL = 10000; // 10 секунд між спробами перезапуску
    bool firstAttempt = true;
  
    while (WiFi.status() != WL_CONNECTED && attempts < MAX_ATTEMPTS) {
      delay(500);
      
      wl_status_t status = WiFi.status();
      
      // Показуємо прогрес тільки кожні 2 секунди
      if (attempts % 4 == 0) {
        Serial.print(".");
      }
      
      // Якщо помилка автентифікації, перезапускаємо підключення з великою затримкою
      if (status == WL_CONNECT_FAILED || status == WL_DISCONNECTED) {
        unsigned long currentTime = millis();
        
        // Для першої спроби чекаємо менше
        unsigned long waitTime = firstAttempt ? 5000 : RETRY_INTERVAL;
        
        if (firstAttempt || (currentTime - lastRetryTime >= waitTime)) {
          lastRetryTime = currentTime;
          firstAttempt = false;
          
          Serial.println();
          Serial.print("[RECEIVER] Connection failed (status: ");
          Serial.print(status);
          Serial.print("), waiting ");
          Serial.print(waitTime / 1000);
          Serial.println(" seconds before retry...");
          
          // Відключаємося і чекаємо
          WiFi.disconnect();
          delay(100); // Коротка пауза після disconnect
          
          // Чекаємо перед новою спробою
          for (int i = waitTime / 1000; i > 0; i--) {
            Serial.print("[RECEIVER] Waiting ");
            Serial.print(i);
            Serial.println(" seconds...");
            delay(1000);
          }
          
          Serial.println("[RECEIVER] Retrying connection...");
          Serial.print("[RECEIVER] SSID: ");
          Serial.println(ssid);
          Serial.print("[RECEIVER] MAC: ");
          Serial.println(WiFi.macAddress());
          Serial.print("[RECEIVER] Retrying with SSID: '");
          Serial.print(ssid);
          Serial.print("', Password length: ");
          Serial.println(password.length());
          
          WiFi.begin(ssid.c_str(), password.c_str());
          delay(1000); // Чекаємо після begin
        }
      }
      
      attempts++;
    }
  
    Serial.println();
  
    // Перевіряємо результат підключення
    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("[RECEIVER] WiFi connected!");
      Serial.print("[RECEIVER] IP address: ");
      Serial.println(WiFi.localIP());
      
      // Ініціалізація mDNS
      if (MDNS.begin(MDNS_HOSTNAME)) {
        Serial.print("[RECEIVER] mDNS started! Access at: http://");
        Serial.print(MDNS_HOSTNAME);
        Serial.println(".local");
        MDNS.addService("http", "tcp", 80);
      } else {
        Serial.println("[RECEIVER] Error starting mDNS");
      }
      
      // Показуємо кроки налаштування
      displaySetupSteps();
      
      // Показуємо цю інформацію 10 секунд
      delay(10000);
    } else {
      // Підключення не вдалося - показуємо помилку
      wl_status_t finalStatus = WiFi.status();
      Serial.println("[RECEIVER] WiFi connection FAILED!");
      Serial.print("[RECEIVER] Final status: ");
      Serial.println(finalStatus);
      
      // Детальна інформація про помилку
      String errorMsg = "";
      switch (finalStatus) {
        case WL_NO_SSID_AVAIL:
          errorMsg = "SSID not found";
          Serial.println("[RECEIVER] Error: SSID not found - check network name");
          break;
        case WL_CONNECT_FAILED:
          errorMsg = "Wrong password";
          Serial.println("[RECEIVER] Error: Connection failed - check password");
          break;
        case WL_DISCONNECTED:
          errorMsg = "Disconnected";
          Serial.println("[RECEIVER] Error: Disconnected from network");
          break;
        case WL_CONNECTION_LOST:
          errorMsg = "Connection lost";
          Serial.println("[RECEIVER] Error: Connection lost");
          break;
        default:
          errorMsg = "Can't connect";
          Serial.print("[RECEIVER] Error: Unknown error (status code: ");
          Serial.print(finalStatus);
          Serial.println(")");
          break;
      }
      
      Serial.println("[RECEIVER] Troubleshooting:");
      Serial.println("[RECEIVER] 1. Check SSID and password");
      Serial.println("[RECEIVER] 2. Ensure network is 2.4 GHz (ESP32 S3 doesn't support 5 GHz)");
      Serial.println("[RECEIVER] 3. Check router settings (WPA2 recommended)");
      Serial.println("[RECEIVER] 4. Try moving closer to router");
      
      // Показуємо помилку на дисплеї
      tft.fillScreen(ST77XX_BLACK);
      tft.setTextColor(ST77XX_RED);
      tft.setTextSize(2);
      tft.setCursor(20, 10);
      tft.print("WiFi ERROR");
      
      tft.setTextSize(1);
      tft.setTextColor(ST77XX_YELLOW);
      tft.setCursor(10, 50);
      tft.print("Status: ");
      tft.print(errorMsg);
      
      tft.setTextColor(ST77XX_WHITE);
      tft.setCursor(10, 80);
      tft.print("SSID: ");
      tft.setTextColor(ST77XX_CYAN);
      tft.print(ssid);
      
      tft.setTextColor(ST77XX_WHITE);
      tft.setCursor(10, 110);
      tft.print("Check:");
      tft.setCursor(10, 130);
      tft.print("1. 2.4 GHz network");
      tft.setCursor(10, 150);
      tft.print("2. Correct password");
      tft.setCursor(10, 170);
      tft.print("3. Router distance");
      
      tft.setTextColor(ST77XX_GREEN);
      tft.setCursor(10, 200);
      tft.print("AP Mode available:");
      tft.setCursor(10, 220);
      tft.print(AP_SSID);
      
      // Чекаємо 10 секунд перед продовженням
      delay(10000);
      
      // AP вже створений на початку, просто переконаємося що він активний
      if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[RECEIVER] WiFi connection failed, but AP is available for configuration");
        // Переконаємося, що AP активний
        if (WiFi.getMode() != WIFI_AP && WiFi.getMode() != WIFI_AP_STA) {
          WiFi.mode(WIFI_AP_STA);
          WiFi.softAP(AP_SSID, AP_PASSWORD, AP_CHANNEL, 0, AP_MAX_CONNECTIONS);
        }
        Serial.print("[RECEIVER] AP IP: ");
        Serial.println(WiFi.softAPIP());
        
        // Оновлюємо дисплей
        tft.fillScreen(ST77XX_BLACK);
        tft.setTextColor(ST77XX_YELLOW);
        tft.setTextSize(2);
        tft.setCursor(20, 10);
        tft.print("AP Mode");
        
        tft.setTextSize(1);
        tft.setTextColor(ST77XX_WHITE);
        tft.setCursor(10, 50);
        tft.print("WiFi: ");
        tft.print(AP_SSID);
        tft.setCursor(10, 70);
        tft.print("Password: ");
        tft.print(AP_PASSWORD);
        tft.setCursor(10, 90);
        tft.print("IP: ");
        tft.setTextColor(ST77XX_GREEN);
        tft.print(WiFi.softAPIP().toString());
        
        tft.setTextColor(ST77XX_WHITE);
        tft.setCursor(10, 120);
        tft.print("Configure WiFi");
        tft.setCursor(10, 140);
        tft.print("via browser");
        
        delay(5000);
      }
    }
  }
} // Кінець setup()

// Функція для отримання даних через WiFi
bool fetchBMSData() {
  wl_status_t wifiStatus = WiFi.status();
  if (wifiStatus != WL_CONNECTED) {
    if (millis() - lastWiFiCheck >= WIFI_CHECK_INTERVAL) {
      lastWiFiCheck = millis();
      WiFi.disconnect();
      WiFi.begin(ssid.c_str(), password.c_str());
    }
    return false;
  }
  
  String host = serverHost.length() > 0 ? serverHost : "esp_trans.local";
  
  // Перевіряємо підключення через /status endpoint
  HTTPClient httpStatus;
  String statusUrl = "http://" + host + "/status";
  
  httpStatus.begin(statusUrl);
  httpStatus.setTimeout(5000);
  httpStatus.setReuse(false);
  httpStatus.addHeader("Connection", "close");
  
  int statusCode = httpStatus.GET();
  
  if (statusCode == 200) {
    String statusPayload = httpStatus.getString();
    httpStatus.end();
    
    JsonDocument statusDoc;
    DeserializationError statusError = deserializeJson(statusDoc, statusPayload);
    if (!statusError) {
      isBMSDataValid = statusDoc["bms_data_valid"] | false;
      isClientConnected = true;
    } else {
      httpStatus.end();
    }
  } else {
    httpStatus.end();
    if (statusCode == -3) {
    }
  }
  
  // Отримуємо дані BMS
  HTTPClient http;
  String url = "http://" + host + "/data";
  
  http.begin(url);
  http.setTimeout(10000);
  http.setReuse(false);
  http.addHeader("Connection", "close");
  http.addHeader("Cache-Control", "no-cache");
  
  int httpCode = http.GET();
  
  // Retry при помилках підключення
  if (httpCode == -11 || httpCode == -1 || httpCode == -3) {
    http.end();
    delay(1000);
    
    http.begin(url);
    http.setTimeout(10000);
    http.setReuse(false);
    http.addHeader("Connection", "close");
    httpCode = http.GET();
  }
  
  if (httpCode == 200) {
    String payload = http.getString();
    http.end();
    
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, payload);
    
    if (!error) {
      bmsData.voltage = doc["voltage"] | 0.0;
      bmsData.current = doc["current"] | 0.0;
      bmsData.power = doc["power"] | 0.0;
      bmsData.soc = doc["soc"] | 0;
      bmsData.cycles = doc["cycles"] | 0;
      bmsData.powerTemp = doc["powerTemp"] | 0.0;
      bmsData.boxTemp = doc["boxTemp"] | 0.0;
      bmsData.batteryTemp = doc["batteryTemp"] | 0.0;
      bmsData.numCells = doc["numCells"] | 0;
      bmsData.minCell = doc["minCell"] | 0.0;
      bmsData.maxCell = doc["maxCell"] | 0.0;
      bmsData.delta = doc["delta"] | 0.0;
      bmsData.charging = doc["charging"] | false;
      bmsData.discharging = doc["discharging"] | false;
      bmsData.chargeEnabled = doc["chargeEnabled"] | false;
      bmsData.dischargeEnabled = doc["dischargeEnabled"] | false;
      bmsData.valid = doc["valid"] | true;
      
      isClientConnected = true;
      isBMSDataValid = bmsData.valid;
      lastSuccessfulConnection = millis();
      connectionFailures = 0;
      
      return true;
    } else {
      http.end();
      if (!isClientConnected) {
        isBMSDataValid = false;
        bmsData.valid = false;
      }
      return false;
    }
  } else {
    http.end();
    connectionFailures++;
    
    if (statusCode != 200) {
      isClientConnected = false;
      isBMSDataValid = false;
    }
  }
  
  bmsData.valid = false;
  return false;
}

void loop() {
  // ВАЖЛИВО: Обробляємо запити веб-сервера ЗАВЖДИ (працює в AP або Station режимі)
  // mDNS оновлюється автоматично, не потрібно викликати MDNS.update()
  server.handleClient();
  
  // Затримка для зниження навантаження на CPU та нагріву
  delay(50);
  
  wl_status_t wifiStatus = WiFi.status();
  
  if (wifiStatus != WL_CONNECTED) {
    static unsigned long lastReconnectAttempt = 0;
    if (millis() - lastReconnectAttempt >= 10000) {
      lastReconnectAttempt = millis();
      WiFi.disconnect();
      delay(100);
      // Використовуємо WIFI_AP_STA режим (AP завжди доступний)
      WiFi.mode(WIFI_AP_STA);
      // Переконаємося, що AP все ще активний
      WiFi.softAP(AP_SSID, AP_PASSWORD, AP_CHANNEL, 0, AP_MAX_CONNECTIONS);
      if (ssid.length() > 0) {
        WiFi.begin(ssid.c_str(), password.c_str());
      }
    }
    
    // Показуємо кроки налаштування, якщо WiFi не підключений (рідше для зниження нагріву)
    static unsigned long lastDisplay = 0;
    if (millis() - lastDisplay >= 5000) { // Оновлюємо дисплей кожні 5 секунд замість 2
      lastDisplay = millis();
      displaySetupSteps();
    }
    delay(500); // Збільшена затримка для зниження нагріву
    return;
  }
  
  if (millis() - lastUpdate >= UPDATE_INTERVAL) {
    lastUpdate = millis();
    
    // Якщо WiFi підключений, спробуємо отримати дані (навіть якщо serverHost не налаштовано)
    if (WiFi.status() == WL_CONNECTED) {
      // Викликаємо fetchBMSData() щоб оновити статус підключення
      fetchBMSData();
    }
    
    // Перевіряємо чи всі кроки виконані
    bool allStepsDone = (WiFi.status() == WL_CONNECTED) && 
                        (serverHost.length() > 0) && 
                        isClientConnected && 
                        isBMSDataValid;
    
    if (allStepsDone) {
      // Всі кроки виконані - показуємо дані BMS
      displayBMSData();
    } else {
      // Показуємо кроки налаштування
      displaySetupSteps();
    }
  }
  
    delay(200); // Затримка в основному циклі для зниження нагріву
}

void displaySetupSteps() {
  tft.fillScreen(ST77XX_BLACK);
  
  // Заголовок (відцентрований)
  tft.setTextColor(ST77XX_CYAN);
  tft.setTextSize(2);
  String titleText = "Setup Steps";
  int titleWidth = titleText.length() * 6 * 2;
  int titleX = (TFT_WIDTH - titleWidth) / 2;
  if (titleX < 0) titleX = 0;
  tft.setCursor(titleX, 5);
  tft.print(titleText);
  
  tft.setTextSize(1); // Шрифт для кроків
  int yPos = 35;
  int lineHeight = 50;
  
  // Крок 1: WiFi Connect
  bool wifiConnected = (WiFi.status() == WL_CONNECTED);
  String step1Text = "1. WiFi Connect";
  
  // OK/FAIL зліва
  tft.setTextColor(wifiConnected ? ST77XX_GREEN : ST77XX_RED);
  tft.setCursor(5, yPos);
  tft.print(wifiConnected ? "OK" : "FAIL");
  // Текст кроку справа від OK/FAIL
  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(45, yPos);
  tft.print(step1Text);
  if (wifiConnected) {
    tft.setTextColor(ST77XX_GREEN);
    String ipText = "IP: " + WiFi.localIP().toString();
    tft.setCursor(45, yPos + 12);
    tft.print(ipText);
  }
  
  // Крок 2: Set IP Address of server
  yPos += lineHeight;
  bool ipConfigured = (serverHost.length() > 0);
  String step2Text = "2. Set IP Address of server";
  
  // OK/FAIL зліва
  tft.setTextColor(ipConfigured ? ST77XX_GREEN : ST77XX_RED);
  tft.setCursor(5, yPos);
  tft.print(ipConfigured ? "OK" : "FAIL");
  // Текст кроку справа від OK/FAIL
  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(45, yPos);
  tft.print(step2Text);
  if (!ipConfigured) {
    tft.setTextColor(ST77XX_YELLOW);
    String urlText = "Open: http://";
    if (WiFi.status() == WL_CONNECTED) {
      urlText += WiFi.localIP().toString();
    } else {
      urlText += "192.168.4.1";
    }
    tft.setCursor(45, yPos + 12);
    tft.print(urlText);
    tft.setTextColor(ST77XX_CYAN);
    tft.setCursor(45, yPos + 24);
    tft.print("/settings");
  } else {
    tft.setTextColor(ST77XX_GREEN);
    tft.setCursor(45, yPos + 12);
    tft.print("Configured");
  }
  
  // Крок 3: Connect to BMS
  yPos += lineHeight;
  bool serverConnected = isClientConnected && isBMSDataValid;
  String step3Text = "3. Connect to BMS";
  
  // OK/FAIL зліва
  tft.setTextColor(serverConnected ? ST77XX_GREEN : ST77XX_RED);
  tft.setCursor(5, yPos);
  tft.print(serverConnected ? "OK" : "FAIL");
  // Текст кроку справа від OK/FAIL
  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(45, yPos);
  tft.print(step3Text);
  if (!serverConnected && serverHost.length() > 0) {
    tft.setTextColor(ST77XX_YELLOW);
    tft.setCursor(45, yPos + 12);
    if (!isClientConnected) {
      tft.print("No connection");
    } else if (!isBMSDataValid) {
      tft.print("No BMS data");
    } else {
      tft.print("Connecting...");
    }
  } else if (!serverConnected) {
    tft.setTextColor(ST77XX_RED);
    tft.setCursor(45, yPos + 12);
    tft.print("Not configured");
  }
  
  // Додаткова інформація внизу
  if (WiFi.status() == WL_CONNECTED) {
    tft.setTextColor(ST77XX_WHITE);
    String rssiText = "RSSI: " + String(WiFi.RSSI()) + " dBm";
    int rssiWidth = rssiText.length() * 6;
    int rssiX = (TFT_WIDTH - rssiWidth) / 2;
    if (rssiX < 0) rssiX = 0;
    tft.setCursor(rssiX, 260);
    tft.print(rssiText);
  } else {
    tft.setTextColor(ST77XX_YELLOW);
    String configText = "Config: http://192.168.4.1";
    int configWidth = configText.length() * 6;
    int configX = (TFT_WIDTH - configWidth) / 2;
    if (configX < 0) configX = 0;
    tft.setCursor(configX, 260);
    tft.print(configText);
  }
  
  // Показуємо підказку, якщо IP не налаштовано
  if (!ipConfigured && WiFi.status() == WL_CONNECTED) {
    tft.setTextColor(ST77XX_CYAN);
    String tipText = "Tip: Add Transmitter IP";
    int tipWidth = tipText.length() * 6;
    int tipX = (TFT_WIDTH - tipWidth) / 2;
    if (tipX < 0) tipX = 0;
    tft.setCursor(tipX, 245);
    tft.print(tipText);
  }
}

void displayNoData() {
  tft.fillScreen(ST77XX_BLACK);
  
  // Статус підключення до сервера
  tft.setTextSize(1);
  wl_status_t wifiStatus = WiFi.status();
  
  // WiFi статус
  if (wifiStatus == WL_CONNECTED) {
    tft.setTextColor(ST77XX_GREEN);
    tft.setCursor(10, 10);
    tft.print("WiFi: CONNECTED");
  } else {
    tft.setTextColor(ST77XX_RED);
    tft.setCursor(10, 10);
    tft.print("WiFi: DISCONNECTED");
  }
  
  // Статус підключення до сервера (transmitter)
  if (isClientConnected) {
    tft.setTextColor(ST77XX_GREEN);
    tft.setCursor(10, 30);
    tft.print("Server: CONNECTED");
  } else {
    tft.setTextColor(ST77XX_RED);
    tft.setCursor(10, 30);
    tft.print("Server: DISCONNECTED");
  }
  
  // Статус BMS (чи надходять дані)
  if (isClientConnected) {
    if (isBMSDataValid) {
      tft.setTextColor(ST77XX_YELLOW);
      tft.setCursor(10, 50);
      tft.print("BMS: Data available");
    } else {
      tft.setTextColor(ST77XX_RED);
      tft.setCursor(10, 50);
      tft.print("BMS: NO DATA");
    }
  }
  
  // Повідомлення про відсутність даних
  tft.setTextColor(ST77XX_RED);
  tft.setTextSize(2);
  tft.setCursor(70, 100);
  tft.print("NO DATA");
  
  tft.setTextSize(1);
  if (isClientConnected && !isBMSDataValid) {
    tft.setTextColor(ST77XX_RED);
    tft.setCursor(30, 140);
    tft.print("No data received");
    tft.setCursor(40, 160);
    tft.print("BMS is OFF");
  } else {
    tft.setTextColor(ST77XX_YELLOW);
    tft.setCursor(50, 140);
    tft.print("Waiting for data...");
  }
}

void displayBMSData() {
  static unsigned long lastPageSwitch = 0;
  static int currentPage = 0;
  const unsigned long PAGE_SWITCH_INTERVAL = 10000; // 10 секунд на сторінку (збільшено для зниження нагріву)
  
  // Автоматичне перемикання сторінок кожні 5 секунд
  if (millis() - lastPageSwitch >= PAGE_SWITCH_INTERVAL) {
    lastPageSwitch = millis();
    currentPage = (currentPage + 1) % 2; // Перемикаємо між 0 і 1
  }
  
  tft.fillScreen(ST77XX_BLACK);
  
  if (currentPage == 0) {
    // СТОРІНКА 1: Основні дані
    tft.setTextSize(2);
    tft.setTextColor(ST77XX_CYAN);
    // Центруємо заголовок
    int16_t x1, y1;
    uint16_t w, h;
    tft.getTextBounds("BMS DATA", 0, 0, &x1, &y1, &w, &h);
    tft.setCursor((TFT_WIDTH - w) / 2, 5);
    tft.print("BMS DATA");
    
    int yPos = 40;
    int lineHeight = 55;
    
    // Voltage
    tft.setTextColor(ST77XX_GREEN);
    tft.setTextSize(2);
    tft.getTextBounds("Voltage:", 0, 0, &x1, &y1, &w, &h);
    tft.setCursor((TFT_WIDTH - w) / 2, yPos);
    tft.print("Voltage:");
    tft.setTextColor(ST77XX_YELLOW);
    char voltStr[20];
    sprintf(voltStr, "%.2f V", bmsData.voltage);
    tft.setTextSize(4);
    tft.getTextBounds(voltStr, 0, 0, &x1, &y1, &w, &h);
    tft.setCursor((TFT_WIDTH - w) / 2, yPos + 25);
    tft.print(voltStr);
    yPos += lineHeight;
    
    // Current
    tft.setTextColor(ST77XX_GREEN);
    tft.setTextSize(2);
    tft.getTextBounds("Current:", 0, 0, &x1, &y1, &w, &h);
    tft.setCursor((TFT_WIDTH - w) / 2, yPos);
    tft.print("Current:");
    tft.setTextColor(ST77XX_YELLOW);
    char currStr[20];
    sprintf(currStr, "%.2f A", bmsData.current);
    tft.setTextSize(4);
    tft.getTextBounds(currStr, 0, 0, &x1, &y1, &w, &h);
    tft.setCursor((TFT_WIDTH - w) / 2, yPos + 25);
    tft.print(currStr);
    yPos += lineHeight;
    
    // Power
    tft.setTextColor(ST77XX_GREEN);
    tft.setTextSize(2);
    tft.getTextBounds("Power:", 0, 0, &x1, &y1, &w, &h);
    tft.setCursor((TFT_WIDTH - w) / 2, yPos);
    tft.print("Power:");
    tft.setTextColor(ST77XX_YELLOW);
    char powerStr[20];
    sprintf(powerStr, "%.2f W", bmsData.power);
    tft.setTextSize(4);
    tft.getTextBounds(powerStr, 0, 0, &x1, &y1, &w, &h);
    tft.setCursor((TFT_WIDTH - w) / 2, yPos + 25);
    tft.print(powerStr);
    yPos += lineHeight;
    
    // SOC
    tft.setTextColor(ST77XX_GREEN);
    tft.setTextSize(2);
    tft.getTextBounds("SOC:", 0, 0, &x1, &y1, &w, &h);
    tft.setCursor((TFT_WIDTH - w) / 2, yPos);
    tft.print("SOC:");
    tft.setTextColor(ST77XX_YELLOW);
    char socStr[20];
    sprintf(socStr, "%d %%", bmsData.soc);
    tft.setTextSize(4);
    tft.getTextBounds(socStr, 0, 0, &x1, &y1, &w, &h);
    tft.setCursor((TFT_WIDTH - w) / 2, yPos + 25);
    tft.print(socStr);
    
  } else {
    // СТОРІНКА 2: Температури та клітини
    tft.setTextSize(2);
    tft.setTextColor(ST77XX_CYAN);
    tft.setCursor(30, 5);
    tft.print("DETAILS");
    
    int yPos = 35;
    int lineHeight = 45;
    
    // Temp Power
    tft.setTextColor(ST77XX_GREEN);
    tft.setCursor(10, yPos);
    tft.setTextSize(2);
    tft.print("Temp Power:");
    tft.setTextColor(ST77XX_YELLOW);
    char tempStr[20];
    sprintf(tempStr, "%.1f C", bmsData.powerTemp);
    tft.setCursor(10, yPos + 22);
    tft.setTextSize(2);
    tft.print(tempStr);
    yPos += lineHeight;
    
    // Temp Box
    tft.setTextColor(ST77XX_GREEN);
    tft.setCursor(10, yPos);
    tft.setTextSize(2);
    tft.print("Temp Box:");
    tft.setTextColor(ST77XX_YELLOW);
    sprintf(tempStr, "%.1f C", bmsData.boxTemp);
    tft.setCursor(10, yPos + 22);
    tft.setTextSize(2);
    tft.print(tempStr);
    yPos += lineHeight;
    
    // Temp Battery
    tft.setTextColor(ST77XX_GREEN);
    tft.setCursor(10, yPos);
    tft.setTextSize(2);
    tft.print("Temp Battery:");
    tft.setTextColor(ST77XX_YELLOW);
    sprintf(tempStr, "%.1f C", bmsData.batteryTemp);
    tft.setCursor(10, yPos + 22);
    tft.setTextSize(2);
    tft.print(tempStr);
    yPos += lineHeight;
    
    // Cell Min
    tft.setTextColor(ST77XX_GREEN);
    tft.setCursor(10, yPos);
    tft.setTextSize(2);
    tft.print("Cell Min:");
    tft.setTextColor(ST77XX_YELLOW);
    char cellStr[20];
    sprintf(cellStr, "%.3f V", bmsData.minCell);
    tft.setCursor(10, yPos + 22);
    tft.setTextSize(2);
    tft.print(cellStr);
    yPos += lineHeight;
    
    // Cell Max
    tft.setTextColor(ST77XX_GREEN);
    tft.setCursor(10, yPos);
    tft.setTextSize(2);
    tft.print("Cell Max:");
    tft.setTextColor(ST77XX_YELLOW);
    sprintf(cellStr, "%.3f V", bmsData.maxCell);
    tft.setCursor(10, yPos + 22);
    tft.setTextSize(2);
    tft.print(cellStr);
  }
}

