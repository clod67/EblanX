CAPSULE WEB STACK
=================
Цель: VK Capsule, Linux AArch64. Сервер статики + живая статистика, freestanding
(без libc, без динамического линкера).

Что внутри
----------
capsule-httpd     готовый бинарь AArch64, получается ./build.sh
capsule-httpd.b64 тот же бинарь в base64 — лежит в git, его качает установщик
capsule-httpd.c   исходник: статика + /api/stats
www/              дашборд: index.html + style.css + app.js (без CDN, работает офлайн)
www/files.html    файловый менеджер EBLAN: вся ФС от /, скачать, править, права, удалить, загрузить
auth.token        токен файлового API (создаёт install.sh, права 600)
install.sh        установка на капсулу одной строкой (качает всё с GitHub)
build.sh          кросс-сборка (aarch64-linux-gnu-gcc или zig cc)
deploy.sh         заливка на капсулу через ADB + перезапуск
start.sh          запуск сервера (nohup, pid, log)
stop.sh           остановка
status.sh         запущен/нет
php/              заметки про PHP+SQLite (не поддерживается, см. php/README.txt)

Установка одной строкой (на капсуле)
------------------------------------
  wget -qO- https://raw.githubusercontent.com/clod67/EblanX/main/install.sh | sh
  curl -fsSL https://raw.githubusercontent.com/clod67/EblanX/main/install.sh | sh

Что делает: находит загрузчик (curl -> wget -> busybox wget), тянет
capsule-httpd.b64 и раскодирует его (base64 -d / busybox base64 / openssl),
проверяет, что получился ELF, кладёт бинарь, скрипты и www/ в DEST, перезапускает
сервер и печатает адрес дашборда. Повторный запуск = обновление.

Переменные: DEST (по умолчанию /data/capsule), REPO, REF, BASE (свой URL вместо
raw.githubusercontent.com), DECODER (чем раскодировать бинарь: auto/base64/toybox/
busybox/python/openssl/uudecode). Пример: REF=dev DEST=/data/test sh install.sh

Бинарь качается как base64, и на устройстве его надо раскодировать. Готовых
декодеров в прошивках почти нет, поэтому install.sh перебирает:
base64 -d -> toybox base64 -d (Android) -> busybox base64 -d -> awk (свой декодер
прямо в скрипте) -> python -> openssl -> uudecode -> octet. Берётся первый вариант,
после которого sha256 совпал с capsule-httpd.sha256 (до сверки — хотя бы магия ELF).

Последний вариант, octet, не требует вообще ничего, кроме sh: файл
capsule-httpd.oct содержит тот же бинарь как \0NNN-последовательности, и скрипт
печатает их встроенным printf в цикле read. Это путь для урезанных прошивок
(например busybox без base64 и без awk) — 674 строки, распаковка мгновенная.
build.sh обновляет и .b64, и .oct.

Скачивание тоже с подстраховкой: если загрузчик отдал верную длину, но битое тело
(бывает у урезанного wget), пробуется следующий — busybox wget, toybox wget.

Если раскодировать не удалось, скрипт печатает диагностику: uname, PATH, какие
инструменты есть, список апплетов busybox, первые байты скачанного файла и трассу
попыток (base64:нет toybox:нет busybox:не вышло awk:нет octet:ok). Отдельно:

  wget -qO- https://raw.githubusercontent.com/clod67/EblanX/main/install.sh | PROBE=1 sh

и, если нужный декодер известен, форсировать его:

  wget -qO- .../install.sh | DECODER=octet sh

HTTP
----
  GET/HEAD, порт 8080, корень /data/capsule/www
  GET /api/stats — JSON со статистикой (см. ниже), Content-Type: application/json
  index.html подставляется для / и для путей с / на конце
  отклоняются: обход путей (..), обратные слеши, %-encoded пути, управляющие байты
  лимит файла 64 МиБ, MIME для html/css/js/json/svg/png/jpg/gif/ico/txt/pdf/wasm

