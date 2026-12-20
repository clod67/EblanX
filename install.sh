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
#   DECODER=auto|base64|toybox|busybox|awk|python|openssl|uudecode|octet
#                             чем раскодировать бинарь (по умолчанию auto)
#
# Скрипт идемпотентен: повторный запуск обновляет файлы и перезапускает сервер.
set -e

REPO=${REPO:-clod67/EblanX}
REF=${REF:-main}
BASE=${BASE:-https://raw.githubusercontent.com/$REPO/$REF}
DEST=${DEST:-/data/capsule}
WANT_SHA=""

say() { echo "capsule: $*"; }
die() { echo "capsule: $*" >&2; exit 1; }

have() { command -v "$1" >/dev/null 2>&1; }

# --- загрузка -------------------------------------------------------------
try_download() {
  case $1 in
    curl)         have curl    || return 1; curl -fsSL "$2" -o "$3" 2>/dev/null ;;
    wget)         have wget    || return 1; wget -q -O "$3" "$2" 2>/dev/null ;;
    busybox-wget) have busybox || return 1; busybox wget -q -O "$3" "$2" 2>/dev/null ;;
    toybox-wget)  have toybox  || return 1; toybox wget -q -O "$3" "$2" 2>/dev/null ;;
    *) return 1 ;;
  esac
}

# Текст без NUL-байтов: ловит загрузчик, отдавший верную длину с пустым телом.
looks_text() {
  [ -s "$1" ] || return 1
  _size=$(wc -c <"$1")
  _text=$(tr -d '\000' <"$1" | wc -c)
  [ "$_size" = "$_text" ]
}

available() {
  case $1 in
    curl)         have curl ;;
    wget)         have wget ;;
    busybox-wget) have busybox ;;
    toybox-wget)  have toybox ;;
    *) return 1 ;;
  esac
}

# Перебираем загрузчики до первого осмысленного файла.
# Имена переменных с префиксом _f: функция вызывается и из декодеров, нельзя
# затирать $_in/$_out.
fetch_text() {
  _fu=$1
  _fo=$2
  for _fdl in curl wget busybox-wget toybox-wget; do
    available "$_fdl" || continue
    rm -f "$_fo"
    try_download "$_fdl" "$_fu" "$_fo" || continue
    if [ -s "$_fo" ] && looks_text "$_fo"; then DL=$_fdl; return 0; fi
    say "загрузчик $_fdl отдал битый файл ($(wc -c <"$_fo" 2>/dev/null || echo 0) байт), пробую следующий"
  done
  return 1
}

# --- проверки результата ---------------------------------------------------
# Быстрая отбраковка: наш ELF весит ~21 КБ, мусор обычно меньше или это HTML.
elf_ok() {
  [ -s "$1" ] || return 1
  [ "$(wc -c <"$1")" -gt 10000 ] || return 1
  if have od; then
    _m=$(od -An -tx1 -N4 "$1" 2>/dev/null | tr -d ' \n')
    if [ -n "$_m" ]; then
      [ "$_m" = "7f454c46" ]
      return $?
    fi
  fi
  # hexdump только подтверждает, но не отбраковывает: урезанные сборки не знают -C
  if have hexdump; then
    _l=$(hexdump -C "$1" 2>/dev/null | head -n 1 | tr -s ' ')
    case $_l in
      *"7f 45 4c 46"*) return 0 ;;
    esac
  fi
  return 0
}

sha_of() {
  if have sha256sum; then sha256sum "$1" 2>/dev/null
  elif have busybox; then busybox sha256sum "$1" 2>/dev/null
  elif have shasum; then shasum -a 256 "$1" 2>/dev/null
  elif have openssl; then openssl dgst -sha256 "$1" 2>/dev/null
  else echo ""
  fi
}

# Точная проверка распакованного: ELF плюс, если можем, сверка sha256.
check_bin() {
  elf_ok "$1" || return 1
  if [ -n "$WANT_SHA" ]; then
    _got=$(sha_of "$1")
    if [ -n "$_got" ]; then
      _got=${_got%% *}
      [ "$_got" = "$WANT_SHA" ] || return 1
    fi
  fi
  return 0
}

hexpreview() {
  _o=""
  if have hexdump; then _o=$(hexdump -C "$1" 2>/dev/null | head -n 3); fi
  if [ -z "$_o" ] && have hd; then _o=$(hd "$1" 2>/dev/null | head -n 3); fi
  if [ -z "$_o" ] && have od; then _o=$(od -An -tx1 -N48 "$1" 2>/dev/null); fi
  if [ -z "$_o" ]; then _o=$(head -c 48 "$1" 2>/dev/null | tr -c '[:print:]\n' '.'); fi
  if [ -n "$_o" ]; then printf '%s\n' "$_o"; fi
  return 0
}

