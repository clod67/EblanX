#!/bin/sh
# Установка веб-сервера со статистикой на VK Capsule (AArch64 Linux).
#
# На капсуле одной строкой:
#   wget -qO- https://raw.githubusercontent.com/clod67/EblanX/main/install.sh | sh
#   curl -fsSL https://raw.githubusercontent.com/clod67/EblanX/main/install.sh | sh
#
# Диагностика (ничего не меняет):
#   wget -qO- .../install.sh | PROBE=1 sh
#
# Переменные (необязательно):
#   DEST=/data/capsule        куда ставить
#   REPO=clod67/EblanX REF=main   откуда брать файлы
#   BASE=https://...          свой базовый URL вместо raw.githubusercontent.com
#   DECODER=auto|base64|toybox|busybox|python|openssl|uudecode
#                             чем раскодировать бинарь (по умолчанию auto)
#
# Скрипт идемпотентен: повторный запуск обновляет файлы и перезапускает сервер.
set -e

REPO=${REPO:-clod67/EblanX}
REF=${REF:-main}
BASE=${BASE:-https://raw.githubusercontent.com/$REPO/$REF}
DEST=${DEST:-/data/capsule}

say() { echo "capsule: $*"; }
die() { echo "capsule: $*" >&2; exit 1; }

have() { command -v "$1" >/dev/null 2>&1; }

fetch() {
  _url=$1
  _out=$2
  if have curl; then curl -fsSL "$_url" -o "$_out"
  elif have wget; then wget -q -O "$_out" "$_url"
  elif have busybox; then busybox wget -q -O "$_out" "$_url"
  elif have toybox; then toybox wget -q -O "$_out" "$_url"
  else die "нет ни curl, ни wget (ни busybox/toybox) — качать нечем"
  fi
}

# Проверка, что получился ELF (а не HTML с ошибкой).
elf_ok() {
  [ -s "$1" ] || return 1
  if have od; then
    _m=$(od -An -tx1 -N4 "$1" 2>/dev/null | tr -d ' \n')
    [ "$_m" = "7f454c46" ]
    return $?
  fi
  if have hexdump; then
    _m=$(hexdump -n 4 -e '4/1 "%02x"' "$1" 2>/dev/null)
    [ "$_m" = "7f454c46" ]
    return $?
  fi
  # проверить нечем — доверяем размеру
  [ "$(wc -c <"$1")" -gt 1000 ]
}

# base64 -> бинарь. Успех проверяем по ELF-магии, а не по коду возврата.
try_base64() {
  have base64 || return 1
  base64 -d "$_in" >"$_out" 2>/dev/null || base64 --decode "$_in" >"$_out" 2>/dev/null || true
  elf_ok "$_out"
}

# Android: base64 живёт как апплет toybox, отдельного файла в PATH может не быть
try_toybox() {
  have toybox || return 1
  toybox base64 -d "$_in" >"$_out" 2>/dev/null || true
  elf_ok "$_out"
}

try_busybox() {
  have busybox || return 1
  busybox base64 -d "$_in" >"$_out" 2>/dev/null || true
  elf_ok "$_out"
}

try_python() {
  for _py in python3 python; do
    if have "$_py"; then
      "$_py" -c 'import base64,sys;open(sys.argv[2],"wb").write(base64.b64decode(open(sys.argv[1],"rb").read()))' \
        "$_in" "$_out" 2>/dev/null || true
      elf_ok "$_out" && return 0
      rm -f "$_out"
    fi
  done
  return 1
}

try_openssl() {
  have openssl || return 1
  openssl base64 -d -A -in "$_in" -out "$_out" 2>/dev/null \
    || openssl enc -d -base64 -in "$_in" -out "$_out" 2>/dev/null || true
  elf_ok "$_out"
}

try_uudecode() {
  have uudecode || return 1
  uudecode -o "$_out" "$_in" 2>/dev/null || true
  elf_ok "$_out"
}

want() { [ "${DECODER:-auto}" = "auto" ] || [ "${DECODER:-auto}" = "$1" ]; }

decode() {
  _in=$1
  _out=$2
  rm -f "$_out"
  if want base64;   then try_base64   && return 0; rm -f "$_out"; fi
  if want toybox;   then try_toybox   && return 0; rm -f "$_out"; fi
  if want busybox;  then try_busybox  && return 0; rm -f "$_out"; fi
  if want python;   then try_python   && return 0; rm -f "$_out"; fi
  if want openssl;  then try_openssl  && return 0; rm -f "$_out"; fi
  if want uudecode; then try_uudecode && return 0; rm -f "$_out"; fi
  return 1
}

diagnose() {
  echo "--- диагностика ---" >&2
  echo "uname: $(uname -a 2>/dev/null)" >&2
  echo "PATH: $PATH" >&2
  echo "DECODER: ${DECODER:-auto}" >&2
  for c in base64 toybox busybox openssl python3 python uudecode curl wget od hexdump tr head sed; do
    _p=$(command -v "$c" 2>/dev/null || echo '-')
    echo "  $c = $_p" >&2
  done
  if have toybox; then
    echo "toybox base64: $(toybox base64 --help 2>&1 | head -n 1)" >&2
  fi
  if [ -n "$1" ] && [ -f "$1" ]; then
    echo "первые байты $(basename "$1") ($(wc -c <"$1") байт):" >&2
    head -c 120 "$1" 2>/dev/null >&2
    echo >&2
  fi
  echo "--- конец диагностики ---" >&2
}

if [ "${PROBE:-0}" = "1" ]; then
  say "режим диагностики, файлы не трогаю"
  diagnose ""
  exit 0
fi

mkdir -p "$DEST/www" || die "не могу создать $DEST (нужен root?)"
TMP="$DEST/.install.$$"
rm -rf "$TMP"
mkdir -p "$TMP/www"

say "источник: $BASE"
say "назначение: $DEST"

fetch "$BASE/capsule-httpd.b64" "$TMP/capsule-httpd.b64" || die "не скачался capsule-httpd.b64"
decode "$TMP/capsule-httpd.b64" "$TMP/capsule-httpd" || {
  say "не смог раскодировать base64: подходящего декодера нет или файл битый" >&2
  diagnose "$TMP/capsule-httpd.b64"
  rm -rf "$TMP"
  die "пришли вывод диагностики выше — подберём способ"
}
say "бинарь распакован: $(wc -c <"$TMP/capsule-httpd") байт"
chmod 755 "$TMP/capsule-httpd"

for f in start.sh stop.sh status.sh; do
  fetch "$BASE/$f" "$TMP/$f" || die "не скачался $f"
  chmod 755 "$TMP/$f"
done

for f in index.html style.css app.js; do
  fetch "$BASE/www/$f" "$TMP/www/$f" || die "не скачался www/$f"
done

# Останавливаем до замены бинаря: иначе ETXTBSY на работающем файле.
if [ -x "$DEST/stop.sh" ]; then sh "$DEST/stop.sh" >/dev/null 2>&1 || true; fi

rm -f "$DEST/capsule-httpd"
mv "$TMP/capsule-httpd" "$DEST/capsule-httpd"
for f in start.sh stop.sh status.sh; do mv "$TMP/$f" "$DEST/$f"; done
for f in index.html style.css app.js; do mv "$TMP/www/$f" "$DEST/www/$f"; done
rm -rf "$TMP"

if sh "$DEST/start.sh"; then
  IP=$(hostname -I 2>/dev/null | tr ' ' '\n' | head -n 1)
  [ -n "$IP" ] || IP="<IP капсулы>"
  say "готово: http://$IP:8080  (статистика: http://$IP:8080/api/stats)"
else
  say "файлы на месте, но сервер не запустился — смотри $DEST/capsule-httpd.log"
  exit 1
fi
