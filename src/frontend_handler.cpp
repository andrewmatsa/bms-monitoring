#include "frontend_handler.h"
#include "config.h"
#include <FS.h>
#include <LittleFS.h>
#include <WebServer.h>

// Функція для читання HTML шаблону та заміни плейсхолдерів
String buildMobileHTML(const String& title, const String& ipAddress, const String& ssid, const String& password, const String& serverHost, const String& extraInfo, const String& clientsPlaceholder, const String& statusInfo, bool isTransmitter) {
  String html = "";
  
  // Для receiver - спрощений інтерфейс без табів, тільки налаштування
  if (!isTransmitter) {
    html = getReceiverHTMLTemplate();
  } else {
    // Для transmitter - повний інтерфейс з табами
    // Читаємо HTML шаблон з LittleFS
    bool fsMounted = LittleFS.begin();
    if (fsMounted) {
      File file = LittleFS.open("/frontend/mobile.html", "r");
      if (file && file.size() > 0) {
        html = file.readString();
        file.close();
      } else {
        html = getDefaultHTMLTemplate();
      }
    } else {
      html = getDefaultHTMLTemplate();
    }
  }
  
  if (html.length() == 0) {
    html = "<!DOCTYPE html><html><head><meta charset='UTF-8'><title>Error</title></head><body><h1>Error: HTML template is empty</h1></body></html>";
  }
  
  // Замінюємо плейсхолдери
  html.replace("{{TITLE}}", title);
  html.replace("{{IP_ADDRESS}}", ipAddress);
  html.replace("{{EXTRA_INFO}}", extraInfo);
  html.replace("{{SSID}}", ssid);
  html.replace("{{PASSWORD}}", password);
  html.replace("{{CLIENTS_PLACEHOLDER}}", clientsPlaceholder);
  html.replace("{{STATUS_INFO}}", statusInfo);
  
  // Замінюємо поле serverHost в залежності від типу пристрою
  String serverHostField = "";
  if (isTransmitter) {
    // Transmitter не потребує IP адреси receiver - receiver сам підключається до transmitter
    serverHostField = ""; // Прибираємо поле для transmitter
  } else {
    serverHostField = "<label for='serverHost'>Transmitter IP Address:</label>";
    serverHostField += "<input type='text' id='serverHost' name='serverHost' placeholder='192.168.0.xxx' value='" + serverHost + "'>";
    serverHostField += "<small style='color:#666;display:block;margin-top:5px;'>Enter IP address (e.g., 192.168.0.136). <strong>Recommended:</strong> Use IP instead of mDNS for better reliability.</small>";
  }
  html.replace("{{SERVER_HOST_FIELD}}", serverHostField);
  
  return html;
}

// Спрощений HTML шаблон для receiver (тільки налаштування, без табів)
String getReceiverHTMLTemplate() {
  String html = "<!DOCTYPE html><html><head>";
  html += "<meta charset=\"UTF-8\">";
  html += "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1.0\">";
  html += "<title>{{TITLE}}</title>";
  html += "<link rel=\"stylesheet\" href=\"/frontend/mobile.css\">";
  html += "</head><body>";
  html += "<div class=\"container\" style=\"padding-top:20px;\">";
  html += "<h1 style=\"text-align:center;margin-bottom:20px;\">JK-BMS Receiver</h1>";
  html += "<div class=\"info-box\">";
  html += "<p><strong>Current IP:</strong> {{IP_ADDRESS}}</p>";
  html += "{{EXTRA_INFO}}";
  html += "<p><strong>Note:</strong> Device will restart after saving settings.</p>";
  html += "</div>";
  html += "<form id=\"settingsForm\" method=\"POST\" action=\"/settings\">";
  html += "<label for=\"ssid\">WiFi SSID:</label>";
  html += "<input type=\"text\" id=\"ssid\" name=\"ssid\" placeholder=\"Enter WiFi network name\" value=\"{{SSID}}\" required>";
  html += "<label for=\"password\">WiFi Password:</label>";
  html += "<input type=\"password\" id=\"password\" name=\"password\" placeholder=\"Enter WiFi password\" value=\"{{PASSWORD}}\">";
  html += "{{SERVER_HOST_FIELD}}";
  html += "<button type=\"submit\">Save Settings</button>";
  html += "</form>";
  html += "</div>";
  html += "<script>";
  html += "document.addEventListener('DOMContentLoaded',function(){var f=document.getElementById('settingsForm');if(f){f.addEventListener('submit',function(e){e.preventDefault();var m=document.createElement('div');m.style.cssText='position:fixed;top:50%;left:50%;transform:translate(-50%,-50%);background:#d4edda;border:2px solid #28a745;border-radius:8px;padding:30px;z-index:10000;text-align:center;box-shadow:0 4px 6px rgba(0,0,0,0.3);max-width:400px;width:90%;';m.innerHTML='<h2 style=\"color:#155724;margin:0 0 15px 0;\">✅ Settings Saved!</h2><p style=\"color:#155724;margin:10px 0;\">Device will restart in 3 seconds...</p><p style=\"color:#155724;margin:10px 0;font-size:14px;\">Please wait for the device to restart.</p>';var o=document.createElement('div');o.style.cssText='position:fixed;top:0;left:0;width:100%;height:100%;background:rgba(0,0,0,0.5);z-index:9999;';document.body.appendChild(o);document.body.appendChild(m);var d=new FormData(f);fetch('/settings',{method:'POST',body:d}).then(function(r){}).catch(function(e){console.error('Error:',e);});});}});";
  html += "</script>";
  html += "</body></html>";
  
  
  return html;
}

