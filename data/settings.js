const COUNTER_TYPES = [
    {value: 0, label: 'Вода'},
    {value: 1, label: 'Электричество'},
    {value: 2, label: 'Газ'},
    {value: 3, label: 'Тепло'},
    {value: 4, label: 'Температура'}
];

const DEFAULT_WEIGHTS = {
    0: 10,
    1: 1600,
    2: 1,
    3: 1,
    4: 1
};

const DEFAULT_UNITS = {
    0: 'л/имп',
    1: 'имп/кВт·ч',
    2: 'л/имп',
    3: 'л/имп',
    4: '°C'
};

let currentSettings = null;
let scannedSensors = [];

function togglePassword(inputId, btn) {
    const input = document.getElementById(inputId);
    if (input.type === 'password') {
        input.type = 'text';
        btn.style.opacity = '1';
    } else {
        input.type = 'password';
        btn.style.opacity = '0.5';
    }
}

// Tabs
document.querySelectorAll('.tab').forEach(function(tab) {
    tab.addEventListener('click', function() {
        document.querySelectorAll('.tab').forEach(t => t.classList.remove('active'));
        document.querySelectorAll('.tab-content').forEach(t => t.classList.remove('active'));
        tab.classList.add('active');
        document.getElementById('tab-' + tab.dataset.tab).classList.add('active');
    });
});

async function loadSettings() {
    try {
        const resp = await fetch('/api/settings');
        currentSettings = await resp.json();
        // Filter to show only enabled counters in settings UI
        if (currentSettings.counters) {
            currentSettings.counters = currentSettings.counters.filter(c => c.enabled);
        }
        renderCounterSettings();
        renderWifiInfo();
        renderSystemInfo();

        // Fetch and display firmware version + time
        const statusResp = await fetch('/api/data');
        const status = await statusResp.json();
        const fwVersion = document.getElementById('fwVersion');
        if (fwVersion && status.firmware) {
            fwVersion.textContent = 'FW: ' + status.firmware;
        }
        const webVersion = document.getElementById('webVersion');
        if (webVersion && status.web) {
            webVersion.textContent = 'Web: ' + status.web;
        }
        const otaCurrentVersion = document.getElementById('otaCurrentVersion');
        if (otaCurrentVersion && status.firmware) {
            otaCurrentVersion.textContent = status.firmware;
        }
        const otaCurrentWebVersion = document.getElementById('otaCurrentWebVersion');
        if (otaCurrentWebVersion && status.web) {
            otaCurrentWebVersion.textContent = status.web;
        }
        const logoutBtn = document.getElementById('logoutBtn');
        if (logoutBtn && status.auth_required) {
            logoutBtn.style.display = 'inline';
        }
        const wifiMac = document.getElementById('wifiMac');
        if (wifiMac && status.mac) {
            wifiMac.textContent = status.mac;
        }
    } catch (e) {
        console.error('Settings load error:', e);
    }
}

document.getElementById('logoutBtn').addEventListener('click', async function() {
    await fetch('/api/logout', { method: 'POST' });
    window.location.href = '/login.html';
});