GET /api/stats
--------------
Источники только /proc и /sys, ничего не пишется на диск:

  ts        unix-время снимка
  uptime    секунды с загрузки                /proc/uptime
  load      [1, 5, 15]                        /proc/loadavg
  host      {node, kernel}                    uname()
  cpu       {cores, usage, per[]}             /proc/stat
            usage/per — проценты с одним знаком, дельта между двумя запросами
            (первый запрос после старта считает от загрузки)
  mem       {total, free, available, used, usage}   /proc/meminfo (байты, usage %)
  swap      {total, free}                     /proc/meminfo
  temp      градусы Цельсия или -1            /sys/class/thermal/thermal_zone0/temp
  net       [{name, rx, tx}]                  /proc/net/dev (байты, по интерфейсам)

Ответ отдаётся с Cache-Control: no-store и Connection: close.
Запросы обрабатываются последовательно в одном потоке: под дашборд с опросом раз
в 2 секунды хватает с запасом.

Сборка
------
  ./build.sh          # нужен aarch64-linux-gnu-gcc либо zig (zig cc, работает и на Windows)
Бинарь freestanding: -nostdlib -static, точка входа _start, всё через svc 0.
Ни libgcc, ни libc не требуются — на устройстве ничего доустанавливать не надо.

Установка и запуск (с ПК через adb)
-----------------------------------
  ./deploy.sh                 # adb push бинаря, www/ и скриптов + start
