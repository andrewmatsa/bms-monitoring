/*
 * JK-BMS WiFi Transmitter
 * Читає дані з JK-BMS і передає через WiFi на інший ESP32
 *
 * Підтримувані плати (різні чипи):
 *   - ESP32 WROOM-32 (чип ESP32)
 *   - ESP32-S3 (чип ESP32-S3)
 *
 * Підключення до JK-BMS:
 *   ESP32 WROOM-32: UART2 — плата RX (GPIO16) <- BMS TX, плата TX (GPIO17) -> BMS RX
 *   ESP32-S3:       UART1 — плата RX (GPIO18) <- BMS TX, плата TX (GPIO17) -> BMS RX
 *   GND -> GND
 */

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <FS.h>
#include <LittleFS.h>
#include <cmath>
#include "JKBMSInterface.h"
#include "frontend_handler.h"
#include "config.h"

// Конфігурація Transmitter
const char* AP_SSID = "ESP32-Transmitter";
const char* MDNS_HOSTNAME = "esp_trans";

// Налаштування WiFi (завантажуються з Preferences)
String ssid = "";
String password = "";

// Піни UART для BMS: UART2 на ESP32 WROOM-32 (16=RX, 17=TX), на ESP32-S3 можна 18/17
#if defined(ARDUINO_ESP32_DEV) || defined(ARDUINO_ESP32_PICO)
  #define BMS_RX_PIN 16  // U2_RXD
  #define BMS_TX_PIN 17  // U2_TXD
#else
  #define BMS_RX_PIN 18  // ESP32-S3: вільний RX
  #define BMS_TX_PIN 17  // TX
#endif

// Serial2 для ESP32 WROOM-32 (UART2), Serial1 для ESP32-S3
#if defined(ARDUINO_ESP32_DEV) || defined(ARDUINO_ESP32_PICO)
  #define BMS_SERIAL Serial2
#else
  #define BMS_SERIAL Serial1
#endif
JKBMSInterface bms(&BMS_SERIAL);

// Web сервер
WebServer server(WEB_SERVER_PORT);

// Структура для даних BMS
struct BMSData {
  float voltage;
  float current;
  float power;
  uint8_t soc;
  uint16_t cycles;
  float powerTemp;
  float boxTemp;
  float batteryTemp;
  uint8_t numCells;
  float minCell;
  float maxCell;
  float delta;
  bool charging;
  bool discharging;
  bool chargeEnabled;
  bool dischargeEnabled;
  bool valid;
};

BMSData bmsData;

// Структура для моніторингу підключень
struct ClientConnection {
  String ip;
  String userAgent;
  unsigned long firstSeen;
  unsigned long lastSeen;
  int requestCount;
  bool active;
};

#define MAX_CLIENTS 10
ClientConnection clients[MAX_CLIENTS];
int clientCount = 0;

// Налаштування (зберігаються в Preferences)
#include <Preferences.h>
Preferences preferences;

// Значення за замовчуванням (використовуються тільки якщо немає збережених)
const char* defaultSSID = "";
const char* defaultPassword = "";

// Функція для виведення сирих даних з BMS UART (для діагностики)
void printRawSerialData() {
  static unsigned long lastPrint = 0;
  static int byteCount = 0;
  
  if (BMS_SERIAL.available()) {
    byteCount += BMS_SERIAL.available();
    
    // Виводимо сирі байти кожні 2 секунди
    if (millis() - lastPrint > 2000) {
      byteCount = 0;
      lastPrint = millis();
    }
  }
}