function renderCounterSettings() {
    const container = document.getElementById('counterSettings');
    if (!container || !currentSettings) return;

    container.innerHTML = '';

    currentSettings.counters.forEach(function(counter, i) {
        const card = document.createElement('div');
        card.className = 'counter-setting-card';

        let typeOptions = COUNTER_TYPES.map(t =>
            '<option value="' + t.value + '"' + (counter.type === t.value ? ' selected' : '') + '>' + t.label + '</option>'
        ).join('');

        const isTemp = counter.type === 4;
        const gpioHtml = isTemp
            ? '<div class="form-group"><label>Подключение</label><div style="padding:6px 0;color:#4a90d9;font-weight:500">DS18B20 → GPIO 10</div></div>'
            : '<div class="form-group"><label>GPIO пин</label><select class="counter-gpio-input" data-idx="' + i + '">' +
                [0,1,3,5,6,7].map(function(p) { return '<option value="' + p + '"' + (counter.gpio_pin === p ? ' selected' : '') + '>' + p + '</option>'; }).join('') +
              '</select></div>';
        const weightHtml = isTemp ? '' :
            '<div class="form-group">' +
                '<label>Вес импульса (<span class="weight-unit">' + DEFAULT_UNITS[counter.type] + '</span>)</label>' +
                '<input type="number" step="0.01" class="counter-weight-input" data-idx="' + i + '" value="' + counter.impulse_weight + '">' +
            '</div>';
        const valueHtml = isTemp ? '' :
            '<div class="form-group">' +
                '<label>Текущие показания</label>' +
                '<input type="number" step="0.001" class="counter-value-input" data-idx="' + i + '" value="' + counter.current_value + '">' +
            '</div>';
        const colorHtml = '<div class="form-group">' +
                '<label>Цвет на графике</label>' +
                '<input type="color" class="counter-color-input" data-idx="' + i + '" value="' + (counter.color || '#4a90d9') + '">' +
            '</div>';
        const formatHtml = isTemp ? '' :
            '<div class="form-group">' +
                '<label>Формат: цифр до/после запятой</label>' +
                '<div style="display:flex;gap:4px;align-items:center">' +
                    '<input type="number" min="1" max="10" class="counter-digits-before-input" data-idx="' + i + '" value="' + (counter.digits_before || 6) + '" style="width:70px" title="Цифр до запятой">.' +
                    '<input type="number" min="0" max="5" class="counter-digits-after-input" data-idx="' + i + '" value="' + (counter.digits_after || 3) + '" style="width:70px" title="Цифр после запятой">' +
                '</div>' +
            '</div>';

        card.innerHTML =
            '<h3>Счётчик ' + (i + 1) + ': <input type="text" class="counter-name-input" data-idx="' + i + '" value="' + counter.name + '" style="border:1px solid #ddd;padding:2px 8px;border-radius:4px;font-size:1em;width:200px">' +
            ' <label style="margin-left:16px;font-weight:normal"><input type="checkbox" class="counter-enabled-input" data-idx="' + i + '"' + (counter.enabled ? ' checked' : '') + '> Включён</label>' +
            ' <button class="btn btn-danger btn-remove-counter" data-idx="' + i + '" style="font-size:0.8em;padding:2px 8px;margin-left:8px">Удалить</button></h3>' +
            '<div class="form-row">' +
                '<div class="form-group">' +
                    '<label>Тип</label>' +
                    '<select class="counter-type-input" data-idx="' + i + '">' + typeOptions + '</select>' +
                '</div>' +
                weightHtml +
                gpioHtml +
                valueHtml +
                colorHtml +
                formatHtml +
            '</div>';

        container.appendChild(card);
    });

    // Update on type change — re-render card for temperature type
    document.querySelectorAll('.counter-type-input').forEach(function(sel) {
        sel.addEventListener('change', function() {
            const idx = this.dataset.idx;
            const type = parseInt(this.value);
            const card = this.closest('.counter-setting-card');
            const unitSpan = card.querySelector('.weight-unit');
            if (unitSpan) unitSpan.textContent = DEFAULT_UNITS[type];
            // Re-render to show/hide GPIO and weight fields
            if (currentSettings) {
                currentSettings.counters[idx].type = type;
                renderCounterSettings();
            }
        });
    });

    // Remove counter buttons
    document.querySelectorAll('.btn-remove-counter').forEach(function(btn) {
        btn.addEventListener('click', function() {
            const idx = parseInt(this.dataset.idx);
            if (currentSettings.counters.length <= 1) {
                alert('Нельзя удалить последний счётчик');
                return;
            }
            if (confirm('Удалить счётчик ' + (idx + 1) + '?')) {
                currentSettings.counters.splice(idx, 1);
                renderCounterSettings();
            }
        });
    });
}

// Add counter button
document.getElementById('addCounter').addEventListener('click', function() {
    if (!currentSettings) return;
    if (currentSettings.counters.length >= 6) {
        alert('Максимум 6 счётчиков');
        return;
    }
    // Find first available GPIO pin
    const usedPins = currentSettings.counters.map(c => c.gpio_pin);
    let newPin = 0;
    while (usedPins.includes(newPin) && newPin <= 10) newPin++;
    
    currentSettings.counters.push({
        name: 'Counter ' + (currentSettings.counters.length + 1),
        type: 0,
        gpio_pin: newPin,
        impulse_weight: 10,
        current_value: 0,
        enabled: true
    });
    renderCounterSettings();
});

