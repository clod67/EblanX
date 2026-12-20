#!/bin/sh
# Автозапуск capsule-httpd при загрузке капсулы.
#
#   sh autostart.sh             — поставить (то же, что install)
#   sh autostart.sh status      — что уже стоит
#   sh autostart.sh probe       — чем на этой прошивке вообще запускают сервисы
#   sh autostart.sh remove      — снять автозапуск
#   sh autostart.sh start|stop  — дёрнуть сервис вручную, как это делает init
#
# Прошивки разные, поэтому пробуем по очереди и печатаем, чем получилось:
#   1. /etc/init.d/S99capsule-httpd           (buildroot, busybox init)
#   2. /data/overlay/upper/etc/init.d/...     (та же схема, /etc через оверлей)
#   3. /data/overlay/etc/init.d/...
#   4. /etc/rc.local                          (дописываем запуск)
#   5. /data/local/userinit.sh                (android-подобные прошивки)
#   6. /system/etc/init/riba-httpd.rc         (android init, если /system на запись)
#   7. systemd                                (на всякий случай)

BASE=$(cd "$(dirname "$0")" 2>/dev/null && pwd) || BASE=/data/capsule
NAME=capsule-httpd
SVC=S99capsule-httpd
UNIT=capsule-httpd.service
MARK="# riba-autostart"
# до переименования метка была такой — по ней снимаем старые следы
MARK_OLD="# eblan-autostart"

say() { echo "autostart: $*"; }
writable() { ( : >"$1/.riba-probe" ) 2>/dev/null && { rm -f "$1/.riba-probe"; return 0; }; return 1; }
has_mark() { grep -q -e "$MARK" -e "$MARK_OLD" "$1" 2>/dev/null; }

initd_target() {
  for d in /data/overlay/upper/etc/init.d /etc/init.d /data/overlay/etc/init.d; do
    [ -d "$d" ] || continue
    writable "$d" && { echo "$d"; return 0; }
  done
  return 1
}

initd_script() {
  cat <<EOF
#!/bin/sh
$MARK
# Веб-сервер капсулы. Ставится и снимается autostart.sh.
case "\$1" in
  start)   sh "$BASE/start.sh" >/dev/null 2>&1 & ;;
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
Description=RIBA capsule-httpd (stats, files, ring)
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

rc_line() { printf '%s\nsh %s/start.sh >/dev/null 2>&1 &\n' "$MARK" "$BASE"; }

# Дописать запуск в существующий скрипт (rc.local / userinit.sh), один раз.
append_hook() {
  f=$1
  has_mark "$f" && return 0
  rc_line >>"$f" 2>/dev/null || return 1
  return 0
}

remove_hook() {
  f=$1
  [ -f "$f" ] || return 0
  has_mark "$f" || return 0
  grep -v -e "$MARK" -e "$MARK_OLD" "$f" | grep -v "sh $BASE/start.sh" >"$f.tmp" 2>/dev/null &&
    mv "$f.tmp" "$f" 2>/dev/null && say "убрал запуск из $f"
  rm -f "$f.tmp" 2>/dev/null
  return 0
}

install_it() {
  d=$(initd_target)
  if [ -n "$d" ]; then
    initd_script >"$d/$SVC" && chmod 755 "$d/$SVC" 2>/dev/null
    if [ -s "$d/$SVC" ]; then
      say "прописан init-скрипт: $d/$SVC"
      say "проверить: sh $d/$SVC status"
      return 0
    fi
  fi

  for f in /etc/rc.local /data/local/userinit.sh /oem/rc.local; do
    [ -f "$f" ] || continue
    writable "$(dirname "$f")" || continue
    if append_hook "$f"; then
      say "прописал запуск в $f"
      say "проверить: sh $f; sh $BASE/status.sh"
      return 0
    fi
  done

  # android init: сервис-файл рядом с остальными
  for d in /system/etc/init /vendor/etc/init /oem/etc/init; do
    [ -d "$d" ] || continue
    writable "$d" || continue
    cat >"$d/riba-httpd.rc" <<EOF
$MARK
service riba-httpd /system/bin/sh $BASE/start.sh
    class late_start
    user root
    group root
    oneshot
EOF
    say "прописал android-init: $d/riba-httpd.rc"
    say "применится после перезагрузки"
    return 0
  done

  if [ -d /etc/systemd/system ] && writable /etc/systemd/system; then
    unit_file >"/etc/systemd/system/$UNIT"
    systemctl enable "$UNIT" 2>/dev/null || {
      mkdir -p /etc/systemd/system/multi-user.target.wants 2>/dev/null
      ln -sf "/etc/systemd/system/$UNIT" "/etc/systemd/system/multi-user.target.wants/$UNIT" 2>/dev/null
    }
    systemctl daemon-reload 2>/dev/null || true
    say "прописан systemd: /etc/systemd/system/$UNIT"
    return 0
  fi

  say "не нашёл, чем тут запускают сервисы — пришли вывод: sh $BASE/autostart.sh probe"
  return 1
}

