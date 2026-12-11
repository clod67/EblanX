#!/bin/sh
# Запуск capsule-httpd. Пути берутся от каталога самого скрипта,
# поэтому работает и из /data/capsule, и из любого другого места.
BASE=$(cd "$(dirname "$0")" 2>/dev/null && pwd) || BASE=/data/capsule
BIN="$BASE/capsule-httpd"
PID="$BASE/capsule-httpd.pid"
LOG="$BASE/capsule-httpd.log"

if [ ! -x "$BIN" ]; then echo "нет $BIN"; exit 1; fi
mkdir -p "$BASE/www"
if [ -f "$PID" ] && kill -0 "$(cat "$PID")" 2>/dev/null; then
  echo "capsule-httpd already running (PID $(cat "$PID"))"
  exit 0
fi
chmod 755 "$BIN"
nohup "$BIN" >>"$LOG" 2>&1 </dev/null &
echo $! > "$PID"
sleep 1
if kill -0 "$(cat "$PID")" 2>/dev/null; then
  echo "Started; PID $(cat "$PID"); http://0.0.0.0:8080  stats: /api/stats"
else
  echo "Failed; see $LOG"; exit 1
fi