document.getElementById('saveCounters').addEventListener('click', async function() {
    if (!currentSettings) return;

    const counters = [];
    document.querySelectorAll('.counter-name-input').forEach(function(input, i) {
        const card = input.closest('.counter-setting-card');
        const colorInput = card.querySelector('.counter-color-input');
        const dbInput = card.querySelector('.counter-digits-before-input');
        const daInput = card.querySelector('.counter-digits-after-input');
        counters.push({
            name: input.value,
            type: parseInt(card.querySelector('.counter-type-input').value),
            gpio_pin: parseInt(card.querySelector('.counter-gpio-input').value),
            impulse_weight: parseFloat(card.querySelector('.counter-weight-input').value),
            current_value: parseFloat(card.querySelector('.counter-value-input').value),
            enabled: card.querySelector('.counter-enabled-input').checked,
            color: colorInput ? colorInput.value : '#4a90d9',
            digits_before: dbInput ? parseInt(dbInput.value) : 6,
            digits_after: daInput ? parseInt(daInput.value) : 3
        });
    });

    try {
        const resp = await fetch('/api/settings', {
            method: 'POST',
            headers: {'Content-Type': 'application/json'},
            body: JSON.stringify({counters: counters})
        });
        const status = document.getElementById('saveCountersStatus');
        if (resp.ok) {
            // Update currentSettings.counters to reflect saved state
            currentSettings.counters = counters;
            status.textContent = 'Сохранено!';
            status.style.color = '#5cb85c';
        } else {
            status.textContent = 'Ошибка';
            status.style.color = '#d9534f';
        }
        setTimeout(function() { status.textContent = ''; }, 3000);
    } catch (e) {
        console.error('Save error:', e);
    }
});

// Reset counters
document.getElementById('resetCounters').addEventListener('click', async function() {
    if (!confirm('Сбросить все настройки счётчиков? Это действие нельзя отменить.')) return;
    
    const status = document.getElementById('saveCountersStatus');
    try {
        const resp = await fetch('/api/settings', {
            method: 'POST',
            headers: {'Content-Type': 'application/json'},
            body: JSON.stringify({reset_counters: true})
        });
        if (resp.ok) {
            status.textContent = 'Счётчики сброшены!';
            status.style.color = '#5cb85c';
            // Reload settings
            await loadSettings();
        } else {
            status.textContent = 'Ошибка сброса';
            status.style.color = '#d9534f';
        }
        setTimeout(function() { status.textContent = ''; }, 3000);
    } catch (e) {
        console.error('Reset error:', e);
        status.textContent = 'Ошибка соединения';
        status.style.color = '#d9534f';
    }
});

// WiFi
function renderWifiInfo() {
    if (!currentSettings) return;
    document.getElementById('currentSSID').textContent = currentSettings.wifi_ssid || 'не подключено';
    document.getElementById('wifiMode').textContent = currentSettings.ap_mode ? 'Точка доступа (AP)' : 'Клиент (STA)';
}

document.getElementById('scanWifi').addEventListener('click', async function() {
    const list = document.getElementById('wifiList');
    const btn = document.getElementById('scanWifi');
    list.innerHTML = '<p>Сканирование...</p>';
    btn.disabled = true;
    btn.textContent = 'Сканирование...';

    async function pollScan() {
        try {
            const resp = await fetch('/api/wifi/scan');
            const data = await resp.json();

            if (data.status === 'scanning') {
                // Still scanning, poll again in 500ms
                setTimeout(pollScan, 500);
                return;
            }

            // Got results
            if (data.networks && data.networks.length > 0) {
                list.innerHTML = '';
                data.networks.forEach(function(net) {
                    const div = document.createElement('div');
                    div.className = 'wifi-item';
                    const rssi = net.rssi;
                    let quality = rssi > -50 ? 'Отличный' : rssi > -60 ? 'Хороший' : rssi > -70 ? 'Средний' : 'Слабый';
                    div.innerHTML =
                        '<span class="wifi-ssid">' + net.ssid + '</span>' +
                        '<span class="wifi-rssi">' + quality + ' (' + rssi + ' dBm)</span>' +
                        (net.encryption ? '<span class="wifi-encrypted">&#x1F512;</span>' : '');
                    div.addEventListener('click', function() {
                        document.getElementById('wifiSSID').value = net.ssid;
                        document.getElementById('wifiPassword').focus();
                    });
                    list.appendChild(div);
                });
            } else {
                list.innerHTML = '<p>Сети не найдены</p>';
            }
        } catch (e) {
            list.innerHTML = '<p>Ошибка сканирования</p>';
        }

        btn.disabled = false;
        btn.textContent = 'Сканировать сети';
    }

    pollScan();
});

