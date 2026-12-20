/* EBLAN ring: /api/led. Токен из /data/capsule/auth.token, он же ?t= и
 * заголовок X-Capsule-Token — как в файловом менеджере. */
(function () {
  'use strict';

  var KEY = 'capsule_token';
  var state = { token: '', mode: 0, r: 40, g: 200, b: 140, bright: 70, speed: 50, pixels: [], top: [0, 0, 0], applyInfo: null };
  var NAMES = ['погашено', 'заливка', 'переливание', 'дыхание', 'бегущая точка', 'по сегментам'];

  function el(id) { return document.getElementById(id); }
  function esc(s) {
    return String(s).replace(/[&<>"']/g, function (c) {
      return { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c];
    });
  }
  function hex(r, g, b) {
    function h(v) { v = Math.max(0, Math.min(255, v | 0)); return (v < 16 ? '0' : '') + v.toString(16); }
    return '#' + h(r) + h(g) + h(b);
  }
  function fromHex(s) {
    var m = /^#?([0-9a-f]{6})$/i.exec(s || '');
    if (!m) return null;
    var v = parseInt(m[1], 16);
    return [(v >> 16) & 255, (v >> 8) & 255, v & 255];
  }

  function err(text) {
    var b = el('banner');
    b.textContent = text;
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

  function paint() {
    var ap = state.applyInfo || {};
    var io = state.mode === 0 ? 'выключено' : (ap.ok === undefined ? 'ioctl: ?' : (ap.ok ? 'ioctl 0x' + (ap.cmd >>> 0).toString(16) : 'ioctl отбит: ' + ap.ret));
    el('state').textContent = 'режим: ' + (NAMES[state.mode] || state.mode) +
      ' · цвет ' + hex(state.r, state.g, state.b) +
      ' · яркость ' + state.bright + '% · скорость ' + state.speed +
      ' · ' + io + (state.force === undefined ? '' : ' · путь ' + ['авто', '/dev', '/sys'][state.force]);
    el('bright').value = state.bright;
    el('bright-v').textContent = state.bright;
    el('speed').value = state.speed;
    el('speed-v').textContent = state.speed;
    el('color').value = hex(state.r, state.g, state.b);

    var html = '';
    for (var i = 0; i < 12; i++) {
      var p = state.pixels[i] || [0, 0, 0];
      var on = (p[0] + p[1] + p[2]) > 0;
      html += '<button class="seg' + (on ? ' on' : '') + '" data-p="' + i + '"' +
        ' style="--dot:' + hex(p[0], p[1], p[2]) + '" title="сегмент ' + i + '">' + i + '</button>';
    }
    el('ring').innerHTML = html;
  }

  function apply(data) {
    if (data) {
      state.mode = data.mode;
      state.r = data.r; state.g = data.g; state.b = data.b;
      state.bright = data.bright; state.speed = data.speed;
      state.pixels = data.pixels || state.pixels;
      state.applyInfo = data.apply || state.applyInfo;
      if (data.force !== undefined) state.force = data.force;
      state.top = data.top || state.top;
    }
    paint();
  }

  function send(qs) {
    err('');
    return api(qs, { method: 'POST' })
      .then(function (d) { apply(d); })
      .catch(function (e) { err('кольцо: ' + e.message); });
  }

  function colorPair() {
    var c = fromHex(el('color').value) || [40, 200, 140];
    return 'r=' + c[0] + '&g=' + c[1] + '&b=' + c[2];
  }

  function refresh() {
    return api('', {})
      .then(function (d) {
        apply(d);
        if (d.available === false) {
          var p = d.probe || {};
          err('кольцо недоступно: ' + (d.via === null ? 'узел' : d.via) +
            ' errno ' + d.dev_errno +
            '; в /dev: ' + (p.devs || []).join(',') +
            '; /sys/class/leds: ' + (p.sysfs || []).slice(0, 8).join(',') +
            (p.sysfs && p.sysfs.length ? '…' : ''));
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

  Array.prototype.forEach.call(document.querySelectorAll('.path'), function (b) {
    b.onclick = function () { send('path=' + b.dataset.path); };
  });

  Array.prototype.forEach.call(document.querySelectorAll('.mode'), function (b) {
    b.onclick = function () {
      var m = b.dataset.mode;
      send('mode=' + m);
    };
  });

  el('apply').onclick = function () {
    send('mode=solid&' + colorPair() + '&bright=' + el('bright').value + '&speed=' + el('speed').value);
  };
  el('top').onclick = function () {
    send('mode=top&' + colorPair() + '&bright=' + el('bright').value);
  };
  el('bright').oninput = function () { el('bright-v').textContent = el('bright').value; };
  el('bright').onchange = function () { send('bright=' + el('bright').value); };
  el('speed').oninput = function () { el('speed-v').textContent = el('speed').value; };
  el('speed').onchange = function () { send('speed=' + el('speed').value); };

  el('ring').onclick = function (e) {
    var b = e.target.closest('.seg');
    if (!b) return;
    send('mode=manual&p=' + b.dataset.p + '&' + colorPair() + '&bright=' + el('bright').value);
  };
  el('clear-ring').onclick = function () { send('mode=off'); };

  var PRESETS = ['#28c88c', '#ff4b4b', '#ffcc33', '#4b9cff', '#b44bff', '#ffffff', '#ff7a1a', '#00e5ff'];
  el('swatches').innerHTML = PRESETS.map(function (c) {
    return '<button class="sw" data-c="' + c + '" style="--dot:' + c + '" title="' + c + '"></button>';
  }).join('');
  el('swatches').onclick = function (e) {
    var b = e.target.closest('.sw');
    if (!b) return;
    el('color').value = b.dataset.c;
  };

  // старт
  var saved = localStorage.getItem(KEY);
  if (saved) {
    state.token = saved;
    el('app').hidden = false;
    refresh();
  } else {
    needToken();
  }
})();