# --- base64 -> бинарь ------------------------------------------------------
# Каждая стратегия проверяет результат делом (ELF + sha256), а не кодом возврата.
try_base64() {
  have base64 || return 1
  base64 -d "$_in" >"$_out" 2>/dev/null || base64 --decode "$_in" >"$_out" 2>/dev/null || true
  check_bin "$_out"
}

# Android/toybox: base64 живёт апплетом, отдельного файла в PATH нет
try_toybox() {
  have toybox || return 1
  toybox base64 -d "$_in" >"$_out" 2>/dev/null || true
  check_bin "$_out"
}

try_busybox() {
  have busybox || return 1
  busybox base64 -d "$_in" >"$_out" 2>/dev/null || true
  check_bin "$_out"
}

# awk есть почти везде, даже когда base64-апплета нет.
try_awk() {
  if have awk; then _awk=awk
  elif have busybox; then _awk="busybox awk"
  else return 1; fi
  LC_ALL=C $_awk '
    BEGIN {
      alpha = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
      for (i = 1; i <= 64; i++) val[substr(alpha, i, 1)] = i - 1
      buf = 0; bits = 0
    }
    {
      line = $0
      gsub(/[^A-Za-z0-9+\/=]/, "", line)
      n = length(line)
      for (i = 1; i <= n; i++) {
        c = substr(line, i, 1)
        if (c == "=") continue
        if (!(c in val)) continue
        buf = buf * 64 + val[c]
        bits += 6
        if (bits >= 8) {
          bits -= 8
          byte = int(buf / (2 ^ bits))
          buf = buf - byte * (2 ^ bits)
          printf "%c", byte
        }
      }
    }
  ' "$_in" >"$_out" 2>/dev/null || true
  check_bin "$_out"
}

try_python() {
  for _py in python3 python; do
    if have "$_py"; then
      "$_py" -c 'import base64,sys;open(sys.argv[2],"wb").write(base64.b64decode(open(sys.argv[1],"rb").read()))' \
        "$_in" "$_out" 2>/dev/null || true
      check_bin "$_out" && return 0
      rm -f "$_out"
    fi
  done
  return 1
}

try_openssl() {
  have openssl || return 1
  openssl base64 -d -A -in "$_in" -out "$_out" 2>/dev/null \
    || openssl enc -d -base64 -in "$_in" -out "$_out" 2>/dev/null || true
  check_bin "$_out"
}

try_uudecode() {
  have uudecode || return 1
  uudecode -o "$_out" "$_in" 2>/dev/null || true
  check_bin "$_out"
}

# Крайний случай: в прошивке нет вообще ничего, кроме sh, printf и read.
# Тогда бинарь берём как \0NNN-последовательности и печатаем встроенным printf.
try_octet() {
  _oct_path="${_in%/*}/capsule-httpd.oct"
  if [ ! -s "$_oct_path" ]; then
    fetch_text "$BASE/capsule-httpd.oct" "$_oct_path" || return 1
  fi
  rm -f "$_out"
  while IFS= read -r _oct_line; do
    printf '%b' "$_oct_line" >>"$_out"
  done <"$_oct_path"
  check_bin "$_out"
}

want() { [ "${DECODER:-auto}" = "auto" ] || [ "${DECODER:-auto}" = "$1" ]; }

# Какой инструмент нужен стратегии (пусто = такого инструмента тут нет).
strategy_tool() {
  case $1 in
    base64)   have base64   && echo base64 ;;
    toybox)   have toybox   && echo toybox ;;
    busybox)  have busybox  && echo busybox ;;
    awk)      if have awk; then echo awk; elif have busybox; then echo "busybox awk"; fi ;;
    python)   if have python3; then echo python3; elif have python; then echo python; fi ;;
    openssl)  have openssl  && echo openssl ;;
    uudecode) have uudecode && echo uudecode ;;
    octet)    have printf   && echo printf ;;
  esac
}

attempt() {
  _name=$1
  want "$_name" || return 1
  if [ -z "$(strategy_tool "$_name")" ]; then TRACE="$TRACE $_name:нет"; return 1; fi
  if "try_$_name"; then TRACE="$TRACE $_name:ok"; return 0; fi
  TRACE="$TRACE $_name:не вышло"
  rm -f "$_out"
  return 1
}

decode() {
  _in=$1
  _out=$2
  TRACE=""
  rm -f "$_out"
  attempt base64   && return 0
  attempt toybox   && return 0
  attempt busybox  && return 0
  attempt awk      && return 0
  attempt python   && return 0
  attempt openssl  && return 0
  attempt uudecode && return 0
  attempt octet    && return 0
  say "попытки:${TRACE}" >&2
  return 1
}