document.getElementById('wifiForm').addEventListener('submit', async function(e) {
    e.preventDefault();
    const ssid = document.getElementById('wifiSSID').value;
    const password = document.getElementById('wifiPassword').value;
    const status = document.getElementById('wifiStatus');

    status.textContent = 'Подключение...';
    status.style.color = '#4a90d9';

    try {
        const resp = await fetch('/api/wifi/connect', {
            method: 'POST',
            headers: {'Content-Type': 'application/json'},
            body: JSON.stringify({ssid: ssid, password: password})
        });
        if (resp.ok) {
            status.textContent = 'Подключено! Страница перезагрузится через 5 сек...';
            status.style.color = '#5cb85c';
            setTimeout(function() { window.location.reload(); }, 5000);
        } else {
            status.textContent = 'Ошибка подключения';
            status.style.color = '#d9534f';
        }
    } catch (e) {
        status.textContent = 'Ошибка соединения';
        status.style.color = '#d9534f';
    }
});

document.getElementById('testWifi').addEventListener('click', async function() {
    const ssid = document.getElementById('wifiSSID').value;
    const password = document.getElementById('wifiPassword').value;
    const status = document.getElementById('wifiStatus');
    const testResult = document.getElementById('wifiTestResult');
    const testMsg = document.getElementById('wifiTestMsg');
    const testConnectBtn = document.getElementById('wifiTestConnect');

    if (!ssid) {
        status.textContent = 'Введите SSID';
        status.style.color = '#d9534f';
        return;
    }

    status.textContent = 'Тестирование...';
    status.style.color = '#4a90d9';
    testResult.style.display = 'none';
    testConnectBtn.style.display = 'none';

    try {
        await fetch('/api/wifi/test', {
            method: 'POST',
            headers: {'Content-Type': 'application/json'},
            body: JSON.stringify({ssid: ssid, password: password})
        });

        // Poll for result — device will disconnect AP during test, keep polling until result or timeout
        let attempts = 0;
        const maxAttempts = 60;  // 30 seconds total
        const pollInterval = setInterval(async function() {
            attempts++;
            try {
                const resp = await fetch('/api/wifi/test/result');
                const data = await resp.json();

                if (data.status === 'testing') {
                    if (attempts > maxAttempts) {
                        clearInterval(pollInterval);
                        status.textContent = 'Таймаут теста';
                        status.style.color = '#d9534f';
                    }
                    return;
                }

                clearInterval(pollInterval);
                testResult.style.display = 'block';

                if (data.success) {
                    testMsg.innerHTML = '<strong style="color:#5cb85c">Подключение успешно!</strong><br>Получен IP: <strong>' + data.ip + '</strong><br><small>Нажмите «Подключиться» — устройство подключится к сети, и браузер <strong>автоматически перейдёт</strong> на <strong>' + data.ip + '</strong> (отсчёт 3 секунды). Переходить вручную не нужно.</small>';
                    testConnectBtn.style.display = 'inline-block';
                    testConnectBtn.onclick = function() {
                        if (confirm('Устройство подключится к сети "' + ssid + '".\nБраузер автоматически перейдёт на ' + data.ip + ' (отсчёт 3 → 0).\n\nПродолжить?')) {
                            fetch('/api/wifi/connect', {
                                method: 'POST',
                                headers: {'Content-Type': 'application/json'},
                                body: JSON.stringify({ssid: ssid, password: password})
                            });
                            testConnectBtn.style.display = 'none';
                            const target = 'http://' + data.ip;
                            let left = 3;
                            testMsg.innerHTML = '<strong style="color:#5cb85c">Подключаюсь к сети...</strong><br>Автоматический переход на <strong>' + data.ip + '</strong> через <strong><span id="redirectCountdown">3</span></strong> с';
                            const countdown = setInterval(function() {
                                left--;
                                const el = document.getElementById('redirectCountdown');
                                if (el) el.textContent = String(left);
                                if (left <= 0) {
                                    clearInterval(countdown);
                                    setTimeout(function() { window.location.href = target; }, 500);
                                }
                            }, 1000);
                        }
                    };
                    status.textContent = '';
                } else {
                    const errors = {
                        'wrong password': 'неверный пароль',
                        'network not found': 'сеть не найдена',
                        'connection timeout': 'таймаут подключения'
                    };
                    const errMsg = errors[data.error] || data.error || 'не удалось подключиться';
                    testMsg.innerHTML = '<strong style="color:#d9534f">Ошибка:</strong> ' + errMsg;
                    status.textContent = '';
                }
            } catch (e) {
                // Connection lost during test — device is switching WiFi, keep polling
                if (attempts > maxAttempts) {
                    clearInterval(pollInterval);
                    status.textContent = 'Таймаут: устройство не вернулось в AP режим';
                    status.style.color = '#d9534f';
                }
            }
        }, 500);
    } catch (e) {
        status.textContent = 'Ошибка соединения';
        status.style.color = '#d9534f';
    }
});

