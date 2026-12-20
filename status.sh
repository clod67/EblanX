#!/bin/sh
# Состояние сервера и самопроверка: отвечает ли он на самом деле.
BASE=$(cd "$(dirname "$0")" 2>/dev/null && pwd) || BASE=/data/capsule
PID="$BASE/capsule-httpd.pid"
LOG="$BASE/capsule-httpd.log"
TOK="$BASE/auth.token"

if [ -f "$PID" ] && kill -0 "$(cat "$PID")" 2>/dev/null; then
  echo "процесс: живой, PID $(cat "$PID")"
else
  if [ -f "$PID" ]; then
    echo "процесс: мёртвый (в pid-файле $(cat "$PID"))"
  else
    echo "процесс: нет pid-файла"
  fi
fi

if [ -x "$BASE/capsule-httpd" ]; then
  echo "бинарь:  $(wc -c <"$BASE/capsule-httpd") байт, $BASE/capsule-httpd"
else
  echo "бинарь:  НЕТ $BASE/capsule-httpd"
fi

echo "адреса:  $(hostname -I 2>/dev/null | tr ' ' '\n' | grep -v '^$' | tr '\n' ' ')"

if command -v wget >/dev/null 2>&1; then
  _s=$(wget -q -O - "http://127.0.0.1:8080/api/stats" 2>/dev/null | head -c 40)
elif command -v busybox >/dev/null 2>&1; then
  _s=$(busybox wget -q -O - "http://127.0.0.1:8080/api/stats" 2>/dev/null | head -c 40)
else
  _s=""
fi

if [ -n "$_s" ]; then
  echo "порт:    отвечает — $_s"
else
  echo "порт:    НЕ отвечает на 127.0.0.1:8080"
fi

if [ -s "$TOK" ]; then
  T=$(head -n 1 "$TOK")
  T=${T%% *}
  echo "токен:   ${#T} символов"
  if command -v wget >/dev/null 2>&1; then
    echo "файлы:   $(wget -q -O - "http://127.0.0.1:8080/api/fs?path=/&t=$T" 2>/dev/null | head -c 160)"
    echo "кольцо:  $(wget -q -O - "http://127.0.0.1:8080/api/led?t=$T" 2>/dev/null | head -c 260)"
  fi
else
  echo "токен:   нет $TOK"
fi

if [ -f "$LOG" ]; then
  echo "--- последние строки $LOG ---"
  tail -n 10 "$LOG" 2>/dev/null || cat "$LOG"
fi