// Вбудований HTML шаблон (fallback якщо файл не знайдено)
String getDefaultHTMLTemplate() {
  String html = "<!DOCTYPE html><html><head>";
  html += "<meta charset=\"UTF-8\">";
  html += "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1.0\">";
  html += "<title>{{TITLE}}</title>";
  html += "<link rel=\"stylesheet\" href=\"/frontend/mobile.css\">";
  html += "</head><body>";
  html += "<div class=\"container\">";
  html += "<div id=\"tab1\" class=\"tab-content active\">";
  html += "<h2>⚙️ WiFi Settings</h2>";
  html += "<div class=\"info-box\">";
  html += "<p><strong>Current IP:</strong> {{IP_ADDRESS}}</p>";
  html += "{{EXTRA_INFO}}";
  html += "<p><strong>Note:</strong> Device will restart after saving settings.</p>";
  html += "</div>";
  html += "<form id=\"settingsForm\" method=\"POST\" action=\"/settings\">";
  html += "<label for=\"ssid\">WiFi SSID:</label>";
  html += "<input type=\"text\" id=\"ssid\" name=\"ssid\" placeholder=\"Enter WiFi network name\" value=\"{{SSID}}\" required>";
  html += "<label for=\"password\">WiFi Password:</label>";
  html += "<input type=\"password\" id=\"password\" name=\"password\" placeholder=\"Enter WiFi password\" value=\"{{PASSWORD}}\">";
  html += "{{SERVER_HOST_FIELD}}";
  html += "<button type=\"submit\">Save Settings</button>";
  html += "</form>";
  html += "</div>";
  html += "<div id=\"tab2\" class=\"tab-content\">";
  html += "<h2>📊 BMS Data</h2>";
  html += "<div id=\"bmsDataContent\">";
  html += "<div class=\"data-row\"><span class=\"data-label\">Voltage:</span><span class=\"data-value\" id=\"voltage\">--</span></div>";
  html += "<div class=\"data-row\"><span class=\"data-label\">Current:</span><span class=\"data-value\" id=\"current\">--</span></div>";
  html += "<div class=\"data-row\"><span class=\"data-label\">Power:</span><span class=\"data-value\" id=\"power\">--</span></div>";
  html += "<div class=\"data-row\"><span class=\"data-label\">SOC:</span><span class=\"data-value\" id=\"soc\">--</span></div>";
  html += "<div class=\"data-row\"><span class=\"data-label\">Cycles:</span><span class=\"data-value\" id=\"cycles\">--</span></div>";
  html += "<div class=\"data-row\"><span class=\"data-label\">Power Temp:</span><span class=\"data-value\" id=\"powerTemp\">--</span></div>";
  html += "<div class=\"data-row\"><span class=\"data-label\">Box Temp:</span><span class=\"data-value\" id=\"boxTemp\">--</span></div>";
  html += "<div class=\"data-row\"><span class=\"data-label\">Battery Temp:</span><span class=\"data-value\" id=\"batteryTemp\">--</span></div>";
  html += "<div class=\"data-row\"><span class=\"data-label\">Number of Cells:</span><span class=\"data-value\" id=\"numCells\">--</span></div>";
  html += "<div class=\"data-row\"><span class=\"data-label\">Min Cell:</span><span class=\"data-value\" id=\"minCell\">--</span></div>";
  html += "<div class=\"data-row\"><span class=\"data-label\">Max Cell:</span><span class=\"data-value\" id=\"maxCell\">--</span></div>";
  html += "<div class=\"data-row\"><span class=\"data-label\">Delta:</span><span class=\"data-value\" id=\"delta\">--</span></div>";
  html += "<div class=\"data-row\"><span class=\"data-label\">Charging:</span><span class=\"data-value\" id=\"charging\">--</span></div>";
  html += "<div class=\"data-row\"><span class=\"data-label\">Discharging:</span><span class=\"data-value\" id=\"discharging\">--</span></div>";
  html += "<div class=\"data-row\"><span class=\"data-label\">Charge Enabled:</span><span class=\"data-value\" id=\"chargeEnabled\">--</span></div>";
  html += "<div class=\"data-row\"><span class=\"data-label\">Discharge Enabled:</span><span class=\"data-value\" id=\"dischargeEnabled\">--</span></div>";
  html += "</div>";
  html += "</div>";
  html += "<div id=\"tab3\" class=\"tab-content\">";
  html += "<h2>👥 Clients</h2>";
  html += "<div id=\"clientsContent\">";
  html += "<p>{{CLIENTS_PLACEHOLDER}}</p>";
  html += "</div>";
  html += "</div>";
  html += "<div id=\"tab4\" class=\"tab-content\">";
  html += "<h2>ℹ️ Info</h2>";
  html += "<div id=\"statusContent\">";
  html += "{{STATUS_INFO}}";
  html += "</div>";
  html += "</div>";
  html += "</div>";
  html += "<div class=\"tabs\">";
  html += "<div class=\"tab active\" onclick=\"showTab(1)\">WiFi Settings</div>";
  html += "<div class=\"tab\" onclick=\"showTab(2)\">BMS Data</div>";
  html += "<div class=\"tab\" onclick=\"showTab(3)\">Clients</div>";
  html += "<div class=\"tab\" onclick=\"showTab(4)\">Info</div>";
  html += "</div>";
  html += "<script src=\"/frontend/mobile.js\"></script>";
  html += "</body></html>";
  
  
  return html;
}

