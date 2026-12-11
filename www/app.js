/* Capsule dashboard: polls /api/stats (see capsule-httpd.c) every 2 s.
 * No dependencies, no CDN: the capsule may have no internet at all. */
(function () {
  'use strict';

  var POLL_MS = 2000;
  var HIST = 90;

  var el = function (id) { return document.getElementById(id); };
  var hist = { cpu: [], mem: [] };
  var prevNet = null;
  var prevTs = null;
  var failures = 0;

  function pct(v) { return (v == null || isNaN(v)) ? null : Math.round(v * 10) / 10; }

  function human(n) {
    if (n == null || isNaN(n)) return '—';
    var units = ['Б', 'КиБ', 'МиБ', 'ГиБ', 'ТиБ'], i = 0;
    while (n >= 1024 && i < units.length - 1) { n /= 1024; i++; }
    return (n < 10 && i > 0 ? n.toFixed(1) : Math.round(n)) + ' ' + units[i];
  }

  function uptimeText(s) {
    if (s == null) return '—';
    var d = Math.floor(s / 86400),
        h = Math.floor((s % 86400) / 3600),
        m = Math.floor((s % 3600) / 60);
    if (d > 0) return d + ' д ' + h + ' ч';
    if (h > 0) return h + ' ч ' + m + ' мин';
    return m + ' мин';
  }

  function levelTenths(t) {
    if (t == null) return '';
    if (t >= 850) return 'bad';
    if (t >= 650) return 'warn';
    return '';
  }

  function setMeter(node, tenths, tenthsMax) {
    if (!node) return;
    var p = tenthsMax ? Math.max(0, Math.min(100, (tenths / tenthsMax) * 100)) : 0;
    node.style.width = p.toFixed(1) + '%';
    node.className = levelTenths(tenths);
  }

  function spark(canvas, data, max) {
    if (!canvas) return;
    var dpr = window.devicePixelRatio || 1;
    var w = canvas.clientWidth || 600, h = canvas.clientHeight || 60;
    if (canvas.width !== Math.round(w * dpr) || canvas.height !== Math.round(h * dpr)) {
      canvas.width = Math.round(w * dpr);
      canvas.height = Math.round(h * dpr);
    }
    var ctx = canvas.getContext('2d');
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.clearRect(0, 0, w, h);

    ctx.strokeStyle = 'rgba(120,150,170,.18)';
    ctx.lineWidth = 1;
    [0.25, 0.5, 0.75].forEach(function (f) {
      var y = Math.round(h * f) + 0.5;
      ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(w, y); ctx.stroke();
    });

    if (data.length < 2) return;
    var top = max || 100;
    var step = w / (HIST - 1);
    var x0 = w - (data.length - 1) * step;

    var grad = ctx.createLinearGradient(0, 0, 0, h);
    grad.addColorStop(0, 'rgba(94,240,138,.35)');
    grad.addColorStop(1, 'rgba(94,240,138,0)');

    ctx.beginPath();
    ctx.moveTo(x0, h);
    data.forEach(function (v, i) {
      var x = x0 + i * step;
      var y = h - Math.max(0, Math.min(1, v / top)) * (h - 2) - 1;
      ctx.lineTo(x, y);
    });
    ctx.lineTo(x0 + (data.length - 1) * step, h);
    ctx.closePath();
    ctx.fillStyle = grad;
    ctx.fill();

    ctx.beginPath();
    data.forEach(function (v, i) {
      var x = x0 + i * step;
      var y = h - Math.max(0, Math.min(1, v / top)) * (h - 2) - 1;
      if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    });
    ctx.strokeStyle = '#5ef08a';
    ctx.lineWidth = 2;
    ctx.lineJoin = 'round';
    ctx.stroke();
  }

  function renderCores(per, cores) {
    var box = el('cpu-cores');
    if (!box) return;
    if (!per || !per.length) { box.innerHTML = '<span class="muted">нет данных</span>'; return; }
    var html = '';
    for (var i = 0; i < per.length; i++) {
      var v = per[i];
      html += '<div class="core"><i>ядро ' + i + '</i><b>' + v.toFixed(1) + '%</b>' +
              '<div class="meter"><span style="width:' + Math.min(100, v).toFixed(1) + '%"></span></div></div>';
    }
    box.innerHTML = html;
  }

  function renderNet(list, ts) {
    var body = el('net-rows');
    if (!body) return;
    if (!list || !list.length) { body.innerHTML = '<tr><td colspan="4" class="muted">нет данных</td></tr>'; return; }
    var now = {};
    var dt = (prevTs != null && ts != null) ? Math.max(0.001, ts - prevTs) : 0;
    var html = '';
    list.forEach(function (n) {
      now[n.name] = { rx: n.rx, tx: n.tx };
      var rate = '—';
      var p = prevNet && prevNet[n.name];
      if (p && dt > 0) {
        var din = Math.max(0, n.rx - p.rx), dout = Math.max(0, n.tx - p.tx);
        rate = human(din / dt) + '/с';
      }
      html += '<tr><td>' + n.name + '</td><td>' + human(n.rx) + '</td><td>' + human(n.tx) +
              '</td><td>' + rate + '</td></tr>';
    });
    body.innerHTML = html;
    prevNet = now;
    prevTs = ts;
  }

  function apply(d) {
    el('node').textContent = (d.host && d.host.node) || '—';
    el('kernel').textContent = (d.host && d.host.kernel) || '—';

    var cpu = d.cpu || {};
    var cpuPct = pct(cpu.usage);
    el('cpu-val').textContent = cpuPct == null ? '—' : cpuPct.toFixed(1) + '%';
    if (cpuPct != null) {
      hist.cpu.push(cpuPct);
      if (hist.cpu.length > HIST) hist.cpu.shift();
      spark(el('cpu-spark'), hist.cpu, 100);
    }
    renderCores(cpu.per, cpu.cores);

    var mem = d.mem || {};
    var memPct = pct(mem.usage);
    el('mem-val').textContent = memPct == null ? '—' : memPct.toFixed(1) + '%';
    if (memPct != null) {
      hist.mem.push(memPct);
      if (hist.mem.length > HIST) hist.mem.shift();
      spark(el('mem-spark'), hist.mem, 100);
    }
    setMeter(el('mem-bar'), memPct);
    el('mem-sub').textContent = human(mem.used) + ' из ' + human(mem.total) +
      (memPct == null ? '' : ' · доступно ' + human(mem.available));

    var sw = d.swap || {};
    el('swap').textContent = sw.total ? ('swap ' + human(sw.total - sw.free) + ' / ' + human(sw.total)) : 'swap не используется';

    var t = d.temp;
    if (typeof t === 'number' && t > -1) {
      el('temp').textContent = t.toFixed(1) + ' °C';
      el('temp').style.color = t >= 85 ? '#ff6b6b' : (t >= 65 ? '#ffcc66' : '#5ef08a');
    } else {
      el('temp').textContent = 'н/д';
      el('temp').style.color = '';
    }

    var load = d.load || [0, 0, 0];
    el('l1').textContent = Number(load[0]).toFixed(2);
    el('l5').textContent = Number(load[1]).toFixed(2);
    el('l15').textContent = Number(load[2]).toFixed(2);

    el('uptime').textContent = uptimeText(d.uptime);
    renderNet(d.net, d.ts);

    var tsDate = d.ts ? new Date(d.ts * 1000) : new Date();
    el('stamp').textContent = tsDate.toLocaleTimeString();
  }

  function ok() {
    failures = 0;
    el('dot').className = 'dot on';
    el('state').textContent = 'онлайн';
    el('banner').hidden = true;
  }

  function fail() {
    failures++;
    if (failures < 2) return;
    el('dot').className = 'dot off';
    el('state').textContent = 'нет связи';
    el('banner').hidden = false;
  }

  function poll() {
    var ctrl = typeof AbortController !== 'undefined' ? new AbortController() : null;
    var timer = ctrl ? setTimeout(function () { ctrl.abort(); }, POLL_MS * 2) : null;
    fetch('api/stats', { cache: 'no-store', signal: ctrl ? ctrl.signal : undefined })
      .then(function (r) {
        if (!r.ok) throw new Error('HTTP ' + r.status);
        return r.json();
      })
      .then(function (d) { apply(d); ok(); })
      .catch(fail)
      .then(function () { if (timer) clearTimeout(timer); });
  }

  el('interval').textContent = (POLL_MS / 1000) + ' с';
  poll();
  setInterval(poll, POLL_MS);
})();
