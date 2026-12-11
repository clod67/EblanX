#!/bin/sh
# Cross-build capsule-httpd for VK Capsule (AArch64 Linux).
#
# The binary is freestanding: no libc, no dynamic loader, raw syscalls only.
# Any of these toolchains works; the first one found is used:
#   1. aarch64-linux-gnu-gcc   (Debian/Ubuntu: gcc-aarch64-linux-gnu)
#   2. zig                     (zig cc, no install needed, works on Windows/macOS)
#   3. clang + aarch64 sysroot (clang --target=aarch64-linux-gnu)
set -e

SRC=capsule-httpd.c
OUT=capsule-httpd
CFLAGS="-O2 -nostdlib -static -ffreestanding -fno-stack-protector -fno-builtin -Wall"

cd "$(dirname "$0")"

if command -v aarch64-linux-gnu-gcc >/dev/null 2>&1; then
  echo "build: aarch64-linux-gnu-gcc"
  aarch64-linux-gnu-gcc $CFLAGS -Wl,-e,_start -o "$OUT" "$SRC"
elif command -v zig >/dev/null 2>&1; then
  echo "build: zig cc"
  zig cc -target aarch64-linux-gnu $CFLAGS -Wl,-s -Wl,--build-id=none -o "$OUT" "$SRC"
elif command -v clang >/dev/null 2>&1 && [ -n "$AARCH64_SYSROOT" ]; then
  echo "build: clang"
  clang --target=aarch64-linux-gnu --sysroot="$AARCH64_SYSROOT" $CFLAGS -o "$OUT" "$SRC"
else
  echo "no AArch64 toolchain found." >&2
  echo "install one:  apt install gcc-aarch64-linux-gnu   |   zig from https://ziglang.org/download/" >&2
  exit 1
fi

chmod 755 "$OUT"
echo "ok: $OUT ($(wc -c < "$OUT") bytes)"

# install.sh качает бинарь из git как base64 — обновляем упаковку вместе со сборкой
if command -v base64 >/dev/null 2>&1; then
  base64 "$OUT" > capsule-httpd.b64
  echo "ok: capsule-httpd.b64 ($(wc -c < capsule-httpd.b64) bytes)"
elif command -v python3 >/dev/null 2>&1; then
  python3 -c 'import base64,sys;sys.stdout.write(base64.encodebytes(open(sys.argv[1],"rb").read()).decode())' "$OUT" > capsule-httpd.b64
  echo "ok: capsule-httpd.b64 ($(wc -c < capsule-httpd.b64) bytes)"
fi

# и \0NNN-версию для прошивок, где нет base64/awk (см. DECODER=octet)
if command -v python3 >/dev/null 2>&1; then
  python3 -c 'import sys;d=open(sys.argv[1],"rb").read();sys.stdout.write("\n".join("".join("\\0%03o"%b for b in d[i:i+32]) for i in range(0,len(d),32))+"\n")' "$OUT" > capsule-httpd.oct
  echo "ok: capsule-httpd.oct ($(wc -c < capsule-httpd.oct) bytes)"
fi