// Функція для отримання даних з BMS
void updateBMSData() {
  static unsigned long lastValidData = 0;
  static unsigned long lastUpdate = 0;
  static int updateCount = 0;
  
  bms.update();
  updateCount++;
  
  // Кожні 2 секунди скидаємо лічильник
  if (millis() - lastUpdate > 2000) {
    updateCount = 0;
    lastUpdate = millis();
  }
  
  if (bms.isDataValid()) {
    bmsData.voltage = bms.getVoltage();
    float rawCurrent = bms.getCurrent();
    
    // Виправлення для значень в діапазоні -50 до -200
    if (rawCurrent < -50.0 && rawCurrent > -200.0) {
      float correctedValue = rawCurrent * 100.0;
      if (correctedValue < 0) {
        correctedValue = -correctedValue;
      }
      if (correctedValue < 10000 && correctedValue > 0) {
        bmsData.current = -(10000.0 - correctedValue) * 0.01f;
      } else {
        bmsData.current = rawCurrent;
      }
    } else {
      bmsData.current = rawCurrent;
    }
    bmsData.power = bmsData.voltage * bmsData.current;
    bmsData.soc = bms.getSOC();
    bmsData.cycles = bms.getCycles();
    bmsData.powerTemp = bms.getPowerTemp();
    bmsData.boxTemp = bms.getBoxTemp();
    bmsData.batteryTemp = bms.getBatteryTemp();
    bmsData.numCells = bms.getNumCells();
    bmsData.minCell = bms.getLowestCellVoltage();
    bmsData.maxCell = bms.getHighestCellVoltage();
    bmsData.delta = bms.getCellVoltageDelta();
    bmsData.charging = bms.isCharging();
    bmsData.discharging = bms.isDischarging();
    bmsData.chargeEnabled = bms.isChargingEnabled();
    bmsData.dischargeEnabled = bms.isDischargingEnabled();
    bmsData.valid = true;
    
    
    lastValidData = millis();
  } else {
    bmsData.valid = false;
  }
}

// Функція для очищення неактивних клієнтів
void cleanupInactiveClients() {
  const unsigned long INACTIVE_TIMEOUT = 15000; // 15 секунд без запитів = неактивний (receiver робить запити кожні 2 секунди)
  
  for (int i = clientCount - 1; i >= 0; i--) {
    unsigned long inactiveTime = millis() - clients[i].lastSeen;
    
    if (inactiveTime > INACTIVE_TIMEOUT) {
      // Видаляємо неактивного клієнта
      
      // Зсуваємо масив
      for (int j = i; j < clientCount - 1; j++) {
        clients[j] = clients[j + 1];
      }
      clientCount--;
    }
  }
}

// Функція для додавання/оновлення клієнта
void updateClientInfo() {
  // Спочатку очищаємо неактивних клієнтів
  cleanupInactiveClients();
  
  WiFiClient client = server.client();
  if (!client || !client.connected()) return;
  
  String clientIP = client.remoteIP().toString();
  bool found = false;
  
  // Шукаємо існуючого клієнта
  for (int i = 0; i < clientCount; i++) {
    if (clients[i].ip == clientIP) {
      clients[i].lastSeen = millis();
      clients[i].requestCount++;
      clients[i].active = true;
      found = true;
      break;
    }
  }
  
  // Додаємо нового клієнта
  if (!found && clientCount < MAX_CLIENTS) {
    clients[clientCount].ip = clientIP;
    clients[clientCount].userAgent = "Unknown";
    clients[clientCount].firstSeen = millis();
    clients[clientCount].lastSeen = millis();
    clients[clientCount].requestCount = 1;
    clients[clientCount].active = true;
    clientCount++;
    
  }
}

// API endpoint для отримання даних у форматі JSON
void handleGetData() {
  updateClientInfo();
  updateBMSData();
  
  if (!bmsData.valid) {
    server.send(503, "application/json", "{\"error\":\"No data\"}");
    return;
  }
  
  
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
  json += "\"dischargeEnabled\":" + String(bmsData.dischargeEnabled ? "true" : "false");
  json += "}";
  
  server.send(200, "application/json", json);
}

