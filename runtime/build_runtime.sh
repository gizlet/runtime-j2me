#!/bin/sh
# Assembles runtime.sqfs containing:
#   bin/launch
#   usr/lib/freej2me/freej2me-sdl
#   usr/share/freej2me/freej2me-sdl.jar
#   usr/share/doc/freej2me-plus/copyright
#   empty mountpoints (/opt/java8, /data/device/runtime/1, /game, /save, ...) and /etc stubs
# STRICTLY EXCLUDES any JRE files, absolute/escaping symlinks, and all Runtime 1 system libraries.
set -eu

out_sqfs=$1
root=/tmp/rt-root
rm -rf "$root"
mkdir -p "$root/bin" \
    "$root/usr/lib/freej2me" \
    "$root/usr/share/freej2me" \
    "$root/usr/share/doc/freej2me-plus" \
    "$root/dev" "$root/proc" "$root/sys" "$root/run" "$root/save" "$root/game" \
    "$root/home" "$root/media" "$root/mnt" "$root/lib" "$root/opt/java8" \
    "$root/etc/ssl/certs" "$root/data/device/runtime/1"
chmod 1777 "$root/tmp" 2>/dev/null || { mkdir -m 1777 "$root/tmp"; }

install -m 0755 /in/launch "$root/bin/launch"
install -m 0755 /in/freej2me-sdl "$root/usr/lib/freej2me/freej2me-sdl"
install -m 0644 /in/freej2me-sdl.jar "$root/usr/share/freej2me/freej2me-sdl.jar"
install -m 0644 /in/freej2me-plus.copyright "$root/usr/share/doc/freej2me-plus/copyright"

# Configuration stubs for Runtime 1 & bind mounts inside the namespace.
cat <<'EOF' > "$root/etc/ld.so.conf"
/data/device/runtime/1/lib
EOF
: > "$root/etc/asound.conf"
: > "$root/etc/resolv.conf"
: > "$root/etc/ssl/certs/ca-certificates.crt"

# Hard guard 1: zero duplicate Runtime 1 system libraries or bundled JRE inside runtime.sqfs.
forbidden=$(find "$root" \( \
    -name 'rt.jar' -o -name 'libjvm.so*' -o -name 'libjli.so*' -o -name 'java' -o \
    -name 'libfreetype.so*' -o -name 'libpng16.so*' -o \
    -name 'libc.so*' -o -name 'libc-*.so*' -o -name 'libm.so*' -o -name 'libpthread.so*' -o \
    -name 'libdl.so*' -o -name 'librt.so*' -o -name 'ld-linux-aarch64*' -o \
    -name 'libstdc++*' -o -name 'libgcc_s*' -o \
    -name 'libEGL*.so*' -o -name 'libGLES*.so*' -o -name 'libGL*.so*' -o \
    -name 'libgbm*.so*' -o -name 'libdrm*.so*' -o -name 'libLLVM*.so*' -o \
    -path '*/lib/dri/*' -o -path '*/lib/*/dri/*' -o -path '*/gconv/*' -o \
    -name 'libasound*.so*' -o -name 'libpipewire*.so*' -o -name 'libspa*.so*' -o \
    -name 'libSDL2*.so*' -o -name 'libudev*.so*' -o \
    -name 'libssl*.so*' -o -name 'libcrypto*.so*' -o \
    -name 'libz.so*' -o -name 'libzstd*.so*' -o -name 'libFLAC*.so*' \
\))
if [ -n "$forbidden" ]; then
    echo "Forbidden duplicate Runtime 1 or JRE files in runtime.sqfs:" >&2
    echo "$forbidden" >&2
    exit 1
fi

# Hard guard 2: zero absolute or escaping symlinks.
python3 - "$root" <<'PY'
import pathlib, sys
root = pathlib.Path(sys.argv[1]).resolve()
for item in root.rglob("*"):
    if item.is_symlink():
        target = item.readlink()
        if target.is_absolute():
            sys.exit(f"Forbidden absolute symlink in runtime.sqfs: {item} -> {target}")
        resolved = item.resolve(strict=False)
        if not resolved.is_relative_to(root):
            sys.exit(f"Forbidden escaping symlink in runtime.sqfs: {item} -> {target}")
PY

epoch=$SOURCE_DATE_EPOCH
unset SOURCE_DATE_EPOCH
mksquashfs "$root" "/out/$out_sqfs" -comp zstd -noappend -no-xattrs -all-root \
    -all-time "$epoch" -mkfs-time "$epoch" -no-progress -quiet