remove_it() {
  for d in /data/overlay/upper/etc/init.d /etc/init.d /data/overlay/etc/init.d; do
    [ -f "$d/$SVC" ] && rm -f "$d/$SVC" 2>/dev/null && say "убрал $d/$SVC"
  done
  for f in /etc/rc.local /data/local/userinit.sh /oem/rc.local; do
    remove_hook "$f"
  done
  # riba-httpd.rc — новое имя, eblan-httpd.rc — как было до переименования
  for d in /system/etc/init /vendor/etc/init /oem/etc/init; do
    for rc in riba-httpd.rc eblan-httpd.rc; do
      [ -f "$d/$rc" ] && rm -f "$d/$rc" 2>/dev/null && say "убрал $d/$rc"
    done
  done
  if [ -f "/etc/systemd/system/$UNIT" ]; then
    systemctl disable "$UNIT" 2>/dev/null || true
    rm -f "/etc/systemd/system/multi-user.target.wants/$UNIT" "/etc/systemd/system/$UNIT" 2>/dev/null
    say "убрал systemd $UNIT"
  fi
  return 0
}

show_status() {
  say "каталог: $BASE"
  d=$(initd_target) && say "init.d на запись: $d"
  for f in /etc/rc.local /data/local/userinit.sh /oem/rc.local; do
    [ -f "$f" ] && has_mark "$f" && say "запуск вписан в $f"
  done
  for d in /system/etc/init /vendor/etc/init /oem/etc/init; do
    for rc in riba-httpd.rc eblan-httpd.rc; do
      [ -f "$d/$rc" ] && say "стоит android-init $d/$rc"
    done
  done
  for d in /data/overlay/upper/etc/init.d /etc/init.d /data/overlay/etc/init.d; do
    [ -f "$d/$SVC" ] && say "стоит init-скрипт $d/$SVC"
  done
  [ -f "/etc/systemd/system/$UNIT" ] && say "стоит systemd-юнит $UNIT"
  say "сервер сейчас: $(sh "$BASE/status.sh" 2>/dev/null | head -n 1)"
}

probe() {
  say "--- чем запускают сервисы ---"
  say "PID 1: $(tr '\0' ' ' < /proc/1/cmdline 2>/dev/null)"
  say "comm : $(cat /proc/1/comm 2>/dev/null)"
  [ -f /etc/os-release ] && . /etc/os-release 2>/dev/null && say "os    : $PRETTY_NAME"
  [ -f /etc/buildroot ] && say "buildroot: да"
  for f in /etc/inittab /etc/rc.local /etc/init.d /etc/systemd/system /oem \
           /data/overlay /data/overlay/upper /data/overlay/upper/etc/init.d \
           /data/local/userinit.sh /system/etc/init /vendor/etc/init /init.rc; do
    if [ -e "$f" ]; then
      if [ -d "$f" ]; then
        writable "$f" && say "  $f (каталог, на запись)" || say "  $f (каталог, только чтение)"
      else
        say "  $f"
      fi
    fi
  done
  say "--- /etc, что похоже на init/rc/overlay ---"
  ls /etc 2>/dev/null | grep -i -E 'init|rc|overlay|systemd' | sed 's/^/  /' | head -n 25
  say "--- где живёт прошивка (верхние каталоги) ---"
  ls -l / 2>/dev/null | head -n 25
  say "--- конец ---"
}

case "${1:-install}" in
  install|"") install_it ;;
  remove|uninstall) remove_it ;;
  status) show_status ;;
  probe) probe ;;
  start)
    d=$(initd_target)
    if [ -n "$d" ] && [ -f "$d/$SVC" ]; then sh "$d/$SVC" start; else sh "$BASE/start.sh"; fi ;;
  stop)
    d=$(initd_target)
    if [ -n "$d" ] && [ -f "$d/$SVC" ]; then sh "$d/$SVC" stop; else sh "$BASE/stop.sh"; fi ;;
  *) echo "usage: $0 install|remove|status|probe|start|stop"; exit 1 ;;
esac
