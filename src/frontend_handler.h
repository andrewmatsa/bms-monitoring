#ifndef FRONTEND_HANDLER_H
#define FRONTEND_HANDLER_H

#include <Arduino.h>
#include <WebServer.h>

// Функція для побудови HTML з шаблону
String buildMobileHTML(const String& title, const String& ipAddress, const String& ssid, const String& password, const String& serverHost, const String& extraInfo, const String& clientsPlaceholder, const String& statusInfo, bool isTransmitter);

// Функція для отримання вбудованого HTML шаблону (fallback)
String getDefaultHTMLTemplate();

// Функція для отримання спрощеного HTML шаблону для receiver (тільки налаштування)
String getReceiverHTMLTemplate();

// Функція для обслуговування статичних файлів з LittleFS
bool serveStaticFile(WebServer& server, const String& path);

#endif // FRONTEND_HANDLER_H