// Sensors
async function loadSensors() {
    try {
        const resp = await fetch('/api/sensors');
        const data = await resp.json();
        scannedSensors = data.sensors || [];
        renderSensorBindings();
    } catch (e) {
        console.error('Sensors load error:', e);
    }
}

function renderSensorBindings() {
    const container = document.getElementById('sensorBindings');
    if (!container) return;

    container.innerHTML = '';

    if (scannedSensors.length === 0) {
        container.innerHTML = '<p>Датчики не обнаружены. Нажмите "Сканировать датчики".</p>';
        return;
    }

    // All enabled counters available for binding
    let allCounters = [];
    if (currentSettings && currentSettings.counters) {
        currentSettings.counters.forEach(function(counter, c) {
            if (counter.enabled) {
                allCounters.push({index: c, name: counter.name});
            }
        });
    }

    scannedSensors.forEach(function(sensor, i) {
        const div = document.createElement('div');
        div.className = 'counter-setting-card';

        let options = '<option value="-1">Не привязан</option>';
        allCounters.forEach(function(tc) {
            const sel = sensor.bound_to === tc.index ? ' selected' : '';
            options += '<option value="' + tc.index + '"' + sel + '>' + tc.name + '</option>';
        });

        const bindHtml = allCounters.length > 0
            ? '<div class="form-group"><label>Привязать к счётчику</label><select class="sensor-binding-select" data-sensor-id="' + sensor.id + '">' + options + '</select></div>'
            : '<div class="form-group"><label>Привязка</label><div style="padding:6px 0;color:#999">Включите хотя бы один счётчик</div></div>';

        div.innerHTML =
            '<div class="form-row">' +
                '<div class="form-group">' +
                    '<label>Серийный номер</label>' +
                    '<input type="text" value="' + sensor.id + '" readonly style="font-family:monospace">' +
                '</div>' +
                bindHtml +
                '<div class="form-group">' +
                    '<label>Температура</label>' +
                    '<span style="font-size:1.2em;font-weight:600;color:#4a90d9">' +
                        (sensor.valid && sensor.temperature !== null ? sensor.temperature.toFixed(1) + ' °C' : '--') +
                    '</span>' +
                '</div>' +
            '</div>';

        container.appendChild(div);
    });
}

document.getElementById('scanSensors').addEventListener('click', loadSensors);

document.getElementById('saveSensors').addEventListener('click', async function() {
    const bindings = [];
    document.querySelectorAll('.sensor-binding-select').forEach(function(sel) {
        bindings.push({
            sensor_id: sel.dataset.sensorId,
            counter_index: parseInt(sel.value)
        });
    });

    try {
        const resp = await fetch('/api/settings', {
            method: 'POST',
            headers: {'Content-Type': 'application/json'},
            body: JSON.stringify({sensor_bindings: bindings})
        });
        const status = document.getElementById('saveSensorsStatus');
        if (resp.ok) {
            status.textContent = 'Сохранено!';
            status.style.color = '#5cb85c';
        } else {
            status.textContent = 'Ошибка';
            status.style.color = '#d9534f';
        }
        setTimeout(function() { status.textContent = ''; }, 3000);
    } catch (e) {
        console.error('Save error:', e);
    }
});

