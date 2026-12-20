#!/bin/sh
# Запуск capsule-httpd. Пути берутся от каталога самого скрипта,
# поэтому работает и из /data/capsule, и из любого другого места.
BASE=$(cd "$(dirname "$0")" 2>/dev/null && pwd) || BASE=/data/capsule
BIN="$BASE/capsule-httpd"
PID="$BASE/capsule-httpd.pid"
LOG="$BASE/capsule-httpd.log"

if [ ! -f "$BIN" ]; then echo "нет $BIN"; exit 1; fi
[ -x "$BIN" ] || chmod 755 "$BIN" 2>/dev/null
if [ ! -x "$BIN" ]; then echo "$BIN не исполняемый — chmod 755 не помог"; exit 1; fi
mkdir -p "$BASE/www"

# Отвечает ли порт на самом деле (pid-файл врёт после перезагрузки и смены pid).
alive() {
  if command -v wget >/dev/null 2>&1; then
    wget -q -O - "http://127.0.0.1:8080/api/stats" 2>/dev/null | head -c 20 | grep -q ts && return 0
  elif command -v busybox >/dev/null 2>&1; then
    busybox wget -q -O - "http://127.0.0.1:8080/api/stats" 2>/dev/null | head -c 20 | grep -q ts && return 0
  fi
  return 1
}

if [ -f "$PID" ]; then
  P=$(cat "$PID" 2>/dev/null)
  if [ -n "$P" ] && kill -0 "$P" 2>/dev/null; then
    if alive; then echo "уже работает, PID $P"; exit 0; fi
    # процесс есть, а порт молчит: значит висит мёртвый экземпляр
    kill "$P" 2>/dev/null
    sleep 1
    kill -9 "$P" 2>/dev/null
  fi
  rm -f "$PID"
fi

chmod 755 "$BIN"
nohup "$BIN" >>"$LOG" 2>&1 </dev/null &
echo $! >"$PID"
sleep 1

i=0
while [ $i -lt 5 ]; do
  if alive; then
    echo "запущен; PID $(cat "$PID"); http://0.0.0.0:8080  статистика: /api/stats"
    exit 0
  fi
  i=$((i + 1))
  sleep 1
done

echo "не запустился — вот что в $LOG:"
tail -n 10 "$LOG" 2>/dev/null || cat "$LOG"
exit 1
