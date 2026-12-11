PHP + SQLite status
===================
The current capsule-httpd binary serves static files only. It does NOT execute PHP.

To enable PHP properly we need an ARM64 php-cgi build compatible with the exact
firmware libc and shared libraries. The previous firmware reported AArch64 and
glibc 2.33, but a factory reset may change firmware/userspace versions.

After reset, collect:
  uname -a
  cat /etc/os-release
  /lib/ld-linux-aarch64.so.1 --version 2>&1 | head -1
  find /lib /usr/lib -name 'libsqlite3.so*' -o -name 'libxml2.so*' -o -name 'libonig.so*'
  find /usr/bin /usr/sbin -name '*php*' -o -name '*sqlite*'

Target PHP build should include CGI SAPI and extensions:
  --enable-cgi --with-sqlite3 --with-pdo-sqlite

Do not copy random Android/Termux PHP binaries: Android uses Bionic, not glibc.
Do not use a newer Debian ARM64 binary blindly: its glibc requirement may exceed
what the capsule firmware provides.
