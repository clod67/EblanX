/* EBLAN ring: /api/led. Токен из /data/capsule/auth.token (он же ?t= и заголовок).
 * Цвет выбирается оттенком и насыщенностью; палитра, недавние цвета и системная
 * пипетка — всё пишет один и тот же h/s. */
(function () {
  'use strict';

  var KEY = 'capsule_token';
  var RECENT_KEY = 'capsule_ring_recent';
  var NAMES = ['погашено', 'заливка', 'переливание', 'дыхание', 'бегущая точка', 'по сегментам'];

  var state = {
    token: '', mode: 0, r: 40, g: 200, b: 140, bright: 70, speed: 50,
    pixels: [], top: [0, 0, 0], applyInfo: null, force: 0
  };
  var hs = { h: 160, s: 70, exact: null };
  var recent = [];

  function el(id) { return document.getElementById(id); }
  function esc(s) {
    return String(s).replace(/[&<>"']/g, function (c) {
      return { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c];
    });
  }
  function clamp(v, lo, hi) { return v < lo ? lo : (v > hi ? hi : v); }

  function hsv2rgb(h, s, v) {
    h = ((h % 360) + 360) % 360;
    s = clamp(s, 0, 100) / 100;
    v = clamp(v, 0, 100) / 100;
    var c = v * s;
    var x = c * (1 - Math.abs(((h / 60) % 2) - 1));
    var m = v - c;
    var r = 0, g = 0, b = 0;
    if (h < 60) { r = c; g = x; }
    else if (h < 120) { r = x; g = c; }
    else if (h < 180) { g = c; b = x; }
    else if (h < 240) { g = x; b = c; }
    else if (h < 300) { r = x; b = c; }
    else { r = c; b = x; }
    return [Math.round((r + m) * 255), Math.round((g + m) * 255), Math.round((b + m) * 255)];
  }

  function rgb2hs(r, g, b) {
    r /= 255; g /= 255; b /= 255;
    var mx = Math.max(r, g, b), mn = Math.min(r, g, b), d = mx - mn;
    var h = 0;
    if (d) {
      if (mx === r) h = 60 * (((g - b) / d) % 6);
      else if (mx === g) h = 60 * ((b - r) / d + 2);
      else h = 60 * ((r - g) / d + 4);
    }
    if (h < 0) h += 360;
    var s = mx ? (d / mx) * 100 : 0;
    return { h: Math.round(h), s: Math.round(s) };
  }

  function hex(r, g, b) {
    function p(v) { v = clamp(v | 0, 0, 255); return (v < 16 ? '0' : '') + v.toString(16); }
    return '#' + p(r) + p(g) + p(b);
  }
  function cur() { return hs.exact ? hs.exact : hsv2rgb(hs.h, hs.s, 100); }

  /* Точный цвет из палитры/пипетки: запоминаем сами байты, чтобы не терять
     яркость пресета при переводе в оттенок+насыщенность. */
  function pickHex(hexv) {
    var s = String(hexv || '').replace('#', '');
    if (!/^[0-9a-f]{6}$/i.test(s)) return;
    var n = parseInt(s, 16);
    var r = (n >> 16) & 255, g = (n >> 8) & 255, b = n & 255;
    var q = rgb2hs(r, g, b);
    hs.h = q.h;
    hs.s = q.s || 100;
    hs.exact = [r, g, b];
    paintColor();
  }

  function err(text) {
    var b = el('banner');
    b.textContent = text || '';
    b.hidden = !text;
  }

  function api(qs, opts) {
    opts = opts || {};
    opts.headers = opts.headers || {};
    opts.headers['X-Capsule-Token'] = state.token;
    var url = 'api/led' + (qs ? '?' + qs + '&' : '?') + 't=' + encodeURIComponent(state.token);
    return fetch(url, opts).then(function (r) {
      if (r.ok) return r.json();
      return r.text().then(function (t) {
        t = (t || '').replace(/\s+/g, ' ').slice(0, 200);
        if (r.status === 401 || r.status === 503) {
          needToken();
          el('gate-err').textContent = 'сервер: ' + t;
        }
        throw new Error('HTTP ' + r.status + ' — ' + t);
      });
    });
  }

  function needToken() {
    state.token = '';
    localStorage.removeItem(KEY);
    el('app').hidden = true;
    el('gate').hidden = false;
    el('token').focus();
  }

  function loadRecent() {
    try {
      recent = JSON.parse(localStorage.getItem(RECENT_KEY) || '[]');
    } catch (e) { recent = []; }
    if (!Array.isArray(recent)) recent = [];
    recent = recent.slice(0, 8);
  }
  function pushRecent(hexv) {
    recent = [hexv].concat(recent.filter(function (c) { return c !== hexv; })).slice(0, 8);
    localStorage.setItem(RECENT_KEY, JSON.stringify(recent));
    paintRecent();
  }
  function paintRecent() {
    el('recent').innerHTML = recent.map(function (c) {
      return '<button class="sw" data-c="' + esc(c) + '" style="--dot:' + esc(c) + '" title="' + esc(c) + '"></button>';
    }).join('') || '<span class="muted">пока пусто</span>';
  }

  var PRESETS = [
    '#ff0000', '#ff4b4b', '#ff7a1a', '#ffb000', '#ffd400', '#eaff00',
    '#9bff00', '#28c88c', '#00e5a0', '#00e5ff', '#00b3ff', '#4b9cff',
    '#2a5cff', '#7a4bff', '#b44bff', '#ff4bd8', '#ff4b9c', '#ffffff',
    '#c9c9c9', '#8a8a8a', '#4a4a4a', '#1a1a1a', '#7b3f00', '#00ff66'
  ];
  function paintPresets() {
    el('swatches').innerHTML = PRESETS.map(function (c) {
      return '<button class="sw" data-c="' + c + '" style="--dot:' + c + '" title="' + c + '"></button>';
    }).join('');
  }

  function paintColor() {
    var c = cur();
    var hx = hex(c[0], c[1], c[2]);
    var pv = el('preview');
    pv.style.background = hx;
    pv.style.color = (c[0] + c[1] + c[2] > 380) ? '#0b1017' : '#f2fff9';
    el('hex').textContent = hx;
    el('hue').value = hs.h;
    el('sat').value = hs.s;
    el('sat-v').textContent = hs.s;
    if (document.activeElement !== el('color')) el('color').value = hx;
  }

  function paint() {
    var ap = state.applyInfo || {};
    var io = state.mode === 0 ? 'выключено'
      : (ap.ok === undefined ? 'ioctl: ?' : (ap.ok ? 'ioctl 0x' + (ap.cmd >>> 0).toString(16) : 'ioctl отбит: ' + ap.ret));
    el('state').textContent = 'режим: ' + (NAMES[state.mode] || state.mode) +
      ' · цвет ' + hex(state.r, state.g, state.b) +
      ' · яркость ' + state.bright + '% · скорость ' + state.speed +
      ' · ' + io + ' · путь ' + (['авто', '/dev', '/sys'][state.force] || 'авто');

    el('bright').value = state.bright;
    el('bright-v').textContent = state.bright;
    el('speed').value = state.speed;
    el('speed-v').textContent = state.speed;

    var html = '';
    for (var i = 0; i < 12; i++) {
      var p = state.pixels[i] || [0, 0, 0];
      var on = (p[0] + p[1] + p[2]) > 0;
      html += '<button class="seg' + (on ? ' on' : '') + '" data-p="' + i + '"' +
        ' style="--dot:' + hex(p[0], p[1], p[2]) + '" title="сегмент ' + i + '">' + i + '</button>';
    }
    el('ring').innerHTML = html;
    paintColor();
  }

  function apply(d) {
    if (!d) { paint(); return; }
    state.mode = d.mode;
    state.r = d.r; state.g = d.g; state.b = d.b;
    state.bright = d.bright; state.speed = d.speed;
    state.pixels = d.pixels || state.pixels;
    state.top = d.top || state.top;
    state.applyInfo = d.apply || state.applyInfo;
    if (d.force !== undefined) state.force = d.force;
    // сервер мог отдать другой цвет (например после «погасить») — подтягиваем h/s
    var mine = cur();
    if (d.mode !== 0 && (d.r !== mine[0] || d.g !== mine[1] || d.b !== mine[2])) {
      var q = rgb2hs(d.r, d.g, d.b);
      if (q.s > 0) {
        hs.h = q.h;
        hs.s = q.s;
        hs.exact = null;
      }
    }
    paint();
  }

  function send(qs) {
    err('');
    return api(qs, { method: 'POST' })
      .then(function (d) { apply(d); })
      .catch(function (e) { err('кольцо: ' + e.message); });
  }

  function colorQs() {
    var c = cur();
    return 'r=' + c[0] + '&g=' + c[1] + '&b=' + c[2];
  }

  function refresh() {
    return api('', {})
      .then(function (d) {
        apply(d);
        if (d.available === false) {
          var p = d.probe || {};
          err('кольцо недоступно: errno ' + d.dev_errno +
            '; в /dev: ' + (p.devs || []).join(',') +
            '; /sys/class/leds: ' + (p.sysfs || []).slice(0, 8).join(','));
        } else {
          err('');
        }
      })
      .catch(function (e) { err('не прочиталось: ' + e.message); });
  }

  // --- события ---
  el('save-token').onclick = function () {
    var t = el('token').value.trim();
    if (!t) return;
    state.token = t;
    localStorage.setItem(KEY, t);
    el('gate').hidden = true;
    el('gate-err').textContent = '';
    el('app').hidden = false;
    refresh();
  };
  el('token').onkeydown = function (e) { if (e.key === 'Enter') el('save-token').click(); };
  el('lock').onclick = function () { needToken(); };

  el('hue').oninput = function () { hs.exact = null; hs.h = +el('hue').value; paintColor(); };
  el('sat').oninput = function () { hs.exact = null; hs.s = +el('sat').value; paintColor(); };
  el('color').oninput = function () {
    var v = el('color').value;
    if (/^#?[0-9a-f]{6}$/i.test(v)) pickHex(v[0] === '#' ? v : '#' + v);
  };

  el('swatches').onclick = function (e) {
    var b = e.target.closest('.sw');
    if (b) pickHex(b.dataset.c);
  };
  el('recent').onclick = function (e) {
    var b = e.target.closest('.sw');
    if (b) pickHex(b.dataset.c);
  };

  el('apply').onclick = function () {
    pushRecent(hex.apply(null, cur()));
    send('mode=solid&' + colorQs() + '&bright=' + el('bright').value + '&speed=' + el('speed').value);
  };
  el('top').onclick = function () {
    pushRecent(hex.apply(null, cur()));
    send('mode=top&' + colorQs() + '&bright=' + el('bright').value);
  };
  el('bright').oninput = function () { el('bright-v').textContent = el('bright').value; };
  el('bright').onchange = function () { send('bright=' + el('bright').value); };
  el('speed').oninput = function () { el('speed-v').textContent = el('speed').value; };
  el('speed').onchange = function () { send('speed=' + el('speed').value); };

  Array.prototype.forEach.call(document.querySelectorAll('.mode'), function (b) {
    b.onclick = function () { send('mode=' + b.dataset.mode); };
  });
  Array.prototype.forEach.call(document.querySelectorAll('.path'), function (b) {
    b.onclick = function () { send('path=' + b.dataset.path); };
  });

  el('ring').onclick = function (e) {
    var b = e.target.closest('.seg');
    if (!b) return;
    pushRecent(hex.apply(null, cur()));
    send('mode=manual&p=' + b.dataset.p + '&' + colorQs() + '&bright=' + el('bright').value);
  };
  el('clear-ring').onclick = function () { send('mode=off'); };

  // старт
  loadRecent();
  paintPresets();
  paintRecent();
  var saved = localStorage.getItem(KEY);
  if (saved) {
    state.token = saved;
    el('app').hidden = false;
    refresh();
  } else {
    needToken();
    paint();
  }
})();
