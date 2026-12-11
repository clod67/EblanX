#!/bin/sh
BASE=$(cd "$(dirname "$0")" 2>/dev/null && pwd) || BASE=/data/capsule
PID="$BASE/capsule-httpd.pid"
if [ -f "$PID" ] && kill -0 "$(cat "$PID")" 2>/dev/null; then
  echo "running: PID $(cat "$PID")"
else
  echo "stopped"
fi
