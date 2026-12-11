#!/bin/sh
BASE=$(cd "$(dirname "$0")" 2>/dev/null && pwd) || BASE=/data/capsule
PID="$BASE/capsule-httpd.pid"
if [ ! -f "$PID" ]; then echo "PID file not found"; exit 1; fi
P=$(cat "$PID")
kill "$P" 2>/dev/null || true
rm -f "$PID"
echo "Stopped PID $P"