void setup() {
  Serial.begin(115200);
  delay(2000);
  
  
  // UART до BMS (ESP32: UART2 16/17, ESP32-S3: UART1 18/17)
  BMS_SERIAL.begin(115200, SERIAL_8N1, BMS_RX_PIN, BMS_TX_PIN);
  delay(500);
  
  while (BMS_SERIAL.available()) {
    BMS_SERIAL.read();
  }
  
  bms.begin(115200);
  delay(1000);
  
  // Завантажуємо налаштування WiFi з Preferences
  preferences.begin("wifi", true);
  ssid = preferences.getString("ssid", defaultSSID);
  password = preferences.getString("password", defaultPassword);
  preferences.end();
  
  // Перевіряємо чи є налаштування
  bool wifiConnected = false;
  bool apModeActive = false;
  
  if (ssid.length() == 0) {
    // Створюємо WiFi Access Point для налаштування
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASSWORD, AP_CHANNEL, 0, AP_MAX_CONNECTIONS);
    apModeActive = true;
  } else {
    // Намагаємося підключитися до WiFi, але також створюємо AP для fallback

    // Використовуємо WIFI_AP_STA режим для одночасного підключення та AP
    WiFi.mode(WIFI_AP_STA);
    WiFi.setSleep(false); // ВИМКНУТИ Power Save для стабільності WiFi
    WiFi.disconnect();
    delay(100);
    
    // Спочатку створюємо AP (завжди доступний)
    WiFi.softAP(AP_SSID, AP_PASSWORD, AP_CHANNEL, 0, AP_MAX_CONNECTIONS);
    Serial.print("[TRANSMITTER] AP started (fallback). IP: ");
    Serial.println(WiFi.softAPIP());
    apModeActive = true;
    
    // Потім намагаємося підключитися до WiFi
    WiFi.begin(ssid.c_str(), password.c_str());
  
    Serial.print("[TRANSMITTER] Connecting to WiFi");
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 30) {
      delay(500);
      Serial.print(".");
      attempts++;
    }
  
    Serial.println();
  
    if (WiFi.status() == WL_CONNECTED) {
      IPAddress ip = WiFi.localIP();
      Serial.println("========================================");
      Serial.println("[TRANSMITTER] WiFi Connected!");
      Serial.print("[TRANSMITTER] IP Address: ");
      Serial.println(ip);
      Serial.print("[TRANSMITTER] MAC Address: ");
      Serial.println(WiFi.macAddress());
      Serial.print("[TRANSMITTER] RSSI: ");
      Serial.print(WiFi.RSSI());
      Serial.println(" dBm");
      Serial.print("[TRANSMITTER] AP also available at: ");
      Serial.println(WiFi.softAPIP());
      Serial.println("========================================");
      
      wifiConnected = true;
      
      // Ініціалізація mDNS
      if (MDNS.begin(MDNS_HOSTNAME)) {
        Serial.print("[TRANSMITTER] mDNS started! Access at: http://");
        Serial.print(MDNS_HOSTNAME);
        Serial.println(".local");
        MDNS.addService("http", "tcp", 80);
      } else {
        Serial.println("[TRANSMITTER] Error starting mDNS");
      }
    } else {
      Serial.println("========================================");
      Serial.println("[TRANSMITTER] WiFi connection FAILED!");
      Serial.print("[TRANSMITTER] Status: ");
      Serial.println(WiFi.status());
      Serial.println("[TRANSMITTER] Using AP mode only for configuration");
      Serial.print("[TRANSMITTER] Connect to AP: ");
      Serial.print(AP_SSID);
      Serial.print(" (Password: ");
      Serial.print(AP_PASSWORD);
      Serial.print(")");
      Serial.print(" at IP: ");
      Serial.println(WiFi.softAPIP());
      Serial.println("========================================");
    }
  }
  
  // Головна сторінка - мобільний інтерфейс
  server.on("/", []() {
    bool isAPMode = (WiFi.getMode() == WIFI_AP || (WiFi.getMode() == WIFI_AP_STA && WiFi.status() != WL_CONNECTED));
    String ipAddress = isAPMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
    bool isWiFiConnected = (WiFi.status() == WL_CONNECTED);
    
    preferences.begin("wifi", true);
    String currentSSID = preferences.getString("ssid", "");
    String currentPassword = preferences.getString("password", "");
    String currentServerHost = preferences.getString("serverHost", "");
    preferences.end();
    
    String extraInfo = "";
    if (isWiFiConnected) {
      extraInfo += "<p><strong>WiFi IP:</strong> " + WiFi.localIP().toString() + "</p>";
      extraInfo += "<p><strong>mDNS:</strong> <a href='http://" + String(MDNS_HOSTNAME) + ".local'>" + String(MDNS_HOSTNAME) + ".local</a></p>";
    }
    if (isAPMode || WiFi.getMode() == WIFI_AP_STA) {
      extraInfo += "<p><strong>AP IP:</strong> " + WiFi.softAPIP().toString() + "</p>";
    }
    
    cleanupInactiveClients();
    String statusInfo = "<div class='data-row'><span class='data-label'>Device:</span><span class='data-value'>JK-BMS Transmitter</span></div>";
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
    // Receiver IP не відображаємо - receiver сам підключається до transmitter
    statusInfo += "<div class='data-row'><span class='data-label'>BMS Data:</span><span class='data-value' style='color:" + String(bmsData.valid ? "#28a745" : "#dc3545") + ";'>" + String(bmsData.valid ? "Valid" : "Invalid") + "</span></div>";
    statusInfo += "<div class='data-row'><span class='data-label'>Clients:</span><span class='data-value'>" + String(clientCount) + "</span></div>";
    
    String html = buildMobileHTML(
      "JK-BMS Transmitter",
      ipAddress,
      currentSSID,
      currentPassword,
      currentServerHost,
      extraInfo,
      "Loading...",
      statusInfo,
      true // isTransmitter = true для transmitter
    );
    
    server.send(200, "text/html", html);
  });
  
  // Статична змінна для відстеження успішного збереження
  static unsigned long lastSettingsSave = 0;
  
  // GET endpoint для форми налаштувань
  server.on("/settings", HTTP_GET, []() {
    Serial.println("[TRANSMITTER] GET /settings");
    
    // Якщо налаштування щойно збережені (менше 5 секунд тому), показуємо повідомлення
    if (millis() - lastSettingsSave < 5000) {
      String html = "<!DOCTYPE html><html><head>";
      html += "<meta charset='UTF-8'>";
      html += "<meta name='viewport' content='width=device-width,initial-scale=1.0'>";
      html += "<title>Settings Saved</title>";
      html += "<link rel='stylesheet' href='/frontend/mobile.css'>";
      html += "<style>";
      html += "body { font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif; background: #f5f5f5; margin: 0; padding: 20px; }";
      html += ".container { max-width: 600px; margin: 50px auto; padding: 20px; }";
      html += ".success-box { background: #d4edda; border: 1px solid #c3e6cb; border-left: 4px solid #28a745; padding: 20px; border-radius: 4px; text-align: center; }";
      html += "h2 { color: #155724; margin-bottom: 15px; }";
      html += "p { color: #155724; margin: 10px 0; }";
      html += "</style>";
      html += "</head><body>";
      html += "<div class='container'>";
      html += "<div class='success-box'>";
      html += "<h2>✅ Settings Saved!</h2>";
      html += "<p>Device will restart in 3 seconds...</p>";
      html += "<p><small>Please wait for the device to restart.</small></p>";
      html += "</div>";
      html += "</div>";
      html += "</body></html>";
      
      server.sendHeader("Content-Type", "text/html");
      server.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
      server.send(200, "text/html", html);
    } else {
      // Інакше перенаправляємо на головну
      Serial.println("[TRANSMITTER] GET /settings - redirecting to /");
      server.sendHeader("Location", "/", true);
      server.send(302, "text/plain", "");
    }
  });
  
  // POST endpoint для збереження налаштувань
  server.on("/settings", HTTP_POST, []() {
    Serial.println("[TRANSMITTER] POST /settings received");
    
    if (server.hasArg("ssid")) {
      String newSSID = server.arg("ssid");
      String newPassword = server.hasArg("password") ? server.arg("password") : "";
      String newServerHost = server.hasArg("serverHost") ? server.arg("serverHost") : "";
      
      Serial.print("[TRANSMITTER] Saving settings: SSID=");
      Serial.print(newSSID);
      Serial.println(", Password=***");
      
      // Зберігаємо в Preferences
      preferences.begin("wifi", false);
      preferences.putString("ssid", newSSID);
      if (newPassword.length() > 0) {
        preferences.putString("password", newPassword);
      }
      if (newServerHost.length() > 0) {
        preferences.putString("serverHost", newServerHost);
      }
      preferences.end();
      
      // Запам'ятовуємо час збереження
      lastSettingsSave = millis();
      
      // Відправляємо просту JSON відповідь (попап показується на клієнті)
      server.sendHeader("Content-Type", "application/json");
      server.sendHeader("Cache-Control", "no-cache");
      server.send(200, "application/json", "{\"success\":true,\"message\":\"Settings saved\"}");
      
      Serial.println("[TRANSMITTER] Settings saved, restarting in 2 seconds...");
      delay(2000);
      ESP.restart();
    } else {
      Serial.println("[TRANSMITTER] POST /settings - Missing SSID");
      server.send(400, "text/plain", "Missing SSID");
    }
  });
  
  // Endpoints доступні завжди (в AP режимі або коли WiFi підключений)
  server.on("/data", handleGetData);
  // API endpoint для мобільного інтерфейсу (спільний з receiver)
  server.on("/api/data", handleGetData);
  server.on("/status", []() {
    // Реєструємо клієнта перед підрахунком
    updateClientInfo();
    // Очищаємо неактивних перед підрахунком
    cleanupInactiveClients();
    
    // Створюємо JSON зі статусом
    String json = "{";
    json += "\"clients_connected\":" + String(clientCount) + ",";
    json += "\"bms_data_valid\":" + String(bmsData.valid ? "true" : "false");
    json += "}";
    
    server.send(200, "application/json", json);
  });
  
  // API endpoint для отримання інформації про клієнтів у форматі JSON (спільний з receiver)
  server.on("/api/clients", []() {
    cleanupInactiveClients();
    updateClientInfo();
    
    String json = "{\"clients\":[";
    for (int i = 0; i < clientCount; i++) {
      if (i > 0) json += ",";
      json += "{";
      json += "\"ip\":\"" + clients[i].ip + "\",";
      json += "\"requests\":" + String(clients[i].requestCount) + ",";
      json += "\"active\":" + String(clients[i].active ? "true" : "false");
      json += "}";
    }
    json += "]}";
    server.send(200, "application/json", json);
  });
    server.on("/clients", []() {
      updateClientInfo();
      
      String html = "<html><head><meta charset='UTF-8'><title>Connected Clients</title>";
      html += "<meta http-equiv='refresh' content='5'>"; // Auto-refresh кожні 5 секунд
      html += "<style>body{font-family:Arial;margin:20px;} .warning{background-color:#fff3cd;padding:15px;margin:15px 0;border-left:4px solid #ffc107;border-radius:4px;} .info{background-color:#e7f3ff;padding:15px;margin:15px 0;border-left:4px solid #2196F3;border-radius:4px;} .success{background-color:#d4edda;padding:15px;margin:15px 0;border-left:4px solid #28a745;border-radius:4px;} a{color:#4CAF50;text-decoration:none;} a:hover{text-decoration:underline;} table{border-collapse:collapse;width:100%;} th,td{border:1px solid #ddd;padding:8px;text-align:left;} th{background-color:#4CAF50;color:white;} tr:nth-child(even){background-color:#f2f2f2;} .active{color:green;font-weight:bold;} .inactive{color:gray;}</style></head><body>";
      html += "<h1>Connected Clients</h1>";
      html += "<p><a href='/'>Home</a> | <a href='/debug'>Debug</a> | <a href='/data'>JSON Data</a></p>";
      html += "<hr>";
      
      if (clientCount == 0) {
        html += "<p style='color:red;'><strong>No clients connected yet.</strong></p>";
        html += "<p>Waiting for ESP32 receiver to connect...</p>";
      } else {
        html += "<table>";
        html += "<tr><th>IP Address</th><th>First Seen</th><th>Last Seen</th><th>Requests</th><th>Status</th></tr>";
        
        for (int i = 0; i < clientCount; i++) {
          unsigned long inactiveTime = millis() - clients[i].lastSeen;
          bool isActive = inactiveTime < 30000; // Активний якщо був запит за останні 30 секунд
          
          html += "<tr>";
          html += "<td>" + clients[i].ip + "</td>";
          html += "<td>" + String((millis() - clients[i].firstSeen) / 1000) + "s ago</td>";
          html += "<td>" + String(inactiveTime / 1000) + "s ago</td>";
          html += "<td>" + String(clients[i].requestCount) + "</td>";
          if (isActive) {
            html += "<td class='active'>● Active</td>";
          } else {
            html += "<td class='inactive'>○ Inactive</td>";
          }
          html += "</tr>";
        }
        html += "</table>";
      }
      
      html += "<hr>";
      html += "<p><small>Page auto-refreshes every 5 seconds</small></p>";
      html += "<p><small>Last update: " + String(millis() / 1000) + "s since boot</small></p>";
      html += "</body></html>";
      server.send(200, "text/html", html);
    });
  
  // Endpoint для отримання статусу (для вкладки Info)
  server.on("/api/status", []() {
    bool isAPMode = (WiFi.getMode() == WIFI_AP || (WiFi.getMode() == WIFI_AP_STA && WiFi.status() != WL_CONNECTED));
    String ipAddress = isAPMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
    bool isWiFiConnected = (WiFi.status() == WL_CONNECTED);
    
    preferences.begin("wifi", true);
    String currentServerHost = preferences.getString("serverHost", "");
    preferences.end();
    
    cleanupInactiveClients();
    
    String json = "{";
    json += "\"wifiConnected\":" + String(isWiFiConnected ? "true" : "false") + ",";
    json += "\"wifiIP\":\"" + (isWiFiConnected ? WiFi.localIP().toString() : "") + "\",";
    json += "\"rssi\":" + String(isWiFiConnected ? WiFi.RSSI() : 0) + ",";
    json += "\"apIP\":\"" + ipAddress + "\",";
    json += "\"mdns\":\"" + (isWiFiConnected ? String(MDNS_HOSTNAME) + ".local" : "") + "\",";
    // Receiver IP не включаємо в JSON - не використовується
    json += "\"bmsValid\":" + String(bmsData.valid ? "true" : "false") + ",";
    json += "\"clientsCount\":" + String(clientCount);
    json += "}";
    server.send(200, "application/json", json);
  });
  
  server.on("/debug", []() {
    updateClientInfo();
    bool isAPMode = (WiFi.getMode() == WIFI_AP || (WiFi.getMode() == WIFI_AP_STA && WiFi.status() != WL_CONNECTED));
    String html = "<html><head><meta charset='UTF-8'><title>JK-BMS Debug</title></head><body>";
    html += "<h1>JK-BMS Debug Info</h1>";
    html += "<h2>Network Info</h2>";
    if (WiFi.status() == WL_CONNECTED) {
      html += "<p><strong>WiFi IP Address:</strong> " + WiFi.localIP().toString() + "</p>";
      html += "<p><strong>mDNS Name:</strong> <a href='http://" + String(MDNS_HOSTNAME) + ".local'>" + String(MDNS_HOSTNAME) + ".local</a></p>";
      html += "<p><strong>MAC Address:</strong> " + WiFi.macAddress() + "</p>";
      html += "<p><strong>RSSI:</strong> " + String(WiFi.RSSI()) + " dBm</p>";
    }
    if (WiFi.getMode() == WIFI_AP || WiFi.getMode() == WIFI_AP_STA) {
      html += "<p><strong>AP IP Address:</strong> " + WiFi.softAPIP().toString() + "</p>";
      html += "<p><strong>AP SSID:</strong> " + String(AP_SSID) + "</p>";
      html += "<p><strong>AP Password:</strong> " + String(AP_PASSWORD) + "</p>";
    }
    html += "<h2>Connected Clients</h2>";
    if (clientCount == 0) {
      html += "<p style='color:red;'><strong>No clients connected</strong></p>";
    } else {
      html += "<p><strong>Active clients:</strong> " + String(clientCount) + "</p>";
      html += "<ul>";
      for (int i = 0; i < clientCount; i++) {
        unsigned long inactiveTime = millis() - clients[i].lastSeen;
        bool isActive = inactiveTime < 30000;
        html += "<li>" + clients[i].ip + " - " + String(clients[i].requestCount) + " requests";
        if (isActive) {
          html += " <span style='color:green;'>(Active)</span>";
        } else {
          html += " <span style='color:gray;'>(Inactive " + String(inactiveTime / 1000) + "s ago)</span>";
        }
        html += "</li>";
      }
      html += "</ul>";
    }
    html += "<p><a href='/clients'>View detailed client list</a></p>";
    html += "<h2>BMS Status</h2>";
    html += "<p><strong>BMS Data Valid:</strong> ";
    html += bmsData.valid ? "<span style='color:green;'>YES</span>" : "<span style='color:red;'>NO</span>";
    html += "</p>";
    if (bmsData.valid) {
      html += "<p><strong>Voltage:</strong> " + String(bmsData.voltage, 2) + " V</p>";
      html += "<p><strong>Current:</strong> " + String(bmsData.current, 2) + " A</p>";
      html += "<p><strong>SOC:</strong> " + String(bmsData.soc) + " %</p>";
      html += "<p><strong>Cells:</strong> " + String(bmsData.numCells) + "</p>";
    }
    html += "<hr>";
    html += "<p><a href='/data'>Get JSON Data</a> | <a href='/'>Home</a></p>";
    html += "</body></html>";
    server.send(200, "text/html", html);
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
    Serial.println("[TRANSMITTER] LittleFS mounted successfully");
  } else {
    Serial.println("[TRANSMITTER] LittleFS mount failed - using fallback templates");
  }
  
  // Запускаємо сервер завжди (endpoints вже налаштовані)
  server.begin();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("[TRANSMITTER] Web server started (WiFi connected)");
  } else if (apModeActive) {
    Serial.println("[TRANSMITTER] Web server started in AP mode");
    Serial.print("[TRANSMITTER] Connect to WiFi: ");
    Serial.println(AP_SSID);
    Serial.print("[TRANSMITTER] Password: ");
    Serial.println(AP_PASSWORD);
    Serial.print("[TRANSMITTER] Access at: http://");
    Serial.println(WiFi.softAPIP());
  } else {
    Serial.println("[TRANSMITTER] Web server started (WiFi not connected, AP not active)");
  }
}

