#!/bin/sh
# Автозапуск capsule-httpd при загрузке капсулы.
#   sh autostart.sh            — поставить (или проверить, что уже стоит)
#   sh autostart.sh install    — то же
#   sh autostart.sh remove     — убрать
#   sh autostart.sh status     — показать, что найдено и куда прописано
#   sh autostart.sh start|stop — дёрнуть сервис вручную, как это делает init
#
# Прошивки разные, поэтому пробуем по очереди:
#   1. buildroot/busybox init: /etc/init.d/S99capsule-httpd
#   2. тот же init, но /etc только через оверлей: /data/overlay/upper/etc/init.d
#   3. systemd: /etc/systemd/system/capsule-httpd.service
# Что получилось — печатается в конце.

BASE=$(cd "$(dirname "$0")" 2>/dev/null && pwd) || BASE=/data/capsule
NAME=capsule-httpd
SVC=S99capsule-httpd
UNIT=capsule-httpd.service
MARK="# eblan-autostart"

say() { echo "autostart: $*"; }

INITD=""
for d in /data/overlay/upper/etc/init.d /etc/init.d /data/overlay/etc/init.d; do
  [ -d "$d" ] || continue
  if ( : >"$d/.eblan-probe" ) 2>/dev/null; then
    rm -f "$d/.eblan-probe"
    INITD="$d"
    break
  fi
done

SYSTEMD=""
if [ -d /etc/systemd/system ] && command -v systemctl >/dev/null 2>&1; then
  if ( : >/etc/systemd/system/.eblan-probe ) 2>/dev/null; then
    rm -f /etc/systemd/system/.eblan-probe
    SYSTEMD=/etc/systemd/system
  fi
fi

initd_script() {
  cat <<EOF
#!/bin/sh
$MARK
# Запуск веб-сервера капсулы. Ставится и снимается autostart.sh.
case "\$1" in
  start)   sh "$BASE/start.sh" ;;
  stop)    sh "$BASE/stop.sh" 2>/dev/null || true ;;
  restart) sh "$BASE/stop.sh" 2>/dev/null || true; sh "$BASE/start.sh" ;;
  status)  sh "$BASE/status.sh" 2>/dev/null || true ;;
  *)       echo "usage: \$0 start|stop|restart|status"; exit 1 ;;
esac
EOF
}

unit_file() {
  cat <<EOF
$MARK
[Unit]
Description=EBLAN capsule-httpd (stats, files, ring)
After=network.target

[Service]
Type=forking
ExecStart=/bin/sh $BASE/start.sh
ExecStop=/bin/sh $BASE/stop.sh
PIDFile=$BASE/$NAME.pid
Restart=no

[Install]
WantedBy=multi-user.target
EOF
}

install_it() {
  if [ -n "$SYSTEMD" ]; then
    unit_file >"$SYSTEMD/$UNIT" || { say "не смог записать $SYSTEMD/$UNIT"; exit 1; }
    ln -sf "/etc/systemd/system/$UNIT" "/etc/systemd/system/multi-user.target.wants/$UNIT" 2>/dev/null ||
      mkdir -p /etc/systemd/system/multi-user.target.wants 2>/dev/null
    ln -sf "/etc/systemd/system/$UNIT" "/etc/systemd/system/multi-user.target.wants/$UNIT" 2>/dev/null || true
    systemctl daemon-reload 2>/dev/null || true
    systemctl enable "$UNIT" 2>/dev/null || true
    say "прописан systemd: $SYSTEMD/$UNIT"
    say "проверить: systemctl status $NAME"
    return 0
  fi
  if [ -n "$INITD" ]; then
    initd_script >"$INITD/$SVC" || { say "не смог записать $INITD/$SVC"; exit 1; }
    chmod 755 "$INITD/$SVC" 2>/dev/null || true
    say "прописан init-скрипт: $INITD/$SVC"
    say "проверить: $INITD/$SVC status"
    return 0
  fi
  say "не нашёл, чем тут запускают сервисы"
  say "нет ни /etc/init.d (на запись), ни оверлея /data/overlay/upper/etc/init.d, ни systemd"
  say "пришли вывод: ls -ld /etc/init.d /data/overlay /data/overlay/upper/etc/init.d 2>&1"
  exit 1
}

remove_it() {
  done_any=0
  if [ -n "$SYSTEMD" ] || [ -f "/etc/systemd/system/$UNIT" ]; then
    systemctl disable "$UNIT" 2>/dev/null || true
    rm -f "/etc/systemd/system/multi-user.target.wants/$UNIT" "/etc/systemd/system/$UNIT" 2>/dev/null
    say "убрал systemd: $UNIT"
    done_any=1
  fi
  for d in "$INITD" /data/overlay/upper/etc/init.d /etc/init.d /data/overlay/etc/init.d; do
    [ -n "$d" ] || continue
    if [ -f "$d/$SVC" ]; then
      rm -f "$d/$SVC" 2>/dev/null && { say "убрал $d/$SVC"; done_any=1; }
    fi
  done
  [ "$done_any" = 1 ] || say "ничего не было прописано"
  return 0
}

show_status() {
  say "каталог: $BASE"
  for d in /data/overlay/upper/etc/init.d /etc/init.d /data/overlay/etc/init.d; do
    if [ -d "$d" ]; then
      if ( : >"$d/.eblan-probe" ) 2>/dev/null; then
        rm -f "$d/.eblan-probe"
        say "  $d — есть, пишется"
      else
        say "  $d — есть, только чтение"
      fi
    fi
  done
  [ -d /etc/systemd/system ] && say "  /etc/systemd/system — есть"
  [ -f "/etc/systemd/system/$UNIT" ] && say "стоит systemd-юнит $UNIT"
  for d in /data/overlay/upper/etc/init.d /etc/init.d /data/overlay/etc/init.d; do
    [ -f "$d/$SVC" ] && say "стоит init-скрипт $d/$SVC"
  done
  say "сервер сейчас: $(sh "$BASE/status.sh" 2>/dev/null | head -n 1)"
}

case "${1:-install}" in
  install|"") install_it ;;
  remove|uninstall) remove_it ;;
  status) show_status ;;
  start)
    if [ -n "$INITD" ] && [ -f "$INITD/$SVC" ]; then sh "$INITD/$SVC" start
    elif [ -f "/etc/systemd/system/$UNIT" ]; then systemctl start "$NAME"
    else sh "$BASE/start.sh"; fi ;;
  stop)
    if [ -n "$INITD" ] && [ -f "$INITD/$SVC" ]; then sh "$INITD/$SVC" stop
    elif [ -f "/etc/systemd/system/$UNIT" ]; then systemctl stop "$NAME"
    else sh "$BASE/stop.sh"; fi ;;
  *) echo "usage: $0 install|remove|status|start|stop"; exit 1 ;;
esac
