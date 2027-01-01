#!/bin/sh
# Builds:
#   1. freej2me-sdl.jar (FreeJ2ME-Plus headless/Libretro Java 8 bytecode, major version <= 52)
#   2. freej2me-sdl (native ARM64 SDL2 KMSDRM frontend linking Runtime 1 libSDL2-2.0.so.0)
#   3. freej2me-plus.copyright (upstream LICENSE)
set -eu

jar_out=$1
sdl_bin_out=$2
copyright_out=$3

src=/tmp/freej2me-src
classes=/tmp/freej2me-classes
rm -rf "$src" "$classes"
mkdir -p "$src" "$classes"

tar -xzf /in/freej2me-plus.tar.gz -C "$src" --strip-components=1

if [ -d /in/patches ]; then
    for p in /in/patches/*.patch; do
        [ -f "$p" ] || continue
        echo "Applying patch $(basename "$p")..."
        patch -d "$src" -p1 --fuzz=0 < "$p"
    done
fi

# 1. Compile ObjectWeb ASM + FreeJ2ME-Plus core strictly targeting Java 8 (major version 52).
find "$src/src/org/objectweb/asm" -name '*.java' \
    ! -path '*/tree/*' \
    | sort > /tmp/asm_sources.list

javac --release 8 -nowarn -encoding UTF-8 -d "$classes" @/tmp/asm_sources.list

find "$src/src" -name '*.java' \
    ! -path "$src/src/org/objectweb/*" \
    ! -path "$src/src/libretro/*" \
    ! -path "$src/src/win32pad/*" \
    | sort > /tmp/main_sources.list

javac --release 8 -encoding UTF-8 -cp "$classes" -d "$classes" @/tmp/main_sources.list

# 2. Pack deterministic freej2me-sdl.jar (excluding AWT GUI-only classes) and verify class major <= 52.
python3 - "$src" "$classes" "/out/$jar_out" <<'PY'
import fnmatch, os, struct, sys, time, zipfile
from pathlib import Path

src_root = Path(sys.argv[1])
classes_root = Path(sys.argv[2])
out_jar = Path(sys.argv[3])
epoch = int(os.environ.get("SOURCE_DATE_EPOCH", "1704067200"))
tm = time.gmtime(epoch)
dt = (tm.tm_year, tm.tm_mon, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec)

EXCLUDE_PREFIXES = (
    "org/recompile/freej2me/gamepad/",
    "org/recompile/freej2me/debug/",
)
EXCLUDE_BASENAMES = ("FJGUI*.class", "FreeJ2ME*.class", "ScreenShot*.class")

entries: dict[str, bytes] = {}

# Compiled classes
class_count = 0
max_major = 0
for path in sorted(classes_root.rglob("*.class")):
    rel = path.relative_to(classes_root).as_posix()
    if any(rel.startswith(pref) for pref in EXCLUDE_PREFIXES):
        continue
    base = path.name
    if any(fnmatch.fnmatch(base, pat) for pat in EXCLUDE_BASENAMES):
        continue
    raw = path.read_bytes()
    if len(raw) < 8 or raw[:4] != b"\xca\xfe\xba\xbe":
        raise SystemExit(f"Invalid class file header: {rel}")
    minor, major = struct.unpack(">HH", raw[4:8])
    if major > 52:
        raise SystemExit(f"Class {rel} has major version {major} (> 52 / Java 8)")
    if major > max_major:
        max_major = major
    entries[rel] = raw
    class_count += 1

assert class_count > 100, f"Unexpectedly few classes compiled: {class_count}"
assert "org/recompile/freej2me/Libretro.class" in entries, "Missing Libretro.class"

# Resources
res_root = src_root / "resources"
if res_root.is_dir():
    for path in sorted(res_root.rglob("*")):
        if path.is_file():
            rel = path.relative_to(res_root).as_posix()
            entries[rel] = path.read_bytes()

# META-INF (except MANIFEST.MF which we generate cleanly)
meta_root = src_root / "META-INF"
if meta_root.is_dir():
    for path in sorted(meta_root.rglob("*")):
        if path.is_file():
            rel = "META-INF/" + path.relative_to(meta_root).as_posix()
            if rel != "META-INF/MANIFEST.MF":
                entries[rel] = path.read_bytes()

manifest = (
    "Manifest-Version: 1.0\r\n"
    "Implementation-Title: FreeJ2ME-Plus\r\n"
    "Main-Class: org.recompile.freej2me.Libretro\r\n"
    "\r\n"
).encode("utf-8")
entries["META-INF/MANIFEST.MF"] = manifest

out_jar.parent.mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(out_jar, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
    # Write MANIFEST.MF first per JAR spec, then sorted remaining entries
    ordered = ["META-INF/MANIFEST.MF"] + sorted(k for k in entries if k != "META-INF/MANIFEST.MF")
    for name in ordered:
        zi = zipfile.ZipInfo(filename=name, date_time=dt)
        zi.compress_type = zipfile.ZIP_DEFLATED
        zi.external_attr = 0o100644 << 16
        zf.writestr(zi, entries[name])

print(f"Built {out_jar.name}: {class_count} classes (max major={max_major}, Java 8 OK), {out_jar.stat().st_size} bytes")
PY

# 3. Compile native ARM64 SDL2 KMSDRM frontend linking strictly against Runtime 1 SDL2 + libc + libm.
sdl_cflags=$(pkgconf --cflags sdl2)
# Explicitly link only libSDL2 + libm with --as-needed so zero X11/Wayland/Pulse/etc. DT_NEEDED leak in.
# shellcheck disable=SC2086
gcc -std=c11 -O2 -Wall -Wextra -Werror -s -ffile-prefix-map=/in/= \
    $sdl_cflags \
    -I/in/sdl \
    /in/sdl/*.c \
    -o "/out/$sdl_bin_out" \
    -Wl,--as-needed -lSDL2 -lm

# 4. Copy upstream LICENSE notice.
cp "$src/LICENSE" "/out/$copyright_out"