// Вбудований CSS (fallback якщо файл не знайдено) - точно з frontend/mobile.css
const char FALLBACK_CSS[] PROGMEM = R"(
/* Mobile Interface Styles */
*{box-sizing:border-box;margin:0;padding:0;}
body{font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,Helvetica,Arial,sans-serif;background:#f5f5f5;padding-bottom:60px;}
.container{padding:10px;max-width:600px;margin:0 auto;}
.tab-content{display:none;background:white;border-radius:8px;padding:15px;margin-bottom:10px;box-shadow:0 2px 4px rgba(0,0,0,0.1);}
.tab-content.active{display:block;}
.tabs{position:fixed;bottom:0;left:0;right:0;background:white;border-top:1px solid #ddd;display:flex;z-index:1000;box-shadow:0 -2px 8px rgba(0,0,0,0.1);}
.tab{flex:1;padding:12px;text-align:center;cursor:pointer;border:none;background:white;color:#666;font-size:14px;transition:all 0.3s;}
.tab.active{color:#4CAF50;border-top:3px solid #4CAF50;font-weight:bold;}
.tab:active{background:#f0f0f0;}
h2{margin:15px 0 10px;color:#333;font-size:18px;}
.data-row{display:flex;justify-content:space-between;padding:12px;border-bottom:1px solid #eee;align-items:center;}
.data-row:last-child{border-bottom:none;}
.data-label{font-weight:500;color:#666;flex:1;}
.data-value{font-weight:bold;color:#333;text-align:right;flex:1;}
.data-value.positive{color:#28a745;}
.data-value.negative{color:#dc3545;}
input[type='text'],input[type='password']{width:100%;padding:12px;margin:8px 0;border:1px solid #ddd;border-radius:4px;font-size:16px;}
label{display:block;margin-top:15px;margin-bottom:5px;font-weight:500;color:#333;}
button{width:100%;padding:14px;background:#4CAF50;color:white;border:none;border-radius:4px;font-size:16px;font-weight:bold;margin-top:15px;cursor:pointer;}
button:active{background:#45a049;}
.status-badge{padding:4px 8px;border-radius:4px;font-size:12px;font-weight:bold;}
.status-badge.on{background:#d4edda;color:#155724;}
.status-badge.off{background:#f8d7da;color:#721c24;}
.info-box{background:#e7f3ff;padding:12px;border-radius:4px;margin:10px 0;border-left:4px solid #2196F3;}
.warning-box{background:#fff3cd;padding:12px;border-radius:4px;margin:10px 0;border-left:4px solid #ffc107;}
)";

// Вбудований JS (fallback якщо файл не знайдено) - точно з frontend/mobile.js
const char FALLBACK_JS[] PROGMEM = R"(
// Mobile Interface JavaScript
document.addEventListener('DOMContentLoaded',function(){var f=document.getElementById('settingsForm');if(f){f.addEventListener('submit',function(e){e.preventDefault();var m=document.createElement('div');m.style.cssText='position:fixed;top:50%;left:50%;transform:translate(-50%,-50%);background:#d4edda;border:2px solid #28a745;border-radius:8px;padding:30px;z-index:10000;text-align:center;box-shadow:0 4px 6px rgba(0,0,0,0.3);max-width:400px;width:90%;';m.innerHTML='<h2 style="color:#155724;margin:0 0 15px 0;">✅ Settings Saved!</h2><p style="color:#155724;margin:10px 0;">Device will restart in 3 seconds...</p><p style="color:#155724;margin:10px 0;font-size:14px;">Please wait for the device to restart.</p>';var o=document.createElement('div');o.style.cssText='position:fixed;top:0;left:0;width:100%;height:100%;background:rgba(0,0,0,0.5);z-index:9999;';document.body.appendChild(o);document.body.appendChild(m);var d=new FormData(f);fetch('/settings',{method:'POST',body:d}).then(function(r){}).catch(function(e){console.error('Error:',e);});});}});
function showTab(n){var tabs=document.querySelectorAll('.tab-content');var tabBtns=document.querySelectorAll('.tab');for(var i=0;i<tabs.length;i++){tabs[i].classList.remove('active');tabBtns[i].classList.remove('active');}tabs[n-1].classList.add('active');tabBtns[n-1].classList.add('active');if(n===2){loadBMSData();}if(n===3){loadClients();}if(n===4){loadStatus();}}
function loadBMSData(){fetch('/api/data').then(r=>r.json()).then(data=>{if(data.valid||data.voltage!==undefined){document.getElementById('voltage').textContent=data.voltage+' V';var curr=data.current;document.getElementById('current').textContent=curr.toFixed(2)+' A';document.getElementById('current').className='data-value '+(curr<0?'negative':'positive');document.getElementById('soc').textContent=data.soc+' %';document.getElementById('cycles').textContent=data.cycles;document.getElementById('powerTemp').textContent=data.powerTemp+' °C';document.getElementById('boxTemp').textContent=data.boxTemp+' °C';document.getElementById('batteryTemp').textContent=data.batteryTemp+' °C';document.getElementById('numCells').textContent=data.numCells;document.getElementById('minCell').textContent=data.minCell.toFixed(3)+' V';document.getElementById('maxCell').textContent=data.maxCell.toFixed(3)+' V';document.getElementById('delta').textContent=data.delta.toFixed(3)+' V';document.getElementById('charging').innerHTML='<span class="status-badge '+(data.charging?'on':'off')+'">'+(data.charging?'ON':'OFF')+'</span>';document.getElementById('discharging').innerHTML='<span class="status-badge '+(data.discharging?'on':'off')+'">'+(data.discharging?'ON':'OFF')+'</span>';document.getElementById('chargeEnabled').innerHTML='<span class="status-badge '+(data.chargeEnabled?'on':'off')+'">'+(data.chargeEnabled?'ON':'OFF')+'</span>';document.getElementById('dischargeEnabled').innerHTML='<span class="status-badge '+(data.dischargeEnabled?'on':'off')+'">'+(data.dischargeEnabled?'ON':'OFF')+'</span>';}else{document.getElementById('bmsDataContent').innerHTML='<div class="warning-box"><p>No BMS data available</p></div>';}}).catch(e=>{console.error('Error:',e);});}
function loadClients(){fetch('/api/clients').then(r=>r.json()).then(data=>{var html='';if(data.clients&&data.clients.length>0){html+='<div class="data-row"><span class="data-label">Connected:</span><span class="data-value">'+data.clients.length+'</span></div>';data.clients.forEach(function(c){html+='<div class="data-row"><span class="data-label">'+c.ip+'</span><span class="data-value">'+c.requests+' requests</span></div>';});}else{html+='<p>No clients connected</p>';}document.getElementById('clientsContent').innerHTML=html;}).catch(e=>{console.error('Error:',e);});}
function loadStatus(){fetch('/api/status').then(r=>r.json()).then(data=>{var html='';if(data.wifiConnected){html+='<div class="data-row"><span class="data-label">WiFi Status:</span><span class="data-value" style="color:#28a745;">Connected</span></div>';html+='<div class="data-row"><span class="data-label">WiFi IP:</span><span class="data-value">'+data.wifiIP+'</span></div>';if(data.rssi){html+='<div class="data-row"><span class="data-label">RSSI:</span><span class="data-value">'+data.rssi+' dBm</span></div>';}}else{html+='<div class="data-row"><span class="data-label">WiFi Status:</span><span class="data-value" style="color:#dc3545;">Disconnected</span></div>';}if(data.apIP){html+='<div class="data-row"><span class="data-label">AP IP:</span><span class="data-value">'+data.apIP+'</span></div>';}if(data.mdns){html+='<div class="data-row"><span class="data-label">mDNS:</span><span class="data-value">'+data.mdns+'</span></div>';}if(data.bmsValid!==undefined){html+='<div class="data-row"><span class="data-label">BMS Data:</span><span class="data-value" style="color:'+(data.bmsValid?'#28a745':'#dc3545')+';">'+(data.bmsValid?'Valid':'Invalid')+'</span></div>';}if(data.clientsCount!==undefined){html+='<div class="data-row"><span class="data-label">Clients:</span><span class="data-value">'+data.clientsCount+'</span></div>';}document.getElementById('statusContent').innerHTML=html;}).catch(e=>{console.error('Error:',e);});}
setInterval(function(){if(document.getElementById('tab2')&&document.getElementById('tab2').classList.contains('active')){loadBMSData();}},2000);
setInterval(function(){if(document.getElementById('tab3')&&document.getElementById('tab3').classList.contains('active')){loadClients();}},5000);
setInterval(function(){if(document.getElementById('tab4')&&document.getElementById('tab4').classList.contains('active')){loadStatus();}},5000);
)";

// Функція для обслуговування статичних файлів
bool serveStaticFile(WebServer& server, const String& path) {
  // Спочатку пробуємо прочитати з LittleFS
  if (LittleFS.begin()) {
    File file = LittleFS.open(path, "r");
    if (file && file.size() > 0) {
      String contentType = "text/plain";
      if (path.endsWith(".css")) {
        contentType = "text/css";
      } else if (path.endsWith(".js")) {
        contentType = "application/javascript";
      } else if (path.endsWith(".html")) {
        contentType = "text/html";
      }
      
      server.streamFile(file, contentType);
      file.close();
      return true;
    }
    file.close();
  }
  
  // Якщо файл не знайдено в LittleFS, використовуємо fallback
  
  if (path.endsWith(".css")) {
    server.send(200, "text/css", FPSTR(FALLBACK_CSS));
    return true;
  } else if (path.endsWith(".js")) {
    server.send(200, "application/javascript", FPSTR(FALLBACK_JS));
    return true;
  }
  
  return false;
}

