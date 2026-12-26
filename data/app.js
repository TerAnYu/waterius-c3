// Format value based on counter settings
function formatValue(val, type, digitsBefore, digitsAfter) {
    if (type === 1) return val.toFixed(2); // electro kWh
    if (type === 4) return val.toFixed(1); // temperature
    // Water, gas, heat - use configurable format
    const db = digitsBefore || 6;
    const da = digitsAfter !== undefined ? digitsAfter : 3;
    const fixed = val.toFixed(da);
    const parts = fixed.split('.');
    const intPart = parts[0].padStart(db, '0');
    return da > 0 ? intPart + '.' + parts[1] : intPart;
}

const TYPE_UNITS = ['m³', 'kWh', 'm³', 'Gcal', '°C'];

// Counter type colors (configurable)
const COUNTER_COLORS = ['#4a90d9', '#d9534f', '#5cb85c', '#f0ad4e', '#5bc0de', '#9b59b6'];
const TEMP_COLORS = ['#2980b9', '#c0392b', '#27ae60', '#d35400', '#16a085', '#8e44ad'];

// Chart state for interactivity
let chartState = null;

// Chart drawing with interactivity
function drawChart(canvas, historyData, counterNames, enabledCounters, sensorBindings, customColors) {
    const ctx = canvas.getContext('2d');
    const W = canvas.width;
    const H = canvas.height;
    const pad = {top: 30, right: 20, bottom: 80, left: 60};

    ctx.clearRect(0, 0, W, H);

    if (!historyData || historyData.length === 0) {
        ctx.fillStyle = '#999';
        ctx.font = '14px sans-serif';
        ctx.textAlign = 'center';
        ctx.fillText('Нет данных за выбранный период', W / 2, H / 2);
        chartState = null;
        return;
    }

    const colors = (customColors && customColors.length > 0) ? customColors : COUNTER_COLORS;
    const plotW = W - pad.left - pad.right;
    const plotH = H - pad.top - pad.bottom;

    // Build list of channels to draw (only enabled counters)
    const channels = [];
    for (let c = 0; c < counterNames.length; c++) {
        if (enabledCounters && !enabledCounters[c]) continue;
        channels.push(c);
    }
    
    if (channels.length === 0) {
        ctx.fillStyle = '#999';
        ctx.font = '14px sans-serif';
        ctx.textAlign = 'center';
        ctx.fillText('Нет включённых счётчиков', W / 2, H / 2);
        return;
    }

    // Build map: counter_index -> binding_index (for temperature)
    const counterToBinding = {};
    if (sensorBindings) {
        sensorBindings.forEach(function(b, idx) {
            if (b && b.counter_index >= 0) {
                counterToBinding[b.counter_index] = idx;
            }
        });
    }

    // Initialize chart state for interactivity
    chartState = {
        canvas: canvas,
        data: historyData,
        channels: channels,
        counterNames: counterNames,
        counterToBinding: counterToBinding,
        pad: pad,
        plotW: plotW,
        plotH: plotH,
        colors: colors,
        points: [] // Store point positions for tooltip
    };

    // Calculate per-channel min/max for stacked display
    // Each channel gets its own horizontal band to show growth clearly
    const channelScales = {};
    const numChannels = channels.length;
    const bandHeight = plotH / numChannels; // Height of each channel's band

    channels.forEach(function(c, idx) {
        let min = Infinity, max = -Infinity;
        historyData.forEach(function(r) {
            const v = r.v[c];
            if (v !== null && v !== undefined) {
                if (v < min) min = v;
                if (v > max) max = v;
            }
        });
        if (min === Infinity) { min = 0; max = 1; }
        const range = max - min || 1;
        // Each channel occupies a band from top to bottom
        // Channel 0 is at top, channel N-1 is at bottom
        const bandTop = pad.top + idx * bandHeight;
        const bandBottom = pad.top + (idx + 1) * bandHeight;

        // Temperature scale for this channel's band (dashed temp line).
        // t[] is indexed by COUNTER index.
        let tMin = Infinity, tMax = -Infinity;
        historyData.forEach(function(r) {
            const t = r.t && r.t[c];
            if (t !== null && t !== undefined && t > -100) {
                if (t < tMin) tMin = t;
                if (t > tMax) tMax = t;
            }
        });
        if (tMin === Infinity) { tMin = 0; tMax = 1; }
        const tSpan = (tMax - tMin) || 1;

        channelScales[c] = {
            min: min,
            max: max + range * 0.1,
            range: range * 1.1 || 1,
            bandTop: bandTop,
            bandBottom: bandBottom,
            bandHeight: bandHeight,
            tMin: tMin - tSpan * 0.1,
            tRange: tSpan * 1.2
        };
    });

    // Store Y scales for tooltip
    chartState.channelScales = channelScales;

    // Draw grid
    ctx.strokeStyle = '#e0e0e0';
    ctx.lineWidth = 1;
    ctx.setLineDash([2, 4]);
    for (let i = 0; i <= 4; i++) {
        const y = pad.top + (i / 4) * plotH;
        ctx.beginPath();
        ctx.moveTo(pad.left, y);
        ctx.lineTo(pad.left + plotW, y);
        ctx.stroke();
    }
    ctx.setLineDash([]);

    // Draw X axis (time) labels
    ctx.textAlign = 'center';
    ctx.fillStyle = '#666';
    ctx.font = '11px sans-serif';
    const timeLabels = 5;
    for (let i = 0; i <= timeLabels; i++) {
        const idx = Math.floor((i / timeLabels) * (historyData.length - 1));
        const r = historyData[idx];
        if (!r) continue;
        const x = pad.left + (idx / (historyData.length - 1 || 1)) * plotW;
        const d = new Date(r.ts * 1000);
        const label = d.getHours().toString().padStart(2, '0') + ':' + d.getMinutes().toString().padStart(2, '0');
        ctx.fillText(label, x, pad.top + plotH + 15);
    }

    // Draw each channel in its own band
    channels.forEach(function(c, colorIdx) {
        const color = colors[c] || COUNTER_COLORS[colorIdx % COUNTER_COLORS.length];
        const scale = channelScales[c];

        // Draw line within channel's band
        ctx.beginPath();
        ctx.strokeStyle = color;
        ctx.lineWidth = 2;
        let started = false;

        historyData.forEach(function(r, idx) {
            const v = r.v[c];
            if (v === null || v === undefined) return;
            const x = pad.left + (idx / (historyData.length - 1 || 1)) * plotW;
            // Normalize within band: 0 at bottom of band, 1 at top of band
            const normalized = (v - scale.min) / scale.range;
            const y = scale.bandBottom - normalized * scale.bandHeight;
            
            // Store point for tooltip
            chartState.points.push({
                x: x, y: y,
                channel: c,
                value: v,
                timestamp: r.ts,
                color: color,
                name: counterNames[c] || ('Канал ' + (c + 1)),
                isTemp: false
            });

            if (!started) { ctx.moveTo(x, y); started = true; }
            else ctx.lineTo(x, y);
        });
        ctx.stroke();

        // Draw temperature if binding exists
        const bindingIdx = counterToBinding[c];
        if (bindingIdx !== undefined) {
            const tempColor = TEMP_COLORS[colorIdx % TEMP_COLORS.length];
            ctx.beginPath();
            ctx.strokeStyle = tempColor;
            ctx.lineWidth = 1.5;
            ctx.setLineDash([5, 3]);
            started = false;

            historyData.forEach(function(r, idx) {
                // t[] is indexed by COUNTER (firmware writes temperatures[counter]),
                // bindingIdx is only the "has sensor" flag
                const t = r.t && r.t[c];
                if (t === null || t === undefined || t <= -100) return;
                const x = pad.left + (idx / (historyData.length - 1 || 1)) * plotW;
                // Map temperature into this channel's own band
                const y = scale.bandBottom - ((t - scale.tMin) / scale.tRange) * scale.bandHeight;

                chartState.points.push({
                    x: x, y: y,
                    channel: c,
                    value: t,
                    timestamp: r.ts,
                    color: tempColor,
                    name: 'T: ' + (counterNames[c] || ('Канал ' + (c + 1))),
                    isTemp: true
                });

                if (!started) { ctx.moveTo(x, y); started = true; }
                else ctx.lineTo(x, y);
            });
            ctx.stroke();
            ctx.setLineDash([]);
        }
    });

    // Draw legend at bottom
    let legendX = pad.left;
    const legendY = H - 30;
    ctx.font = '12px sans-serif';
    ctx.textAlign = 'left';

    channels.forEach(function(c, colorIdx) {
        const color = colors[c] || COUNTER_COLORS[colorIdx % COUNTER_COLORS.length];
        const scale = channelScales[c];

        // Color box
        ctx.fillStyle = color;
        ctx.fillRect(legendX, legendY - 8, 12, 12);

        // Name and actual range
        ctx.fillStyle = '#333';
        const name = counterNames[c] || ('Канал ' + (c + 1));
        const rangeText = name + ' (' + scale.min.toFixed(1) + '...' + scale.max.toFixed(1) + ')';
        ctx.fillText(rangeText, legendX + 16, legendY + 2);
        legendX += ctx.measureText(rangeText).width + 30;

        // Temperature legend if exists
        const bindingIdx = counterToBinding[c];
        if (bindingIdx !== undefined) {
            const tempColor = TEMP_COLORS[colorIdx % TEMP_COLORS.length];
            ctx.strokeStyle = tempColor;
            ctx.lineWidth = 2;
            ctx.setLineDash([3, 2]);
            ctx.beginPath();
            ctx.moveTo(legendX, legendY - 2);
            ctx.lineTo(legendX + 12, legendY - 2);
            ctx.stroke();
            ctx.setLineDash([]);
            
            ctx.fillStyle = '#333';
            const tempName = 'T: ' + (counterNames[c] || ('Канал ' + (c + 1)));
            ctx.fillText(tempName, legendX + 16, legendY + 2);
            legendX += ctx.measureText(tempName).width + 30;
        }
    });

    // Setup mouse event handler
    canvas.onmousemove = handleChartMouseMove;
    canvas.onmouseout = handleChartMouseOut;
}