или вручную:
  adb shell mkdir -p /data/capsule/www
  adb push capsule-httpd /data/capsule/capsule-httpd
  adb push start.sh stop.sh status.sh /data/capsule/
  adb push www/. /data/capsule/www/
  adb shell chmod 755 /data/capsule/capsule-httpd /data/capsule/*.sh
  adb shell /data/capsule/start.sh

Открывать с другого устройства в той же сети:
  http://CAPSULE_IP:8080

Управление
----------
  /data/capsule/status.sh
  /data/capsule/stop.sh
  /data/capsule/start.sh
  cat /data/capsule/capsule-httpd.log

start.sh/stop.sh/status.sh находят свой каталог сами (dirname $0), поэтому
работают из любой папки — как после install.sh с DEST, так и из /data/capsule.

Автозапуск при загрузке
-----------------------
install.sh в конце сам вызывает autostart.sh install; отдельно:

  sh /data/capsule/autostart.sh            # поставить (то же, что install)
  sh /data/capsule/autostart.sh status     # куда прописано и что нашлось
  sh /data/capsule/autostart.sh probe      # чем эта прошивка вообще стартует сервисы
  sh /data/capsule/autostart.sh remove     # снять автозапуск
  sh /data/capsule/autostart.sh start      # дёрнуть сервис, как это делает init

Системд тут не обязателен: скрипт сам перебирает механизмы прошивки по порядку
и печатает, каким получилось.

  1. init.d на запись — /data/overlay/upper/etc/init.d/S99capsule-httpd
     (оверлей поверх /etc), потом /etc/init.d и /data/overlay/etc/init.d;
  2. дописать запуск в /etc/rc.local;
  3. дописать в /data/local/userinit.sh (android-подобные прошивки);
  4. дописать в /oem/rc.local;
  5. android init — /system/etc/init/eblan-httpd.rc (или /vendor, /oem);
  6. systemd — /etc/systemd/system/capsule-httpd.service (+ enable), если он есть.

Init-скрипт понимает start|stop|restart|status и зовёт start.sh из каталога, где
лежит сам; start уходит в фон, поэтому загрузку не тормозит. Если ничего не
подошло, autostart.sh честно скажет об этом — пришли вывод
`sh /data/capsule/autostart.sh probe`, по нему видно, чем тут на самом деле
поднимают сервисы (PID 1, inittab, rc.local, оверлей, android init).

Про GitHub
----------
В репозитории clod67/EblanX лежит всё, кроме самого бинаря: он там как
capsule-httpd.b64 (base64), потому что install.sh качает только текст.
После ./build.sh файл capsule-httpd.b64 обновляется автоматически.

Файловый менеджер
-----------------
Открывается на http://IP:8080/files.html. Всё файловое API требует токен из
/data/capsule/auth.token (заголовок X-Capsule-Token, он же параметр ?t= для
прямых ссылок). Если файла токена нет, API отвечает 503 и ничего не делает.

  GET  /api/fs?path=/            список: name, dir, mode (755), size
  GET  /api/file?path=/x.txt     скачать файл
  PUT  /api/file?path=/x.txt     записать или перезаписать (тело запроса = файл)
  POST /api/mkdir?path=/new      создать папку
  POST /api/rm?path=/x           удалить файл или пустую папку
  POST /api/chmod?path=/x&mode=755   сменить права (восьмеричные цифры, 0..7777)

Про безопасность и сохранность данных:

  * менеджер ходит по всей файловой системе от корня "/", песочницы нет — это root
    на своей капсуле, так что "удалить" в /system действительно удалит /system;
    путь проверяется по компонентам: "." и "..", обратные слеши, управляющие байты
    и percent-encoded обходы отклоняются;
  * симлинки не разыменовываются (O_NOFOLLOW);
  * корень "/" удалить нельзя; тело запроса ограничено 32 МиБ, отдача файла — 64 МиБ;
  * удаление без корзины, правка перезаписывает файл целиком: это инструмент для
    своей капсулы в своей сети, TLS нет, порт 8080 в интернет не выставляй;
  * сервер однопроцессный и событийный: ppoll(2) отдаёт на обработку только те
    соединения, где уже есть запрос (до 16 сразу), а сокеты, которые браузер открыл
    заранее и молчит, закрываются по возрасту (~3 с); на медленного клиента стоят
    SO_RCVTIMEO/SO_SNDTIMEO, поэтому один тормоз не блокирует остальные;
  * /api/stats и статика остаются открытыми (дашборд), файловые вызовы — только с токеном.

Ограничения
-----------
Сервер статический: PHP не исполняется (см. php/README.txt), CGI нет, TLS нет —
только HTTP в локальной сети. Не выставляй 8080 в интернет как есть.

Кольцо
------
Страница http://IP:8080/led.html, ссылка «кольцо» есть на дашборде и в файлах.
Цвет выбирается ползунком оттенка и насыщенности (с живым превью и hex), палитрой
из 24 готовых цветов, списком недавних (последние 8, живут в localStorage) и
системной пипеткой. Пресеты отдают ровно свои байты, ползунки — чистый HSV.
Железо то же, что в github.com/ryysel/capsula-led: устройство /dev/led_multi_ctrl,
ioctl _IOW('z',1) с массивом каналов по 20 байт (trigger, delayed_ms, brightness,
delay_on, delay_off), каналов обычно 39. Отсчёт: 0,1,2 — верхний индикатор R,G,B;
кольцо, пиксель p — 3+3p зелёный, 4+3p красный, 5+3p синий. Экранный сегмент 0 —
это 12 часов, на железе это пиксель 3, поэтому в сервере сдвиг (u+3)%12.

  GET  /api/led                состояние: available, leds, mode, r,g,b,bright,
                               speed, top[3], pixels[12][3]
  POST /api/led?mode=solid&r=255&g=0&b=0&bright=100
  POST /api/led?mode=rainbow&speed=50        переливание (также breathe, chase)
  POST /api/led?mode=manual&p=3&r=0&g=255&b=0   один сегмент
  POST /api/led?mode=top&r=0&g=0&b=255          верхний индикатор
  POST /api/led?mode=off                        погасить всё

Анимация крутится в том же цикле ppoll (кадр раз в 40..400 мс по speed), без
потоков и таймеров, а статичный кадр переотправляется раз в 400 мс — иначе
Маруся в простое перерисовывает кольцо и наши цвета гаснут. Оба запроса требуют
токен, как и файловое API. Если /dev/led_multi_ctrl не открылся, включается
резервный путь через /sys/class/leds/ledN/brightness; если нет и его — GET
отдаёт available:false, POST — 503.

Путь выбирается так: по умолчанию auto — пишем в узел, потом читаем brightness
из sysfs; если там нули (драйвер ответил 0 и ничего не сделал), сервер сам
переключается на sysfs и дальше работает файлами. Застрять можно параметром
path=dev|sysfs|auto (на странице — кнопки «путь: авто / только /dev / только
/sys»), текущий выбор отдаётся в поле force.

Для диагностики в GET есть ещё две вещи: probe (что лежит в /dev с именами на
led и что в /sys/class/leds) и apply {cmd, ret, ok} — код возврата последнего
ioctl и какой командой он сработал, плюс readback: значения brightness,
прочитанные обратно из sysfs. По ним видно, приняло ли железо кадр.
Кольцом владеет Маруся: пока колонка говорит, штатная анимация перебьёт цвета.
