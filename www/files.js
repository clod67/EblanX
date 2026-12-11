/* EBLAN file manager: /api/fs, /api/file, /api/rm, /api/mkdir.
 * Токен из /data/capsule/auth.token, передаётся заголовком X-Capsule-Token. */
(function () {
  'use strict';

  var KEY = 'capsule_token';
  var state = { path: '/', token: '', entries: [] };

  var el = function (id) { return document.getElementById(id); };
  var token = function () { return state.token; };

  function human(n) {
    if (n === null || n === undefined || isNaN(n)) return '—';
    var units = ['Б', 'КиБ', 'МиБ', 'ГиБ'], i = 0;
    while (n >= 1024 && i < units.length - 1) { n /= 1024; i++; }
    return (n < 10 && i > 0 ? n.toFixed(1) : Math.round(n)) + ' ' + units[i];
  }

  function esc(s) {
    return String(s).replace(/[&<>"']/g, function (c) {
      return { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c];
    });
  }

  function join(dir, name) {
    if (dir === '/') return '/' + name;
    return dir.replace(/\/$/, '') + '/' + name;
  }

  function parent(p) {
    if (p === '/' || !p) return '/';
    var t = p.replace(/\/$/, '');
    var i = t.lastIndexOf('/');
    return i <= 0 ? '/' : t.slice(0, i);
  }

  function err(text) {
    var b = el('banner');
    b.textContent = text;
    b.hidden = false;
  }

  function clearErr() { el('banner').hidden = true; }

  function needToken() {
    state.token = '';
    localStorage.removeItem(KEY);
    el('app').hidden = true;
    el('gate').hidden = false;
    el('token').focus();
  }

  /* Токен уходит и заголовком, и в ?t= — если один путь не дошёл, работает другой. */
  function api(path, opts) {
    opts = opts || {};
    opts.headers = opts.headers || {};
    opts.headers['X-Capsule-Token'] = token();
    var url = path + (path.indexOf('?') < 0 ? '?' : '&') + 't=' + encodeURIComponent(token());
    return fetch(url, opts).then(function (r) {
      if (r.ok) return r;
      return r.text().then(function (t) {
        t = (t || '').replace(/\s+/g, ' ').slice(0, 200);
        if (r.status === 401 || r.status === 503) {
          needToken();
          el('gate-err').textContent = 'сервер: ' + t;
        }
        throw new Error('HTTP ' + r.status + ' на ' + url + ' — ' + t);
      });
    });
  }

  function qs(p) { return 'path=' + encodeURIComponent(p); }

  function render() {
    var body = el('rows');
    var list = state.entries;
    if (!list.length) {
      body.innerHTML = '<tr><td colspan="4" class="muted">пусто</td></tr>';
    } else {
      var html = '';
      list.forEach(function (e) {
        var full = join(state.path, e.name);
        html += '<tr>' +
          '<td class="name ' + (e.dir ? 'dir' : 'file') + '" data-path="' + full + '" data-dir="' + e.dir + '">' +
            (e.dir ? '▸ ' : '· ') + esc(e.name) + '</td>' +
          '<td class="perm">' + esc(e.mode || '') + '</td>' +
          '<td class="size">' + (e.dir ? '—' : human(e.size)) + '</td>' +
          '<td class="acts">' +
            (e.dir ? '' : '<button class="ghost act" data-act="edit" data-path="' + esc(full) + '">правка</button>' +
                        '<button class="ghost act" data-act="get" data-path="' + esc(full) + '">скачать</button>') +
            '<button class="ghost act" data-act="chmod" data-path="' + esc(full) + '" data-mode="' + esc(e.mode || '') + '">права</button>' +
            '<button class="ghost act danger" data-act="rm" data-path="' + esc(full) + '">удалить</button>' +
          '</td></tr>';
      });
      body.innerHTML = html;
    }

    var crumbs = el('crumbs');
    var parts = state.path === '/' ? [] : state.path.split('/').filter(Boolean);
    var html = '<a href="#" data-path="/">корень</a>';
    var acc = '';
    parts.forEach(function (p) {
      acc += '/' + p;
      html += '<span class="sep">/</span><a href="#" data-path="' + acc + '">' + p + '</a>';
    });
    crumbs.innerHTML = html;
  }

  function load(p) {
    clearErr();
    return api('api/fs?' + qs(p || state.path))
      .then(function (r) { return r.json(); })
      .then(function (d) {
        state.path = d.path || '/';
        state.entries = (d.entries || []).sort(function (a, b) {
          if (a.dir !== b.dir) return a.dir ? -1 : 1;
          return a.name.localeCompare(b.name);
        });
        el('where').textContent = state.path;
        render();
        if (d.truncated) err('список обрезан: слишком много файлов в папке');
      })
      .catch(function (e) { err('не прочиталось: ' + e.message); });
  }

  function download(p) {
    api('api/file?' + qs(p))
      .then(function (r) { return r.blob(); })
      .then(function (b) {
        var a = document.createElement('a');
        a.href = URL.createObjectURL(b);
        a.download = p.split('/').pop();
        document.body.appendChild(a);
        a.click();
        setTimeout(function () { URL.revokeObjectURL(a.href); a.remove(); }, 5000);
      })
      .catch(function (e) { err('скачать не вышло: ' + e.message); });
  }

  function openEditor(p) {
    clearErr();
    api('api/file?' + qs(p))
      .then(function (r) {
        if (Number(r.headers.get('Content-Length')) > 512 * 1024) throw new Error('файл больше 512 КиБ');
        return r.text();
      })
      .then(function (text) {
        el('editor').hidden = false;
        el('edit-name').textContent = p;
        el('edit-name').dataset.path = p;
        el('edit-body').value = text;
        el('edit-note').textContent = text.length + ' символов';
        el('edit-body').focus();
      })
      .catch(function (e) { err('открыть нельзя: ' + e.message + ' (бинарь правь не здесь)'); });
  }

  function save() {
    var p = el('edit-name').dataset.path;
    var body = el('edit-body').value;
    api('api/file?' + qs(p), { method: 'PUT', body: body })
      .then(function (r) { return r.json(); })
      .then(function (d) {
        el('edit-note').textContent = 'сохранено, ' + d.size + ' байт';
        load(state.path);
      })
      .catch(function (e) { err('не сохранилось: ' + e.message); });
  }

  function remove(p) {
    if (!confirm('Удалить ' + p + '? Без корзины.')) return;
    api('api/rm?' + qs(p), { method: 'POST' })
      .then(function () { load(state.path); })
      .catch(function (e) { err('не удалилось: ' + e.message + ' (папка должна быть пустой)'); });
  }

  function chmod(p, cur) {
    var m = prompt('Права для ' + p + '\n\nобычные:\n' +
      '  755 — папка / программа\n' +
      '  644 — обычный файл\n' +
      '  600 — только владельцу\n' +
      '  700 — папка только владельцу\n' +
      '  777 — всем всё\n\nвосьмеричное число:', cur || '644');
    if (!m) return;
    m = m.trim().replace(/^0+/, '');
    if (!/^[0-7]{1,4}$/.test(m)) { err('права — восьмеричные цифры, например 755'); return; }
    api('api/chmod?' + qs(p) + '&mode=' + m, { method: 'POST' })
      .then(function () { clearErr(); load(state.path); })
      .catch(function (e) { err('права не поменялись: ' + e.message); });
  }

  function mkdir() {
    var name = prompt('Имя новой папки:');
    if (!name) return;
    api('api/mkdir?' + qs(join(state.path, name)), { method: 'POST' })
      .then(function () { load(state.path); })
      .catch(function (e) { err('не создалось: ' + e.message); });
  }

  function upload(files) {
    if (!files || !files.length) return;
    var list = Array.prototype.slice.call(files);
    var next = function () {
      var f = list.shift();
      if (!f) { load(state.path); return; }
      api('api/file?' + qs(join(state.path, f.name)), { method: 'PUT', body: f })
        .then(next)
        .catch(function (e) { err('загрузка ' + f.name + ': ' + e.message); });
    };
    next();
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
    load('/');
  };
  el('token').onkeydown = function (e) { if (e.key === 'Enter') el('save-token').click(); };
  el('lock').onclick = function () { needToken(); };
  el('save').onclick = save;
  el('close').onclick = function () { el('editor').hidden = true; };
  el('up').onclick = function () { load(parent(state.path)); };
  el('newdir').onclick = mkdir;
  el('file').onchange = function (e) { upload(e.target.files); e.target.value = ''; };

  el('rows').onclick = function (e) {
    var cell = e.target.closest('.name');
    var act = e.target.closest('.act');
    if (act) {
      var p = act.dataset.path;
      var a = act.dataset.act;
      if (a === 'rm') remove(p);
      else if (a === 'get') download(p);
      else if (a === 'edit') openEditor(p);
      else if (a === 'chmod') chmod(p, act.dataset.mode);
      return;
    }
    if (cell && cell.dataset.dir === 'true') load(cell.dataset.path);
  };

  el('crumbs').onclick = function (e) {
    var a = e.target.closest('a');
    if (!a) return;
    e.preventDefault();
    load(a.dataset.path);
  };

  // старт
  var saved = localStorage.getItem(KEY);
  if (saved) {
    state.token = saved;
    el('app').hidden = false;
    load('/');
  } else {
    needToken();
  }
})();