function handleChartMouseMove(e) {
    if (!chartState) return;
    
    const canvas = chartState.canvas;
    const ctx = canvas.getContext('2d');
    const rect = canvas.getBoundingClientRect();
    const mouseX = e.clientX - rect.left;
    const mouseY = e.clientY - rect.top;

    // Find nearest point
    let nearestPoint = null;
    let nearestDist = Infinity;

    chartState.points.forEach(function(p) {
        const dx = p.x - mouseX;
        const dy = p.y - mouseY;
        const dist = Math.sqrt(dx * dx + dy * dy);
        if (dist < nearestDist && dist < 30) {
            nearestDist = dist;
            nearestPoint = p;
        }
    });

    // Redraw chart
    drawChartFromState(chartState);

    if (nearestPoint) {
        // Draw point highlight
        ctx.beginPath();
        ctx.arc(nearestPoint.x, nearestPoint.y, 5, 0, Math.PI * 2);
        ctx.fillStyle = nearestPoint.color;
        ctx.fill();
        ctx.strokeStyle = '#fff';
        ctx.lineWidth = 2;
        ctx.stroke();

        // Draw tooltip
        const d = new Date(nearestPoint.timestamp * 1000);
        const timeStr = d.getHours().toString().padStart(2, '0') + ':' + 
                       d.getMinutes().toString().padStart(2, '0') + ':' + 
                       d.getSeconds().toString().padStart(2, '0');
        const dateStr = d.getDate().toString().padStart(2, '0') + '.' + 
                       (d.getMonth() + 1).toString().padStart(2, '0') + '.' + 
                       d.getFullYear();
        
        const tooltipText = nearestPoint.name + ': ' + nearestPoint.value.toFixed(nearestPoint.isTemp ? 1 : 3);
        const timeText = timeStr + '  ' + dateStr;
        
        ctx.font = '12px sans-serif';
        const textWidth = Math.max(ctx.measureText(tooltipText).width, ctx.measureText(timeText).width);
        const tooltipW = textWidth + 16;
        const tooltipH = 40;
        let tooltipX = nearestPoint.x + 10;
        let tooltipY = nearestPoint.y - tooltipH - 5;
        
        if (tooltipX + tooltipW > canvas.width) tooltipX = nearestPoint.x - tooltipW - 10;
        if (tooltipY < 0) tooltipY = nearestPoint.y + 10;

        ctx.fillStyle = 'rgba(0, 0, 0, 0.8)';
        ctx.fillRect(tooltipX, tooltipY, tooltipW, tooltipH);
        
        ctx.fillStyle = '#fff';
        ctx.font = 'bold 12px sans-serif';
        ctx.textAlign = 'left';
        ctx.fillText(tooltipText, tooltipX + 8, tooltipY + 16);
        
        ctx.font = '11px sans-serif';
        ctx.fillStyle = '#ccc';
        ctx.fillText(timeText, tooltipX + 8, tooltipY + 32);
    }
}