// Security
document.getElementById('securityForm').addEventListener('submit', async function(e) {
    e.preventDefault();
    const errEl = document.getElementById('securityError');
    const statusEl = document.getElementById('securityStatus');
    errEl.style.display = 'none';

    const newLogin = document.getElementById('newLogin').value;
    const newPwd = document.getElementById('newPassword').value;
    const confirmPwd = document.getElementById('confirmPassword').value;

    if (newPwd && newPwd !== confirmPwd) {
        errEl.textContent = 'Пароли не совпадают';
        errEl.style.display = 'block';
        return;
    }

    const payload = {};
    if (newLogin) payload.login = newLogin;
    if (newPwd) payload.password = newPwd;

    if (Object.keys(payload).length === 0) {
        errEl.textContent = 'Нечего сохранять';
        errEl.style.display = 'block';
        return;
    }

    try {
        const resp = await fetch('/api/settings', {
            method: 'POST',
            headers: {'Content-Type': 'application/json'},
            body: JSON.stringify(payload)
        });
        if (resp.ok) {
            statusEl.textContent = 'Сохранено!';
            statusEl.style.color = '#5cb85c';
            document.getElementById('newPassword').value = '';
            document.getElementById('confirmPassword').value = '';
        } else {
            statusEl.textContent = 'Ошибка';
            statusEl.style.color = '#d9534f';
        }
        setTimeout(function() { statusEl.textContent = ''; }, 3000);
    } catch (e) {
        statusEl.textContent = 'Ошибка соединения';
        statusEl.style.color = '#d9534f';
    }
});

// System
function renderSystemInfo() {
    const container = document.getElementById('systemInfo');
    if (!container) return;

    container.innerHTML =
        '<p><strong>История записей:</strong> <span id="histCount">загрузка...</span></p>' +
        '<p><strong>Интервал записи:</strong> <span id="histIntervalDisplay">загрузка...</span> сек</p>';

    if (currentSettings) {
        document.getElementById('histInterval').value = currentSettings.history_interval || 300;
        document.getElementById('histIntervalDisplay').textContent = currentSettings.history_interval || 300;
        document.getElementById('ntpServer').value = currentSettings.ntp_server || 'pool.ntp.org';
        document.getElementById('ntpInterval').value = currentSettings.ntp_interval || 60;
        document.getElementById('ntpOffset').value = currentSettings.ntp_offset !== undefined ? currentSettings.ntp_offset : 0;
    }
}

document.getElementById('saveSystem').addEventListener('click', async function() {
    const interval = parseInt(document.getElementById('histInterval').value);
    const ntpServer = document.getElementById('ntpServer').value.trim();
    const ntpInterval = parseInt(document.getElementById('ntpInterval').value);
    const ntpOffset = parseInt(document.getElementById('ntpOffset').value);
    const status = document.getElementById('systemStatus');

    try {
        const resp = await fetch('/api/settings', {
            method: 'POST',
            headers: {'Content-Type': 'application/json'},
            body: JSON.stringify({
                history_interval: interval,
                ntp_server: ntpServer || 'pool.ntp.org',
                ntp_interval: ntpInterval || 60,
                ntp_offset: isNaN(ntpOffset) ? 25200 : ntpOffset
            })
        });
        if (resp.ok) {
            status.textContent = 'Сохранено!';
            status.style.color = '#5cb85c';
        } else {
            status.textContent = 'Ошибка';
            status.style.color = '#d9534f';
        }
        setTimeout(function() { status.textContent = ''; }, 3000);
    } catch (e) {
        status.textContent = 'Ошибка';
        status.style.color = '#d9534f';
    }
});

document.getElementById('clearHistory').addEventListener('click', async function() {
    const period = document.getElementById('clearHistoryPeriod');
    const hours = period ? parseInt(period.value, 10) : 0;
    const what = hours === 0
        ? 'Всю историю показаний'
        : 'Записи ' + period.options[period.selectedIndex].text.toLowerCase();
    if (!confirm('Удалить: ' + what + '?')) return;

    const status = document.getElementById('systemStatus');
    status.textContent = 'Очистка...';
    status.style.color = '#f0ad4e';
    try {
        const resp = await fetch('/api/history/clear?hours=' + hours, { method: 'POST' });
        if (resp.ok) {
            const data = await resp.json();
            status.textContent = 'Удалено записей: ' + data.removed + ', осталось: ' + data.remaining;
            status.style.color = '#5cb85c';
        } else {
            status.textContent = 'Ошибка очистки';
            status.style.color = '#d9534f';
        }
        setTimeout(function() { status.textContent = ''; }, 5000);
    } catch (e) {
        console.error('Clear error:', e);
        status.textContent = 'Ошибка очистки';
        status.style.color = '#d9534f';
    }
});