# --- диагностика -----------------------------------------------------------
diagnose() {
  echo "--- диагностика ---" >&2
  echo "uname: $(uname -a 2>/dev/null)" >&2
  echo "PATH: $PATH" >&2
  echo "DECODER: ${DECODER:-auto}  WANT_SHA: ${WANT_SHA:-нет}" >&2
  for c in base64 toybox busybox awk openssl python3 python uudecode curl wget od hexdump tr head printf sha256sum; do
    echo "  $c = $(command -v "$c" 2>/dev/null || echo '-')" >&2
  done
  if have busybox; then
    echo "busybox: $(busybox 2>&1 | head -n 1)" >&2
    echo "апплеты: $(busybox --list 2>/dev/null | tr '\n' ' ' | head -c 400)" >&2
  fi
  if [ -n "$1" ] && [ -f "$1" ]; then
    echo "$(basename "$1"): $(wc -c <"$1") байт, первые байты:" >&2
    hexpreview "$1"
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

# Ожидаемая сумма — до распаковки: по ней же выбираем удачный декодер.
if fetch_text "$BASE/capsule-httpd.sha256" "$TMP/capsule-httpd.sha256" 2>/dev/null; then
  read -r WANT_SHA _rest <"$TMP/capsule-httpd.sha256" || true
  say "ожидаемый sha256: ${WANT_SHA:-?}"
else
  say "capsule-httpd.sha256 не скачался, сверять буду только размер и ELF"
fi

fetch_text "$BASE/capsule-httpd.b64" "$TMP/capsule-httpd.b64" || {
  say "не смог скачать capsule-httpd.b64 целиком ни одним загрузчиком" >&2
  diagnose "$TMP/capsule-httpd.b64"
  rm -rf "$TMP"
  die "см. диагностику выше"
}
say "скачано $DL: $(wc -c <"$TMP/capsule-httpd.b64") байт base64"

decode "$TMP/capsule-httpd.b64" "$TMP/capsule-httpd" || {
  say "не смог раскодировать base64" >&2
  diagnose "$TMP/capsule-httpd.b64"
  rm -rf "$TMP"
  die "см. диагностику выше; можно форсировать декодер, например DECODER=awk"
}
say "распаковано: $(wc -c <"$TMP/capsule-httpd") байт"
if [ -n "$WANT_SHA" ]; then say "sha256 сошёлся"; fi
chmod 755 "$TMP/capsule-httpd"

for f in start.sh stop.sh status.sh autostart.sh; do
  fetch_text "$BASE/$f" "$TMP/$f" || die "не скачался $f"
  chmod 755 "$TMP/$f"
done

for f in index.html style.css app.js files.html files.js led.html led.js; do
  fetch_text "$BASE/www/$f" "$TMP/www/$f" || die "не скачался www/$f"
done

# Токен файлового менеджера: создаём один раз, дальше не трогаем.
TOKEN_FILE="$DEST/auth.token"
if [ ! -s "$TOKEN_FILE" ]; then
  T=$( ( date +%s%N 2>/dev/null || date +%s; head -c 32 /dev/urandom 2>/dev/null ) | sha256sum 2>/dev/null )
  T=${T%% *}
  T=$(printf '%.32s' "${T:-fallback-token}")
  ( umask 077; printf '%s\n' "$T" >"$TOKEN_FILE" ) || die "не смог записать $TOKEN_FILE"
  TOKEN_MSG="создан новый токен"
else
  T=$(head -n 1 "$TOKEN_FILE" 2>/dev/null)
  TOKEN_MSG="токен уже был"
fi
say "$TOKEN_MSG: $T"

# Останавливаем до замены бинаря: иначе ETXTBSY на работающем файле.
if [ -x "$DEST/stop.sh" ]; then sh "$DEST/stop.sh" >/dev/null 2>&1 || true; fi

rm -f "$DEST/capsule-httpd"
mv "$TMP/capsule-httpd" "$DEST/capsule-httpd"
for f in start.sh stop.sh status.sh autostart.sh; do mv "$TMP/$f" "$DEST/$f"; done
for f in index.html style.css app.js files.html files.js led.html led.js; do mv "$TMP/www/$f" "$DEST/www/$f"; done
rm -rf "$TMP"

if sh "$DEST/start.sh"; then
  IP=$(hostname -I 2>/dev/null | tr ' ' '\n' | head -n 1)
  [ -n "$IP" ] || IP="<IP капсулы>"
  say "статистика: http://$IP:8080"
  say "файлы:      http://$IP:8080/files.html"
  say "кольцо:     http://$IP:8080/led.html"
  say "токен:      $T"
  # Автозапуск при загрузке: сам найдёт init.d / оверлей / systemd.
  if sh "$DEST/autostart.sh" install; then
    :
  else
    say "автозапуск не прописался — попробуй вручную: sh $DEST/autostart.sh status"
  fi
else
  say "файлы на месте, но сервер не запустился — смотри $DEST/capsule-httpd.log"
  exit 1
fi