function handleChartMouseOut() {
    if (!chartState) return;
    drawChartFromState(chartState);
}

function drawChartFromState(state) {
    // Simplified redraw without recalculating
    const canvas = state.canvas;
    const ctx = canvas.getContext('2d');
    const W = canvas.width;
    const H = canvas.height;
    const pad = state.pad;
    const plotW = state.plotW;
    const plotH = state.plotH;
    const historyData = state.data;
    const channels = state.channels;
    const counterNames = state.counterNames;
    const counterToBinding = state.counterToBinding;

    ctx.clearRect(0, 0, W, H);

    // Draw grid
    ctx.strokeStyle = '#e0e0e0';
    ctx.lineWidth = 1;
    ctx.setLineDash([2, 4]);
    for (let i = 0; i <= 4; i++) {
        const y = pad.top + (i / 4) * plotH;
        ctx.beginPath();
        ctx.moveTo(pad.left, y);
        ctx.lineTo(pad.left + plotW, y);
        ctx.stroke();
    }
    ctx.setLineDash([]);

    // Draw X axis labels
    ctx.textAlign = 'center';
    const timeLabels = 5;
    for (let i = 0; i <= timeLabels; i++) {
        const idx = Math.floor((i / timeLabels) * (historyData.length - 1));
        const r = historyData[idx];
        if (!r) continue;
        const x = pad.left + (idx / (historyData.length - 1 || 1)) * plotW;
        const d = new Date(r.ts * 1000);
        const label = d.getHours().toString().padStart(2, '0') + ':' + d.getMinutes().toString().padStart(2, '0');
        ctx.fillText(label, x, pad.top + plotH + 15);
    }

    // Draw lines
    const colors = state.colors || COUNTER_COLORS;
    const channelScales = state.channelScales || {};
    channels.forEach(function(c, colorIdx) {
        const color = colors[c] || COUNTER_COLORS[colorIdx % COUNTER_COLORS.length];
        const scale = channelScales[c] || { min: 0, max: 1, range: 1, bandTop: pad.top, bandBottom: pad.top + plotH, bandHeight: plotH, tMin: 0, tRange: 1 };
        ctx.beginPath();
        ctx.strokeStyle = color;
        ctx.lineWidth = 2;
        ctx.setLineDash([]);
        let started = false;

        historyData.forEach(function(r, idx) {
            const v = r.v[c];
            if (v === null || v === undefined) return;
            const x = pad.left + (idx / (historyData.length - 1 || 1)) * plotW;
            const normalized = (v - scale.min) / scale.range;
            const y = scale.bandBottom - normalized * scale.bandHeight;
            if (!started) { ctx.moveTo(x, y); started = true; }
            else ctx.lineTo(x, y);
        });
        ctx.stroke();

        // Temperature
        const bindingIdx = counterToBinding[c];
        if (bindingIdx !== undefined) {
            const tempColor = TEMP_COLORS[colorIdx % TEMP_COLORS.length];
            ctx.beginPath();
            ctx.strokeStyle = tempColor;
            ctx.lineWidth = 1.5;
            ctx.setLineDash([5, 3]);
            started = false;

            historyData.forEach(function(r, idx) {
                // t[] is indexed by COUNTER, not by binding slot
                const t = r.t && r.t[c];
                if (t === null || t === undefined || t <= -100) return;
                const x = pad.left + (idx / (historyData.length - 1 || 1)) * plotW;
                // Map temperature into this channel's own band
                const y = scale.bandBottom - ((t - scale.tMin) / scale.tRange) * scale.bandHeight;
                if (!started) { ctx.moveTo(x, y); started = true; }
                else ctx.lineTo(x, y);
            });
            ctx.stroke();
            ctx.setLineDash([]);
        }
    });

    // Draw legend
    let legendX = pad.left;
    const legendY = H - 30;
    ctx.font = '12px sans-serif';
    ctx.textAlign = 'left';

    channels.forEach(function(c, colorIdx) {
        const color = colors[c] || COUNTER_COLORS[colorIdx % COUNTER_COLORS.length];
        const scale = channelScales[c] || { min: 0, max: 1 };
        ctx.fillStyle = color;
        ctx.fillRect(legendX, legendY - 8, 12, 12);
        ctx.fillStyle = '#333';
        const name = counterNames[c] || ('Канал ' + (c + 1));
        const rangeText = name + ' (' + scale.min.toFixed(1) + '...' + scale.max.toFixed(1) + ')';
        ctx.fillText(rangeText, legendX + 16, legendY + 2);
        legendX += ctx.measureText(rangeText).width + 30;

        const bindingIdx = counterToBinding[c];
        if (bindingIdx !== undefined) {
            const tempColor = TEMP_COLORS[colorIdx % TEMP_COLORS.length];
            ctx.strokeStyle = tempColor;
            ctx.lineWidth = 2;
            ctx.setLineDash([3, 2]);
            ctx.beginPath();
            ctx.moveTo(legendX, legendY - 2);
            ctx.lineTo(legendX + 12, legendY - 2);
            ctx.stroke();
            ctx.setLineDash([]);
            ctx.fillStyle = '#333';
            const tempName = 'T: ' + (counterNames[c] || ('Канал ' + (c + 1)));
            ctx.fillText(tempName, legendX + 16, legendY + 2);
            legendX += ctx.measureText(tempName).width + 30;
        }
    });
}