document.getElementById('rebootDevice').addEventListener('click', async function() {
    if (!confirm('Перезагрузить устройство?')) return;

    const status = document.getElementById('rebootStatus');
    status.textContent = 'Перезагрузка...';
    status.style.color = '#f0ad4e';
    try {
        const resp = await fetch('/api/system/reboot', { method: 'POST' });
        if (resp.ok) {
            status.textContent = 'Перезагрузка... Подождите 30 секунд';
            status.style.color = '#5cb85c';
            setTimeout(function() { window.location.href = '/'; }, 30000);
        } else {
            status.textContent = 'Ошибка перезагрузки';
        }
    } catch (e) {
        status.textContent = 'Ошибка соединения';
    }
});

document.getElementById('factoryReset').addEventListener('click', async function() {
    if (!confirm('Сбросить ВСЕ настройки к заводским? Устройство перезагрузится.')) return;
    if (!confirm('Вы уверены? Все настройки WiFi, счётчики и авторизация будут удалены!')) return;

    const status = document.getElementById('resetStatus');
    status.textContent = 'Сброс...';
    status.style.color = '#d9534f';
    try {
        const resp = await fetch('/api/system/reset', { method: 'POST' });
        if (resp.ok) {
            status.textContent = 'Сброс выполнен. Перезагрузка...';
            status.style.color = '#5cb85c';
            setTimeout(function() { window.location.href = '/'; }, 15000);
        } else {
            status.textContent = 'Ошибка сброса';
        }
    } catch (e) {
        status.textContent = 'Ошибка соединения';
    }
});

document.getElementById('ntpSync').addEventListener('click', async function() {
    const status = document.getElementById('ntpSyncStatus');
    status.textContent = 'Синхронизация...';
    status.style.color = '#4a90d9';
    try {
        const resp = await fetch('/api/ntp/sync', { method: 'POST' });
        const data = await resp.json();
        if (data.success) {
            status.textContent = 'Синхронизировано: ' + data.time;
            status.style.color = '#5cb85c';
            updateDeviceTime();
        } else {
            status.textContent = 'Ошибка: ' + (data.error || 'не удалось');
            status.style.color = '#d9534f';
        }
    } catch (e) {
        status.textContent = 'Ошибка соединения';
        status.style.color = '#d9534f';
    }
    setTimeout(function() { status.textContent = ''; }, 5000);
});

// Update device time in header
function updateDeviceTime() {
    fetch('/api/data').then(function(r) { return r.json(); }).then(function(data) {
        const el = document.getElementById('deviceTime');
        if (el && data.time && data.time !== 'N/A') {
            el.textContent = data.time;
            el.style.display = 'inline';
        } else if (el) {
            el.style.display = 'none';
        }
    }).catch(function() {});
}
setInterval(updateDeviceTime, 30000);
updateDeviceTime();

// OTA — combined firmware + filesystem upload
function updateOtaButtonText() {
    const btn = document.getElementById('otaUpload');
    const hasFw = document.getElementById('otaFwFile').files.length > 0;
    const hasFs = document.getElementById('otaFsFile').files.length > 0;
    if (hasFw && hasFs) {
        btn.textContent = 'Загрузить оба и перезагрузить';
    } else if (hasFw || hasFs) {
        btn.textContent = 'Обновить и перезагрузить';
    } else {
        btn.textContent = 'Обновить и перезагрузить';
    }
}
document.getElementById('otaFwFile').addEventListener('change', updateOtaButtonText);
document.getElementById('otaFsFile').addEventListener('change', updateOtaButtonText);

