#!/bin/sh
BASE=$(cd "$(dirname "$0")" 2>/dev/null && pwd) || BASE=/data/capsule
PID="$BASE/capsule-httpd.pid"
if [ ! -f "$PID" ]; then echo "pid-файла нет"; exit 1; fi
P=$(cat "$PID" 2>/dev/null)
if [ -n "$P" ]; then
  kill "$P" 2>/dev/null || true
  i=0
  while [ $i -lt 3 ] && kill -0 "$P" 2>/dev/null; do
    i=$((i + 1))
    sleep 1
  done
  kill -9 "$P" 2>/dev/null || true
fi
rm -f "$PID"
echo "остановлен PID $P"