async function fetchData() {
    try {
        const resp = await fetch('/api/data');
        if (resp.status === 401) {
            window.location.href = '/login.html';
            return;
        }
        const data = await resp.json();
        updateCounters(data.counters);
        updateSensors(data.sensors);
        updateStatus(data);
    } catch (e) {
        console.error('Fetch error:', e);
    }
}

const TYPE_ICONS = ['&#x1F4A7;', '&#x26A1;', '&#x1F525;', '&#x1F4A8;', '&#x1F321;'];

function updateCounters(counters) {
    const container = document.getElementById('counterCards');
    if (!container || !counters) return;

    container.innerHTML = '';

    counters.forEach(function(c) {
        const card = document.createElement('div');
        card.className = 'card';

        const icon = TYPE_ICONS[c.type] || '&#x1F4A7;';
        const unit = c.unit || TYPE_UNITS[c.type] || '';

        let litersHtml = '';
        if (c.type === 0) {
            const liters = Math.round(c.value * 1000);
            litersHtml = '<div class="counter-liters">' + liters + ' л</div>';
        }

        let valueHtml, tempHtml = '';
        if (c.type === 4) {
            const temp = (c.temperature !== undefined && c.temperature !== null) ? c.temperature : c.value;
            valueHtml = '<div class="counter-value">' + temp.toFixed(1) + '</div>';
        } else {
            valueHtml = '<div class="counter-value">' + formatValue(c.value, c.type, c.digits_before, c.digits_after) + '</div>';
            tempHtml = (c.temperature !== undefined && c.temperature !== null)
                ? '<div class="counter-temp">Температура: ' + c.temperature.toFixed(1) + ' °C</div>'
                : '';
        }

        card.innerHTML =
            '<div class="card-icon">' + icon + '</div>' +
            '<div class="card-body">' +
                '<h3 class="counter-name">' + c.name + '</h3>' +
                valueHtml +
                '<div class="counter-unit">' + unit + '</div>' +
                litersHtml +
                '<div class="counter-detail">Импульсов: ' + c.impulses + '</div>' +
                tempHtml +
            '</div>';

        container.appendChild(card);
    });
}

