#!/bin/sh
# Установка веб-сервера со статистикой на VK Capsule (AArch64 Linux).
#
# На капсуле одной строкой:
#   wget -qO- https://raw.githubusercontent.com/clod67/EblanX/main/install.sh | sh
#   curl -fsSL https://raw.githubusercontent.com/clod67/EblanX/main/install.sh | sh
#
# Переменные (необязательно):
#   DEST=/data/capsule        куда ставить
#   REPO=clod67/EblanX REF=main   откуда брать файлы
#   BASE=https://...          свой базовый URL вместо raw.githubusercontent.com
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
  else die "нет ни curl, ни wget, ни busybox — качать нечем"
  fi
}

# base64 -d / busybox base64 -d / openssl: что найдётся
decode() {
  _in=$1
  _out=$2
  rm -f "$_out"
  if have base64; then
    base64 -d "$_in" >"$_out" 2>/dev/null || base64 --decode "$_in" >"$_out" 2>/dev/null || true
  fi
  if [ ! -s "$_out" ] && have busybox; then
    busybox base64 -d "$_in" >"$_out" 2>/dev/null || true
  fi
  if [ ! -s "$_out" ] && have openssl; then
    openssl base64 -d -in "$_in" -out "$_out" 2>/dev/null || true
  fi
  [ -s "$_out" ]
}

is_elf() {
  [ -s "$1" ] || return 1
  _m=$(od -An -tx1 -N4 "$1" 2>/dev/null | tr -d ' \n')
  [ "$_m" = "7f454c46" ]
}

mkdir -p "$DEST/www" || die "не могу создать $DEST (нужен root?)"
TMP="$DEST/.install.$$"
rm -rf "$TMP"
mkdir -p "$TMP/www"

say "источник: $BASE"
say "назначение: $DEST"

fetch "$BASE/capsule-httpd.b64" "$TMP/capsule-httpd.b64" || die "не скачался capsule-httpd.b64"
decode "$TMP/capsule-httpd.b64" "$TMP/capsule-httpd" || die "не раскодировал base64 (нет base64/busybox/openssl?)"
is_elf "$TMP/capsule-httpd" || die "скачался не ELF — проверь REPO/REF"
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