document.getElementById('otaUpload').addEventListener('click', async function() {
    const fwInput = document.getElementById('otaFwFile');
    const fsInput = document.getElementById('otaFsFile');
    const status = document.getElementById('otaStatus');
    const progress = document.getElementById('otaProgress');
    const progressBar = document.getElementById('otaProgressBar');
    const progressText = document.getElementById('otaProgressText');
    const btn = document.getElementById('otaUpload');

    const hasFw = fwInput.files.length > 0;
    const hasFs = fsInput.files.length > 0;

    if (!hasFw && !hasFs) {
        status.textContent = 'Выберите хотя бы один файл';
        status.style.color = '#d9534f';
        return;
    }

    let msg = 'Начать обновление';
    if (hasFw && hasFs) msg += ' прошивки и веб-интерфейса';
    else if (hasFw) msg += ' прошивки';
    else msg += ' веб-интерфейса';
    msg += '? Не отключайте питание!';

    if (!confirm(msg)) return;

    btn.disabled = true;
    status.textContent = '';
    progress.style.display = 'block';
    progressBar.style.width = '0%';
    progressBar.style.background = '#4a90d9';

    function uploadFile(path, file, label, port) {
        return new Promise(function(resolve, reject) {
            progressText.textContent = label + ': ' + file.name + ' (' + (file.size / 1024).toFixed(0) + ' КБ)...';
            progressBar.style.width = '0%';

            const formData = new FormData();
            formData.append('file', file);

            const url = 'http://' + window.location.hostname + ':' + port + path + '?size=' + file.size;
            const xhr = new XMLHttpRequest();
            xhr.open('POST', url, true);

            xhr.upload.onprogress = function(e) {
                if (e.lengthComputable) {
                    const pct = Math.round((e.loaded / e.total) * 100);
                    progressBar.style.width = pct + '%';
                    progressText.textContent = label + ': ' + pct + '% (' + (e.loaded / 1024).toFixed(0) + ' / ' + (e.total / 1024).toFixed(0) + ' КБ)';
                }
            };

            xhr.onload = function() {
                if (xhr.status === 200) {
                    resolve();
                } else if (xhr.status === 401) {
                    reject(new Error('Ошибка авторизации. Войдите в систему.'));
                } else {
                    let errMsg = 'Ошибка ' + xhr.status;
                    try { errMsg = JSON.parse(xhr.responseText).error || errMsg; } catch(e) {}
                    reject(new Error(label + ': ' + errMsg));
                }
            };

            xhr.onerror = function() { reject(new Error(label + ': ошибка соединения. Проверьте WiFi.')); };
            xhr.ontimeout = function() { reject(new Error(label + ': таймаут соединения')); };
            xhr.timeout = 300000; // 5 minutes timeout
            xhr.send(formData);
        });
    }

    try {
        // Step 0: Enable OTA server temporarily
        btn.textContent = 'Включение OTA...';
        const enableResp = await fetch('/api/ota/enable', { method: 'POST' });
        if (!enableResp.ok) {
            throw new Error('Не удалось включить OTA сервер');
        }

        // Step 1: firmware (reboots after)
        if (hasFw) {
            btn.textContent = 'Загрузка прошивки...';
            await uploadFile('/firmware', fwInput.files[0], 'Прошивка', 8080);
            progressBar.style.background = '#3fb950';
            progressText.textContent = 'Прошивка загружена ✓ Ожидание перезагрузки...';
            
            // Wait for device to reboot
            await new Promise(resolve => setTimeout(resolve, 15000));
            
            // Re-enable OTA server after reboot
            btn.textContent = 'Включение OTA...';
            progressText.textContent = 'Переподключение к OTA серверу...';
            let retries = 0;
            while (retries < 10) {
                try {
                    const resp = await fetch('/api/ota/enable', { method: 'POST' });
                    if (resp.ok) break;
                } catch (e) {
                    // Device not ready yet
                }
                await new Promise(resolve => setTimeout(resolve, 3000));
                retries++;
            }
            if (retries >= 10) {
                throw new Error('Не удалось переподключиться к OTA серверу после перезагрузки');
            }
        }

        // Step 2: filesystem (reboots after)
        if (hasFs) {
            btn.textContent = 'Загрузка веб-интерфейса...';
            await uploadFile('/filesystem', fsInput.files[0], 'Веб-интерфейс', 8080);
        }

        // Success
        progressBar.style.width = '100%';
        progressBar.style.background = '#3fb950';
        progressText.textContent = 'Обновление успешно! Перезагрузка...';
        status.textContent = 'Устройство перезагружается...';
        status.style.color = '#3fb950';
        
        // Auto-reload page after device reboots
        setTimeout(function() {
            progressText.textContent = 'Перезагрузка страницы...';
            window.location.reload();
        }, 10000); // Wait 10 seconds for device to reboot

    } catch (e) {
        progressText.textContent = e.message;
        progressBar.style.background = '#d9534f';
        status.textContent = e.message;
        status.style.color = '#d9534f';
        btn.disabled = false;
        updateOtaButtonText();
    }
});

// Load on page ready
document.addEventListener('DOMContentLoaded', function() {
    loadSettings();
    loadSensors();
});