function updateSensors(sensors) {
    const container = document.getElementById('sensorCards');
    if (!container || !sensors) return;

    container.innerHTML = '';

    if (sensors.length === 0) {
        container.innerHTML = '<p style="color:#999;text-align:center;padding:20px">Датчики не обнаружены</p>';
        return;
    }

    sensors.forEach(function(s) {
        const card = document.createElement('div');
        card.className = 'card sensor-card';
        card.innerHTML =
            '<div class="card-icon">&#x1F321;</div>' +
            '<div class="card-body">' +
                '<h3 class="sensor-id">' + s.id + '</h3>' +
                '<div class="counter-value">' + s.temperature.toFixed(1) + '</div>' +
                '<div class="counter-unit">°C</div>' +
                (s.bound_to >= 0 ? '<div class="sensor-bound">Привязан: Счётчик ' + (s.bound_to + 1) + '</div>' : '') +
            '</div>';
        container.appendChild(card);
    });
}

function updateStatus(data) {
    const fields = {
        'wifiStatus': data.wifi_mode === 'AP'
            ? 'AP mode: ' + (data.wifi_ssid || 'Waterius-C3') + ' (' + data.ip + ')'
            : (data.wifi_ssid ? data.wifi_mode + ': ' + data.wifi_ssid + ' (' + data.wifi_rssi + ' dBm)' : 'N/A'),
        'uptime': formatUptime(data.uptime),
        'freeHeap': data.free_heap ? (data.free_heap / 1024).toFixed(1) + ' KB' : 'N/A',
        'littlefsFree': data.littlefs_free !== undefined ? (data.littlefs_free / 1024).toFixed(1) + ' KB' : 'N/A'
    };

    for (const id in fields) {
        const el = document.getElementById(id);
        if (el) el.textContent = fields[id];
    }
    
    // Update time in header
    const timeEl = document.getElementById('deviceTime');
    if (timeEl && data.time && data.time !== 'N/A') {
        timeEl.textContent = data.time;
    }

    // Update firmware/web version badges in header
    const fwEl = document.getElementById('fwVersion');
    if (fwEl && data.firmware) {
        fwEl.textContent = 'FW: ' + data.firmware;
    }
    const webEl = document.getElementById('webVersion');
    if (webEl && data.web) {
        webEl.textContent = 'Web: ' + data.web;
    }
}

