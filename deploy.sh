#!/bin/sh
# Push the server + site to the capsule over ADB and restart it.
# Usage: ./deploy.sh
set -e

BASE=/data/capsule
DIR="$(cd "$(dirname "$0")" && pwd)"
ADB="${ADB:-adb}"

if [ ! -f "$DIR/capsule-httpd" ]; then
  echo "capsule-httpd missing, run ./build.sh first" >&2
  exit 1
fi

"$ADB" shell mkdir -p "$BASE/www"
"$ADB" push "$DIR/capsule-httpd" "$BASE/capsule-httpd"
"$ADB" push "$DIR/start.sh" "$BASE/start.sh"
"$ADB" push "$DIR/stop.sh" "$BASE/stop.sh"
"$ADB" push "$DIR/status.sh" "$BASE/status.sh"
"$ADB" push "$DIR/www/." "$BASE/www/"
"$ADB" shell chmod 755 "$BASE/capsule-httpd" "$BASE/start.sh" "$BASE/stop.sh" "$BASE/status.sh"
"$ADB" shell "$BASE/stop.sh" || true
"$ADB" shell "$BASE/start.sh"
"$ADB" shell "$BASE/status.sh"
