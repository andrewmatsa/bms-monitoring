// Mobile Interface JavaScript

// Обробка форми налаштувань
document.addEventListener('DOMContentLoaded', function() {
  var settingsForm = document.getElementById('settingsForm');
  if (settingsForm) {
    settingsForm.addEventListener('submit', function(e) {
      e.preventDefault(); // Запобігаємо стандартній відправці форми
      
      // Показуємо повідомлення
      var message = document.createElement('div');
      message.style.cssText = 'position:fixed;top:50%;left:50%;transform:translate(-50%,-50%);background:#d4edda;border:2px solid #28a745;border-radius:8px;padding:30px;z-index:10000;text-align:center;box-shadow:0 4px 6px rgba(0,0,0,0.3);max-width:400px;width:90%;';
      message.innerHTML = '<h2 style="color:#155724;margin:0 0 15px 0;">✅ Settings Saved!</h2><p style="color:#155724;margin:10px 0;">Device will restart in 3 seconds...</p><p style="color:#155724;margin:10px 0;font-size:14px;">Please wait for the device to restart.</p>';
      
      // Додаємо затемнення фону
      var overlay = document.createElement('div');
      overlay.style.cssText = 'position:fixed;top:0;left:0;width:100%;height:100%;background:rgba(0,0,0,0.5);z-index:9999;';
      document.body.appendChild(overlay);
      document.body.appendChild(message);
      
      // Відправляємо форму через AJAX
      var formData = new FormData(settingsForm);
      fetch('/settings', {
        method: 'POST',
        body: formData
      }).then(function(response) {
        // Форма відправлена, повідомлення вже показано
        // Пристрій перезавантажиться через 3 секунди
      }).catch(function(error) {
        console.error('Error:', error);
      });
    });
  }
});

function showTab(n) {
  var tabs = document.querySelectorAll('.tab-content');
  var tabBtns = document.querySelectorAll('.tab');
  for (var i = 0; i < tabs.length; i++) {
    tabs[i].classList.remove('active');
    tabBtns[i].classList.remove('active');
  }
  tabs[n - 1].classList.add('active');
  tabBtns[n - 1].classList.add('active');
  if (n === 2) {
    loadBMSData();
  }
  if (n === 3) {
    loadClients();
  }
  if (n === 4) {
    loadStatus();
  }
}

function loadBMSData() {
  fetch('/api/data')
    .then(r => r.json())
    .then(data => {
      if (data.valid || data.voltage !== undefined) {
        document.getElementById('voltage').textContent = data.voltage + ' V';
        var curr = data.current;
        document.getElementById('current').textContent = curr.toFixed(2) + ' A';
        document.getElementById('current').className = 'data-value ' + (curr < 0 ? 'negative' : 'positive');
        var power = data.power || (data.voltage * data.current);
        document.getElementById('power').textContent = power.toFixed(2) + ' W';
        document.getElementById('power').className = 'data-value ' + (power < 0 ? 'negative' : 'positive');
        document.getElementById('soc').textContent = data.soc + ' %';
        document.getElementById('cycles').textContent = data.cycles;
        document.getElementById('powerTemp').textContent = data.powerTemp + ' °C';
        document.getElementById('boxTemp').textContent = data.boxTemp + ' °C';
        document.getElementById('batteryTemp').textContent = data.batteryTemp + ' °C';
        document.getElementById('numCells').textContent = data.numCells;
        document.getElementById('minCell').textContent = data.minCell.toFixed(3) + ' V';
        document.getElementById('maxCell').textContent = data.maxCell.toFixed(3) + ' V';
        document.getElementById('delta').textContent = data.delta.toFixed(3) + ' V';
        document.getElementById('charging').innerHTML = '<span class="status-badge ' + (data.charging ? 'on' : 'off') + '">' + (data.charging ? 'ON' : 'OFF') + '</span>';
        document.getElementById('discharging').innerHTML = '<span class="status-badge ' + (data.discharging ? 'on' : 'off') + '">' + (data.discharging ? 'ON' : 'OFF') + '</span>';
        document.getElementById('chargeEnabled').innerHTML = '<span class="status-badge ' + (data.chargeEnabled ? 'on' : 'off') + '">' + (data.chargeEnabled ? 'ON' : 'OFF') + '</span>';
        document.getElementById('dischargeEnabled').innerHTML = '<span class="status-badge ' + (data.dischargeEnabled ? 'on' : 'off') + '">' + (data.dischargeEnabled ? 'ON' : 'OFF') + '</span>';
      } else {
        document.getElementById('bmsDataContent').innerHTML = '<div class="warning-box"><p>No BMS data available</p></div>';
      }
    })
    .catch(e => {
      console.error('Error:', e);
    });
}

function loadClients() {
  fetch('/api/clients')
    .then(r => r.json())
    .then(data => {
      var html = '';
      if (data.clients && data.clients.length > 0) {
        html += '<div class="data-row"><span class="data-label">Connected:</span><span class="data-value">' + data.clients.length + '</span></div>';
        data.clients.forEach(function(c) {
          html += '<div class="data-row"><span class="data-label">' + c.ip + '</span><span class="data-value">' + c.requests + ' requests</span></div>';
        });
      } else {
        html += '<p>No clients connected</p>';
      }
      document.getElementById('clientsContent').innerHTML = html;
    })
    .catch(e => {
      console.error('Error:', e);
    });
}

function loadStatus() {
  fetch('/api/status')
    .then(r => r.json())
    .then(data => {
      var html = '';
      if (data.wifiConnected) {
        html += '<div class="data-row"><span class="data-label">WiFi Status:</span><span class="data-value" style="color:#28a745;">Connected</span></div>';
        html += '<div class="data-row"><span class="data-label">WiFi IP:</span><span class="data-value">' + data.wifiIP + '</span></div>';
        if (data.rssi) {
          html += '<div class="data-row"><span class="data-label">RSSI:</span><span class="data-value">' + data.rssi + ' dBm</span></div>';
        }
      } else {
        html += '<div class="data-row"><span class="data-label">WiFi Status:</span><span class="data-value" style="color:#dc3545;">Disconnected</span></div>';
      }
      if (data.apIP) {
        html += '<div class="data-row"><span class="data-label">AP IP:</span><span class="data-value">' + data.apIP + '</span></div>';
      }
      if (data.mdns) {
        html += '<div class="data-row"><span class="data-label">mDNS:</span><span class="data-value">' + data.mdns + '</span></div>';
      }
      if (data.bmsValid !== undefined) {
        html += '<div class="data-row"><span class="data-label">BMS Data:</span><span class="data-value" style="color:' + (data.bmsValid ? '#28a745' : '#dc3545') + ';">' + (data.bmsValid ? 'Valid' : 'Invalid') + '</span></div>';
      }
      if (data.clientsCount !== undefined) {
        html += '<div class="data-row"><span class="data-label">Clients:</span><span class="data-value">' + data.clientsCount + '</span></div>';
      }
      document.getElementById('statusContent').innerHTML = html;
    })
    .catch(e => {
      console.error('Error:', e);
    });
}

// Auto-refresh when tabs are active
setInterval(function() {
  if (document.getElementById('tab2') && document.getElementById('tab2').classList.contains('active')) {
    loadBMSData();
  }
}, 2000);

setInterval(function() {
  if (document.getElementById('tab3') && document.getElementById('tab3').classList.contains('active')) {
    loadClients();
  }
}, 5000);

setInterval(function() {
  if (document.getElementById('tab4') && document.getElementById('tab4').classList.contains('active')) {
    loadStatus();
  }
}, 5000);