function formatUptime(sec) {
    const d = Math.floor(sec / 86400);
    const h = Math.floor((sec % 86400) / 3600);
    const m = Math.floor((sec % 3600) / 60);
    if (d > 0) return d + ' д ' + h + ' ч ' + m + ' мин';
    if (h > 0) return h + ' ч ' + m + ' мин';
    return m + ' мин';
}

async function loadHistory() {
    const hours = document.getElementById('historyPeriod');
    const h = hours ? hours.value : 24;

    try {
        const resp = await fetch('/api/history?hours=' + h);
        const data = await resp.json();

        const canvas = document.getElementById('historyChart');
        if (canvas && data.records && data.records.length > 0) {
            const settings = await fetch('/api/settings').then(r => r.json());
            const counters = settings.counters || [];
            const names = counters.map(function(c) { return c.name; });
            const enabled = counters.map(function(c) { return c.enabled; });
            const colors = counters.map(function(c) { return c.color || '#4a90d9'; });
            const bindings = settings.sensor_bindings || [];
            drawChart(canvas, data.records, names, enabled, bindings, colors);
        }
    } catch (e) {
        console.error('History fetch error:', e);
    }
}

// Logout
document.addEventListener('DOMContentLoaded', function() {
    const logoutBtn = document.getElementById('logoutBtn');
    if (logoutBtn) {
        logoutBtn.addEventListener('click', async function() {
            await fetch('/api/logout', {method: 'POST'});
            window.location.href = '/login.html';
        });
    }

    fetchData();
    loadHistory();

    setInterval(fetchData, 10000);

    const refreshBtn = document.getElementById('refreshHistory');
    if (refreshBtn) {
        refreshBtn.addEventListener('click', loadHistory);
    }

    const periodSelect = document.getElementById('historyPeriod');
    if (periodSelect) {
        periodSelect.addEventListener('change', loadHistory);
    }
});