void loop() {
  // Обробляємо запити сервера завжди (працює в AP або Station режимі)
  server.handleClient();
  
  // Періодично очищаємо неактивних клієнтів (кожні 5 секунд)
  static unsigned long lastCleanup = 0;
  if (millis() - lastCleanup >= 5000) {
    lastCleanup = millis();
    cleanupInactiveClients();
  }
  
  // Перевіряємо та перепідключаємося до WiFi (якщо є налаштування)
  if (ssid.length() > 0) {
    if (WiFi.status() != WL_CONNECTED) {
      static unsigned long lastReconnectAttempt = 0;
      static bool wasConnected = false;
      
      if (millis() - lastReconnectAttempt >= 10000) {
        lastReconnectAttempt = millis();
        Serial.println("[TRANSMITTER] WiFi disconnected, attempting to reconnect...");
        
        // Переконаємося, що AP все ще активний
        if (WiFi.getMode() != WIFI_AP_STA && WiFi.getMode() != WIFI_AP) {
          WiFi.mode(WIFI_AP_STA);
          WiFi.softAP(AP_SSID, AP_PASSWORD, AP_CHANNEL, 0, AP_MAX_CONNECTIONS);
          Serial.print("[TRANSMITTER] AP restarted. IP: ");
          Serial.println(WiFi.softAPIP());
        }
        
        WiFi.disconnect();
        delay(100);
        WiFi.setSleep(false); // ВИМКНУТИ Power Save для стабільності WiFi
        WiFi.begin(ssid.c_str(), password.c_str());
      }
      
      wasConnected = false;
    } else {
      static bool wasConnected = false;
      
      // Якщо щойно підключилися, виводимо інформацію
      if (!wasConnected) {
        IPAddress ip = WiFi.localIP();
        Serial.println("========================================");
        Serial.println("[TRANSMITTER] WiFi Reconnected!");
        Serial.print("[TRANSMITTER] IP Address: ");
        Serial.println(ip);
        Serial.print("[TRANSMITTER] Access at: http://");
        Serial.print(MDNS_HOSTNAME);
        Serial.println(".local");
        Serial.print("[TRANSMITTER] AP also available at: ");
        Serial.println(WiFi.softAPIP());
        Serial.println("========================================");
        
        // Перезапускаємо mDNS
        if (!MDNS.begin(MDNS_HOSTNAME)) {
          Serial.println("[TRANSMITTER] Error restarting mDNS");
        } else {
          MDNS.addService("http", "tcp", 80);
        }
        
        wasConnected = true;
      }
    }
  }
  
  // Оновлюємо дані BMS (часто, без затримок)
  updateBMSData();
  
  // Перевіряємо сирі дані з BMS UART (для діагностики) - рідше
  static unsigned long lastRawDataCheck = 0;
  if (millis() - lastRawDataCheck >= 2000) {
    lastRawDataCheck = millis();
    printRawSerialData();
  }
  
  delay(5); // Мінімальна затримка для стабільності
}

