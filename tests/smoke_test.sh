#!/usr/bin/env bash
set -euo pipefail

RUNTIME_SQFS=$1

echo "=== [1/5] Inspect runtime.sqfs contents: zero JRE, zero duplicate Runtime 1 libs, zero absolute symlinks ==="
RT=/tmp/smoke-rt
rm -rf "$RT"
unsquashfs -d "$RT" -no-xattrs -q "$RUNTIME_SQFS"

forbidden=$(find "$RT" \( \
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
    echo "FAIL: forbidden duplicate Runtime 1 or JRE files found in runtime.sqfs:" >&2
    echo "$forbidden" >&2
    exit 1
fi

python3 - "$RT" <<'PY'
import pathlib, sys
root = pathlib.Path(sys.argv[1]).resolve()
for item in root.rglob("*"):
    if item.is_symlink():
        target = item.readlink()
        if target.is_absolute() or not item.resolve(strict=False).is_relative_to(root):
            sys.exit(f"FAIL: unsafe symlink in runtime.sqfs: {item} -> {target}")
PY

for req in \
    "$RT/bin/launch" \
    "$RT/usr/lib/freej2me/freej2me-sdl" \
    "$RT/usr/share/freej2me/freej2me-sdl.jar" \
    "$RT/usr/share/doc/freej2me-plus/copyright" \
    "$RT/opt/java8"
do
    [ -e "$req" ] || { echo "FAIL: missing $req in runtime.sqfs" >&2; exit 1; }
done

if readelf -l "$RT/bin/launch" | grep -q INTERP; then
    echo "FAIL: bin/launch is not statically linked" >&2
    readelf -l "$RT/bin/launch" >&2
    exit 1
fi
[ -x "$RT/bin/launch" ] || { echo "FAIL: bin/launch is not executable" >&2; exit 1; }
ver_out=$("$RT/bin/launch" --version)
[ "$ver_out" = "io.gizlet.runtime-j2me 0.1.1" ] || {
    echo "FAIL: unexpected bin/launch --version output: $ver_out" >&2
    exit 1
}

needed=$(readelf -d "$RT/usr/lib/freej2me/freej2me-sdl" | grep '(NEEDED)' || true)
echo "  NEEDED in freej2me-sdl:"
printf '%s\n' "$needed"
if printf '%s\n' "$needed" | grep -qE 'libX11|libwayland|libpulse|libpipewire|libjack|libvulkan|libfreeimage|libstdc\+\+'; then
    echo "FAIL: unwanted NEEDED library in freej2me-sdl:" >&2
    printf '%s\n' "$needed" >&2
    exit 1
fi
echo "PASS: runtime.sqfs layout & zero-duplicate-libs checks"

echo "=== [2/5] Verify freej2me-sdl.jar bytecode is strictly Java 8 compatible (major <= 52) ==="
python3 - "$RT/usr/share/freej2me/freej2me-sdl.jar" <<'PY'
import struct, sys, zipfile
jar_path = sys.argv[1]
count = 0
max_major = 0
with zipfile.ZipFile(jar_path, "r") as zf:
    mf = zf.read("META-INF/MANIFEST.MF").decode("utf-8")
    assert "Main-Class: org.recompile.freej2me.Libretro" in mf, mf
    for name in zf.namelist():
        if not name.endswith(".class"):
            continue
        raw = zf.read(name)
        assert raw[:4] == b"\xca\xfe\xba\xbe", f"bad class magic in {name}"
        _, major = struct.unpack(">HH", raw[4:8])
        assert major <= 52, f"class {name} has major version {major} (> 52 / Java 8)"
        if major > max_major:
            max_major = major
        count += 1
assert count > 100, f"too few classes in JAR: {count}"
print(f"PASS: verified {count} classes in freej2me-sdl.jar (max major={max_major} <= 52)")
PY

echo "=== [3/5] Verify freej2me-sdl dynamic linking strictly against Runtime 1 ==="
MOCK_RT1=/tmp/mock-rt1
rm -rf "$MOCK_RT1"
mkdir -p "$MOCK_RT1/lib" "$MOCK_RT1/share/alsa" "$MOCK_RT1/share/fonts" "$MOCK_RT1/lib/dri" "$MOCK_RT1/lib/gbm" "$MOCK_RT1/share/glvnd/egl_vendor.d"
: > "$MOCK_RT1/share/alsa/alsa.conf"

rt1_libs=(
    ld-linux-aarch64.so.1
    libc.so.6 libm.so.6 libpthread.so.0 libdl.so.2 librt.so.1
    libstdc++.so.6 libgcc_s.so.1
    libfreetype.so.6 libpng16.so.16
    libz.so.1 libzstd.so.1 libbrotlidec.so.1 libbrotlicommon.so.1 libbz2.so.1.0
    libssl.so.3 libcrypto.so.3
    libdrm.so.2 libgbm.so.1 libEGL.so.1 libGLESv2.so.2 libGLdispatch.so.0
    libasound.so.2 libSDL2-2.0.so.0 libudev.so.1 libcap.so.2 libexpat.so.1 libffi.so.8
)
for lib in "${rt1_libs[@]}"; do
    for src_dir in /lib /lib/aarch64-linux-gnu /usr/lib/aarch64-linux-gnu; do
        if [ -e "$src_dir/$lib" ]; then
            cp -L "$src_dir/$lib" "$MOCK_RT1/lib/$lib"
            break
        fi
    done
    [ -e "$MOCK_RT1/lib/$lib" ] || { echo "FAIL: sysroot missing $lib for Runtime 1 mock" >&2; exit 1; }
done

out=$("$MOCK_RT1/lib/ld-linux-aarch64.so.1" \
    --inhibit-cache \
    --library-path "$MOCK_RT1/lib" \
    --list "$RT/usr/lib/freej2me/freej2me-sdl")
grep -Fq "libSDL2-2.0.so.0 => $MOCK_RT1/lib/libSDL2-2.0.so.0 " <<< "$out" || {
    echo "FAIL: freej2me-sdl did not resolve libSDL2-2.0.so.0 from Runtime 1" >&2
    printf '%s\n' "$out" >&2
    exit 1
}
if printf '%s\n' "$out" | grep -q 'not found'; then
    echo "FAIL: unresolved symbols in freej2me-sdl against Runtime 1:" >&2
    printf '%s\n' "$out" >&2
    exit 1
fi
python3 -c '
import sys
prefix = sys.argv[1]
checked = 0
for raw in sys.stdin:
    line = raw.strip()
    if " => " not in line:
        continue
    rhs = line.split(" => ", 1)[1].strip()
    resolved = rhs.split(" (", 1)[0].strip()
    if not resolved or not resolved.startswith(prefix):
        sys.stderr.write(f"FAIL: freej2me-sdl resolved outside Runtime 1 ({prefix}): {line}\n")
        sys.exit(1)
    checked += 1
assert checked > 0
' "$MOCK_RT1/lib/" <<<"$out"
echo "PASS: freej2me-sdl resolves all dynamic symbols strictly from Runtime 1"

echo "=== [3b/5] Verify SDL2 GameController subsystem works cleanly without SDL_GAMECONTROLLERCONFIG ==="
cat <<'EOF' > /tmp/sdl_xpad_probe.c
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (SDL_Init(SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) < 0) {
        fprintf(stderr, "FAIL: SDL_Init(GAMECONTROLLER|JOYSTICK): %s\n", SDL_GetError());
        return 1;
    }
    int idx = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 6, 15, 0);
    if (idx < 0) {
        fprintf(stderr, "FAIL: SDL_JoystickAttachVirtual: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    if (!SDL_IsGameController(idx)) {
        fprintf(stderr, "FAIL: virtual controller at index %d not recognized as GameController\n", idx);
        SDL_Quit();
        return 1;
    }
    SDL_GameController *gc = SDL_GameControllerOpen(idx);
    if (!gc) {
        fprintf(stderr, "FAIL: SDL_GameControllerOpen: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_Joystick *joy = SDL_GameControllerGetJoystick(gc);
    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_A, SDL_PRESSED);
    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_B, SDL_PRESSED);
    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_X, SDL_PRESSED);
    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_Y, SDL_PRESSED);
    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_BACK, SDL_PRESSED);
    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_START, SDL_PRESSED);
    SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_TRIGGERLEFT, 30000);
    SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 30000);
    SDL_GameControllerUpdate();

    if (!SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_A) ||
        !SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_B) ||
        !SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_X) ||
        !SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_Y) ||
        !SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_BACK) ||
        !SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_START) ||
        SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERLEFT) <= 16384 ||
        SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) <= 16384) {
        fprintf(stderr, "FAIL: virtual GameController state mismatch without SDL_GAMECONTROLLERCONFIG\n");
        SDL_GameControllerClose(gc);
        SDL_Quit();
        return 1;
    }
    SDL_GameControllerClose(gc);
    SDL_JoystickDetachVirtual(idx);
    SDL_Quit();
    printf("  virtual SDL2 GameController state check OK (no SDL_GAMECONTROLLERCONFIG)\n");
    return 0;
}
EOF
sdl_probe_cflags=$(pkgconf --cflags sdl2)
# shellcheck disable=SC2086
gcc -std=c11 -O2 -Wall -Wextra -Werror $sdl_probe_cflags /tmp/sdl_xpad_probe.c -o /tmp/sdl_xpad_probe -Wl,--as-needed -lSDL2
env -u SDL_GAMECONTROLLERCONFIG -u SDL_GAMECONTROLLERCONFIG_FILE \
    "$MOCK_RT1/lib/ld-linux-aarch64.so.1" \
    --inhibit-cache \
    --library-path "$MOCK_RT1/lib:/usr/lib/aarch64-linux-gnu" \
    /tmp/sdl_xpad_probe
rm -f /tmp/sdl_xpad_probe /tmp/sdl_xpad_probe.c
echo "PASS: SDL2 GameController works cleanly without SDL_GAMECONTROLLERCONFIG"

echo "=== [4/5] End-to-end headless J2ME pipeline test (synthetic MIDlet .jar + .jad, silent audio fallback) ==="
E2E=/tmp/e2e-midlet
rm -rf "$E2E"
mkdir -p "$E2E/src" "$E2E/classes" "$E2E/game" "$E2E/save-jar" "$E2E/save-jad"
cat <<'EOF' > "$E2E/src/SmokeMidlet.java"
import javax.microedition.midlet.MIDlet;
import javax.microedition.lcdui.Canvas;
import javax.microedition.lcdui.Display;
import javax.microedition.lcdui.Graphics;

public class SmokeMidlet extends MIDlet {
    private static class SmokeCanvas extends Canvas {
        protected void paint(Graphics g) {
            g.setColor(0x224466);
            g.fillRect(0, 0, getWidth(), getHeight());
            g.setColor(0xFFFFFF);
            g.fillRect(10, 10, 40, 40);
        }
    }
    protected void startApp() {
        Display.getDisplay(this).setCurrent(new SmokeCanvas());
    }
    protected void pauseApp() {}
    protected void destroyApp(boolean unconditional) {}
}
EOF
javac --release 8 -cp "$RT/usr/share/freej2me/freej2me-sdl.jar" -d "$E2E/classes" "$E2E/src/SmokeMidlet.java"
cat <<'EOF' > "$E2E/MANIFEST.MF"
Manifest-Version: 1.0
MIDlet-Name: SmokeMidlet
MIDlet-Version: 1.0.0
MIDlet-Vendor: Gizlet
MIDlet-1: SmokeMidlet, , SmokeMidlet
MicroEdition-Profile: MIDP-2.0
MicroEdition-Configuration: CLDC-1.1
EOF
jar cfm "$E2E/game/smoke.jar" "$E2E/MANIFEST.MF" -C "$E2E/classes" .
jar_size=$(stat -c '%s' "$E2E/game/smoke.jar")
cat <<EOF > "$E2E/game/smoke.jad"
MIDlet-Name: SmokeMidlet
MIDlet-Version: 1.0.0
MIDlet-Vendor: Gizlet
MIDlet-1: SmokeMidlet, , SmokeMidlet
MIDlet-Jar-URL: smoke.jar
MIDlet-Jar-Size: $jar_size
MicroEdition-Profile: MIDP-2.0
MicroEdition-Configuration: CLDC-1.1
EOF
chmod -R a-w "$E2E/game"

SYS_JAVA=$(command -v java)
jar_e2e_out=$(HOME="$E2E/save-jar" XDG_CACHE_HOME="$E2E/save-jar/.cache" SDL_VIDEODRIVER=dummy \
    "$MOCK_RT1/lib/ld-linux-aarch64.so.1" \
    --inhibit-cache \
    --library-path "$MOCK_RT1/lib" \
    "$RT/usr/lib/freej2me/freej2me-sdl" \
    --java="$SYS_JAVA" \
    --jar="$RT/usr/share/freej2me/freej2me-sdl.jar" \
    --game="$E2E/game/smoke.jar" \
    --save="$E2E/save-jar" \
    --width=240 --height=320 --rotate=0 --sound=1 --headless-frames=3)
echo "  e2e (.jar): $jar_e2e_out"
printf '%s\n' "$jar_e2e_out" | grep -q 'FRAMES_OK count=3 width=240 height=320' || {
    echo "FAIL: unexpected e2e .jar output: $jar_e2e_out" >&2
    exit 1
}
[ -d "$E2E/save-jar/freej2me_system" ] || { echo "FAIL: missing freej2me_system in save dir" >&2; exit 1; }
[ -d "$E2E/save-jar/config" ] || { echo "FAIL: missing config in save dir" >&2; exit 1; }

cat <<'EOF' > "$E2E/input.cfg"
swap_ab=1
deadzone_left_pct=20
deadzone_right_pct=18
btn_a=south
btn_b=east
btn_x=north
btn_y=west
EOF
jad_e2e_out=$(HOME="$E2E/save-jad" XDG_CACHE_HOME="$E2E/save-jad/.cache" SDL_VIDEODRIVER=dummy \
    "$MOCK_RT1/lib/ld-linux-aarch64.so.1" \
    --inhibit-cache \
    --library-path "$MOCK_RT1/lib" \
    "$RT/usr/lib/freej2me/freej2me-sdl" \
    --java="$SYS_JAVA" \
    --jar="$RT/usr/share/freej2me/freej2me-sdl.jar" \
    --game="$E2E/game/smoke.jad" \
    --save="$E2E/save-jad" \
    --input-cfg="$E2E/input.cfg" \
    --width=176 --height=220 --rotate=90 --sound=1 --headless-frames=2)
echo "  e2e (.jad): $jad_e2e_out"
printf '%s\n' "$jad_e2e_out" | grep -q 'FRAMES_OK count=2 width=176 height=220' || {
    echo "FAIL: unexpected e2e .jad output: $jad_e2e_out" >&2
    exit 1
}
chmod -R u+w "$E2E/game"
echo "PASS: end-to-end FreeJ2ME-Plus .jar/.jad rendering, save isolation, and silent audio fallback"

echo "=== [5/5] Test bin/launch GIZLET_RUNTIMES_JSON Java 8 bind, UID 20001 + NoNewPrivs=1, PipeWire, and signals ==="
FAKE_BIN=/tmp/fake-bin
FAKE_GAME=/tmp/fake-game
FAKE_SAVE=/tmp/fake-save
MOCK_JAVA8=/tmp/mock-java8
rm -rf "$FAKE_BIN" "$FAKE_GAME" "$FAKE_SAVE" "$MOCK_JAVA8"
mkdir -p "$FAKE_BIN" "$FAKE_GAME" "$FAKE_SAVE" \
    "$MOCK_JAVA8/bin" "$MOCK_JAVA8/lib/aarch64/server" "$MOCK_JAVA8/lib/aarch64/jli" "$MOCK_JAVA8/conf/fonts"
: > "$FAKE_GAME/game.jar"
: > "$FAKE_GAME/game.jad"
printf '#!/bin/sh\nexit 0\n' > "$MOCK_JAVA8/bin/java"
chmod 755 "$MOCK_JAVA8/bin/java"
printf '<fontconfig/>\n' > "$MOCK_JAVA8/conf/fonts/fonts.conf"

cat <<'EOF' > "$FAKE_BIN/gizlet"
#!/bin/sh
if [ "${1:-}" = "input" ] && [ "${2:-}" = "resolve" ] && [ "${3:-}" = "--sh" ]; then
    cat <<'OUT'
GIZLET_INPUT_VERSION=1
GIZLET_INPUT_FROM_FILE=1
GIZLET_SWAP_AB_RESOLVED=1
GIZLET_GAMEPAD_UP=dpad_up
GIZLET_GAMEPAD_DOWN=dpad_down
GIZLET_GAMEPAD_LEFT=dpad_left
GIZLET_GAMEPAD_RIGHT=dpad_right
GIZLET_GAMEPAD_A=south
GIZLET_GAMEPAD_B=east
GIZLET_GAMEPAD_X=north
GIZLET_GAMEPAD_Y=west
GIZLET_GAMEPAD_L1=left_shoulder
GIZLET_GAMEPAD_R1=right_shoulder
GIZLET_GAMEPAD_L2=left_trigger,guide
GIZLET_GAMEPAD_R2=right_trigger
GIZLET_GAMEPAD_SELECT=back
GIZLET_GAMEPAD_START=start
GIZLET_GAMEPAD_L3=left_stick
GIZLET_GAMEPAD_R3=right_stick
GIZLET_DEADZONE_LEFT=0.33
GIZLET_DEADZONE_RIGHT=0.2
OUT
    exit 0
fi
exit 1
EOF
chmod 755 "$FAKE_BIN/gizlet"

RUNTIMES_JSON_ID=$(printf '[{"id":"io.gizlet.runtime-westonpack","mount_names":["weston.squashfs"],"path":"/nonexistent"},{"id":"io.gizlet.runtime-java8","mount_names":["jre8.squashfs","zulu8.squashfs"],"path":"%s"}]' "$MOCK_JAVA8")
RUNTIMES_JSON_MOUNT=$(printf '[{"id":"com.custom.jre","mount_names":["jre8.squashfs"],"path":"%s"}]' "$MOCK_JAVA8")

STAGE_CHECK=/tmp/stage-check
rm -rf "$STAGE_CHECK"
mkdir -p "$STAGE_CHECK"

# Test GIZLET_RUNTIMES_JSON match by id
dry_out=$(PATH="$FAKE_BIN:$PATH" \
    XDG_RUNTIME_DIR="$STAGE_CHECK" \
    GIZLET_RUNNER_ROOT="$RT" \
    GIZLET_RUNTIME_1="$MOCK_RT1" \
    GIZLET_RUNTIMES_JSON="$RUNTIMES_JSON_ID" \
    GIZLET_J2ME_DRY_RUN=1 \
    "$RT/bin/launch" run --dir="$FAKE_GAME" --entry=game.jar --save="$FAKE_SAVE" -- --width 176 --height 220 --rotate 90)
echo "  launch dry-run (id match): $dry_out"
printf '%s\n' "$dry_out" | grep -q 'DRY_RUN root=/ save=/save game=/game/game.jar ld_ok=1 rt1_ok=1 java8_ok=1 java8_ro=1 game_ro=1 jar_ok=1 caps_zero=1 remount_denied=1 width=176 height=220 rotate=90' || {
    echo "FAIL: unexpected launch dry-run output: $dry_out" >&2
    exit 1
}
if [ -n "$(ls -A "$STAGE_CHECK")" ]; then
    echo "FAIL: leftover staging directory in XDG_RUNTIME_DIR: $(ls -A "$STAGE_CHECK")" >&2
    exit 1
fi

# Test GIZLET_RUNTIMES_JSON match by mount_names (jre8.squashfs) + .jad entry
dry_jad=$(PATH="$FAKE_BIN:$PATH" \
    XDG_RUNTIME_DIR="$STAGE_CHECK" \
    GIZLET_RUNNER_ROOT="$RT" \
    GIZLET_RUNTIME_1="$MOCK_RT1" \
    GIZLET_RUNTIMES_JSON="$RUNTIMES_JSON_MOUNT" \
    GIZLET_J2ME_DRY_RUN=1 \
    "$RT/bin/launch" run --dir="$FAKE_GAME" --entry=game.jad --save="$FAKE_SAVE")
echo "  launch dry-run (mount_names + .jad): $dry_jad"
printf '%s\n' "$dry_jad" | grep -q 'DRY_RUN root=/ save=/save game=/game/game.jad ld_ok=1 rt1_ok=1 java8_ok=1 java8_ro=1 game_ro=1 jar_ok=1 caps_zero=1 remount_denied=1 width=240 height=320 rotate=0' || {
    echo "FAIL: unexpected mount_names/.jad dry-run output: $dry_jad" >&2
    exit 1
}

# Test GIZLET_JAVA8_ROOT override
dry_ovr=$(PATH="$FAKE_BIN:$PATH" \
    GIZLET_RUNNER_ROOT="$RT" \
    GIZLET_RUNTIME_1="$MOCK_RT1" \
    GIZLET_JAVA8_ROOT="$MOCK_JAVA8" \
    GIZLET_J2ME_DRY_RUN=1 \
    "$RT/bin/launch" run --dir="$FAKE_GAME" --entry=game.jar --save="$FAKE_SAVE")
printf '%s\n' "$dry_ovr" | grep -q 'java8_ok=1 java8_ro=1' || {
    echo "FAIL: GIZLET_JAVA8_ROOT override failed: $dry_ovr" >&2
    exit 1
}

# Verify all 16 resolved bindings written cleanly to input.cfg without Guide/Fn
[ -d "$FAKE_SAVE/work" ] || { echo "FAIL: missing work dir in --save" >&2; exit 1; }
for expected_cfg in \
    'swap_ab=1' \
    'deadzone_left_pct=33' \
    'deadzone_right_pct=20' \
    'btn_up=dpad_up' \
    'btn_down=dpad_down' \
    'btn_left=dpad_left' \
    'btn_right=dpad_right' \
    'btn_a=south' \
    'btn_b=east' \
    'btn_x=north' \
    'btn_y=west' \
    'btn_l1=left_shoulder' \
    'btn_r1=right_shoulder' \
    'btn_l2=left_trigger' \
    'btn_r2=right_trigger' \
    'btn_select=back' \
    'btn_start=start' \
    'btn_l3=left_stick' \
    'btn_r3=right_stick'
do
    grep -Fxq "$expected_cfg" "$FAKE_SAVE/config/freej2me/input.cfg" || {
        echo "FAIL: missing '$expected_cfg' in input.cfg:" >&2
        cat "$FAKE_SAVE/config/freej2me/input.cfg" >&2
        exit 1
    }
done
if grep -qi 'guide' "$FAKE_SAVE/config/freej2me/input.cfg"; then
    echo "FAIL: guide leaked into input.cfg" >&2
    exit 1
fi

# Non-root UID 20001 + NoNewPrivs=1 + space/noatime --dir
USER_SAVE=/tmp/fake-save-user
SPACE_GAME="/tmp/My J2ME Game"
rm -rf "$USER_SAVE" "$SPACE_GAME"
mkdir -p "$USER_SAVE" "$SPACE_GAME"
NOATIME_CLEANUP=0
CREATED_PW_DIR=0
cleanup_space_mount() {
    if [ "$CREATED_PW_DIR" -eq 1 ]; then
        rm -rf /run/pipewire 2>/dev/null || true
        CREATED_PW_DIR=0
    fi
    if [ "$NOATIME_CLEANUP" -eq 1 ]; then
        umount "$SPACE_GAME" 2>/dev/null || true
        NOATIME_CLEANUP=0
    fi
}
trap cleanup_space_mount EXIT
if mount -t tmpfs -o mode=0755,noatime,nodiratime tmpfs "$SPACE_GAME" 2>/dev/null; then
    NOATIME_CLEANUP=1
fi
: > "$SPACE_GAME/game.jar"
chmod -R a+rX "$RT" "$MOCK_RT1" "$MOCK_JAVA8" "$FAKE_GAME" "$FAKE_BIN" "$SPACE_GAME"
user_out=$(python3 - "$FAKE_BIN:$PATH" "$RT" "$MOCK_RT1" "$RUNTIMES_JSON_ID" "$SPACE_GAME" "$USER_SAVE" <<'PY'
import ctypes, os, pathlib, subprocess, sys

path_env, rt, rt1, runtimes_json, game_dir, save_dir = sys.argv[1:]
uid_map = pathlib.Path("/proc/self/uid_map").read_text(encoding="utf-8").split()
in_initial_userns = (os.geteuid() == 0 and uid_map == ["0", "0", "4294967295"])
drop_uid = 20001 if in_initial_userns else None

if drop_uid is not None:
    os.chown(save_dir, drop_uid, drop_uid)
    os.chmod(save_dir, 0o700)

libc = ctypes.CDLL("libc.so.6", use_errno=True)
PR_SET_NO_NEW_PRIVS = 38

def preexec():
    if drop_uid is not None:
        os.setgid(drop_uid)
        os.setuid(drop_uid)
    os.umask(0o007)
    if libc.prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0:
        err = ctypes.get_errno()
        raise OSError(err, os.strerror(err))

env = {
    "PATH": path_env,
    "HOME": "/nonexistent-host-home",
    "XDG_RUNTIME_DIR": "/nonexistent-xdg-runtime",
    "TMPDIR": "/nonexistent-host-tmpdir",
    "GIZLET_RUNNER_ROOT": rt,
    "GIZLET_RUNTIME_1": rt1,
    "GIZLET_RUNTIMES_JSON": runtimes_json,
    "GIZLET_J2ME_DRY_RUN": "1",
}
res = subprocess.run(
    [os.path.join(rt, "bin/launch"), "run", f"--dir={game_dir}", "--entry=game.jar", f"--save={save_dir}"],
    env=env,
    preexec_fn=preexec,
    capture_output=True,
    text=True,
)
if res.returncode != 0:
    sys.stderr.write(res.stdout + res.stderr)
    raise SystemExit(f"unprivileged J2ME launch failed with {res.returncode}")
cfg = pathlib.Path(save_dir) / "config" / "freej2me" / "input.cfg"
assert cfg.is_file(), "missing userns input.cfg"
if drop_uid is not None:
    assert os.stat(cfg).st_uid == drop_uid, f"expected uid {drop_uid}, got {os.stat(cfg).st_uid}"
print(res.stdout.strip())
PY
)
cleanup_space_mount
echo "  launch unprivileged (UID 20001 / NoNewPrivs=1): $user_out"
printf '%s\n' "$user_out" | grep -q 'DRY_RUN root=/ save=/save game=/game/game.jar ld_ok=1 rt1_ok=1 java8_ok=1 java8_ro=1 game_ro=1 jar_ok=1 caps_zero=1 remount_denied=1' || {
    echo "FAIL: unexpected userns dry-run output: $user_out" >&2
    exit 1
}

# Symlink defense inside --save
HOST_VICTIM=/tmp/host-victim-file
HOST_VICTIM_DIR=/tmp/host-victim-dir
SYM_SAVE=/tmp/fake-save-sym
rm -rf "$HOST_VICTIM" "$HOST_VICTIM_DIR" "$SYM_SAVE"
printf 'UNCHANGED_HOST_FILE' > "$HOST_VICTIM"
mkdir -p "$HOST_VICTIM_DIR" "$SYM_SAVE/config/freej2me"
ln -s "$HOST_VICTIM" "$SYM_SAVE/config/freej2me/input.cfg"
if PATH="$FAKE_BIN:$PATH" \
    GIZLET_RUNNER_ROOT="$RT" \
    GIZLET_RUNTIME_1="$MOCK_RT1" \
    GIZLET_JAVA8_ROOT="$MOCK_JAVA8" \
    GIZLET_J2ME_DRY_RUN=1 \
    "$RT/bin/launch" run --dir="$FAKE_GAME" --entry=game.jar --save="$SYM_SAVE" 2>/dev/null; then
    echo "FAIL: launch accepted symlinked input.cfg" >&2
    exit 1
fi
[ "$(cat "$HOST_VICTIM")" = "UNCHANGED_HOST_FILE" ] || {
    echo "FAIL: symlinked input.cfg modified host victim file!" >&2
    exit 1
}
echo "PASS: crafted --save symlink defense"

# Hard-link defense inside --save on root launch path
if python3 -c '
import os, pathlib, sys
uid_map = pathlib.Path("/proc/self/uid_map").read_text(encoding="utf-8").split()
sys.exit(0 if (os.geteuid() == 0 and uid_map == ["0", "0", "4294967295"]) else 1)
'; then
    HOST_HL_VICTIM=/tmp/host-victim-hardlink
    HL_SAVE=/tmp/fake-save-hardlink
    rm -rf "$HOST_HL_VICTIM" "$HL_SAVE"
    printf 'EXTERNAL_SECRET' > "$HOST_HL_VICTIM"
    chmod 0600 "$HOST_HL_VICTIM"
    mkdir -p "$HL_SAVE"
    ln "$HOST_HL_VICTIM" "$HL_SAVE/external-link"
    if PATH="$FAKE_BIN:$PATH" \
        GIZLET_RUNNER_ROOT="$RT" \
        GIZLET_RUNTIME_1="$MOCK_RT1" \
        GIZLET_JAVA8_ROOT="$MOCK_JAVA8" \
        GIZLET_J2ME_DRY_RUN=1 \
        "$RT/bin/launch" run --dir="$FAKE_GAME" --entry=game.jar --save="$HL_SAVE" 2>/dev/null; then
        echo "FAIL: launch accepted hard-linked file in --save under root drop_nobody path" >&2
        exit 1
    fi
    hl_owner=$(stat -c '%u:%g' "$HOST_HL_VICTIM")
    [ "$hl_owner" = "0:0" ] || {
        echo "FAIL: hard-link in --save changed external file owner to $hl_owner" >&2
        exit 1
    }
    echo "PASS: crafted --save hard-link ownership defense"
fi

# SIGTERM forwarding & clean exit
PATH="$FAKE_BIN:$PATH" \
GIZLET_RUNNER_ROOT="$RT" \
GIZLET_RUNTIME_1="$MOCK_RT1" \
GIZLET_JAVA8_ROOT="$MOCK_JAVA8" \
GIZLET_J2ME_DRY_RUN=sleep \
    "$RT/bin/launch" run --dir="$FAKE_GAME" --entry=game.jar --save="$FAKE_SAVE" > /tmp/sig.log 2>&1 &
sig_pid=$!
for _ in $(seq 1 50); do
    grep -q 'SLEEPING pid=' /tmp/sig.log 2>/dev/null && break
    sleep 0.1
done
grep -q 'SLEEPING pid=' /tmp/sig.log || { cat /tmp/sig.log >&2; echo "FAIL: sleep child never started" >&2; exit 1; }
kill -TERM "$sig_pid"
set +e
wait "$sig_pid"
sig_rc=$?
set -e
[ "$sig_rc" -ne 0 ] || { echo "FAIL: expected non-zero exit after SIGTERM" >&2; exit 1; }

# SIGKILL on outer launcher must still terminate namespace init & app child cleanly
KILL_SAVE=/tmp/fake-save-kill
rm -rf "$KILL_SAVE"
mkdir -p "$KILL_SAVE"
PATH="$FAKE_BIN:$PATH" \
GIZLET_RUNNER_ROOT="$RT" \
GIZLET_RUNTIME_1="$MOCK_RT1" \
GIZLET_JAVA8_ROOT="$MOCK_JAVA8" \
GIZLET_J2ME_DRY_RUN=sleep \
    "$RT/bin/launch" run --dir="$FAKE_GAME" --entry=game.jar --save="$KILL_SAVE" > /tmp/kill.log 2>&1 &
kill_pid=$!
for _ in $(seq 1 50); do
    grep -q 'SLEEPING pid=' /tmp/kill.log 2>/dev/null && break
    sleep 0.1
done
grep -q 'SLEEPING pid=' /tmp/kill.log || { cat /tmp/kill.log >&2; echo "FAIL: kill-test child never started" >&2; exit 1; }
kill -KILL "$kill_pid"
set +e
wait "$kill_pid"
set -e
lock_released=0
for _ in $(seq 1 40); do
    if python3 - "$KILL_SAVE/.sleep.lock" <<'PY'
import fcntl, os, sys
fd = os.open(sys.argv[1], os.O_RDONLY)
try:
    fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    sys.exit(0)
except BlockingIOError:
    sys.exit(1)
finally:
    os.close(fd)
PY
    then
        lock_released=1
        break
    fi
    sleep 0.1
done
[ "$lock_released" -eq 1 ] || { echo "FAIL: namespace init / app child survived outer SIGKILL" >&2; exit 1; }
echo "PASS: SIGTERM (rc=$sig_rc) and outer SIGKILL orphan-free cleanup"

# Verify Java 8 + PipeWire environment variables and optional /run/pipewire ro bind mount
PW_ENV_SAVE=/tmp/fake-save-pw-env
rm -rf "$PW_ENV_SAVE"
mkdir -p "$PW_ENV_SAVE"
pw_env_out=$(PATH="$FAKE_BIN:$PATH" \
    XDG_RUNTIME_DIR="$STAGE_CHECK" \
    GIZLET_RUNNER_ROOT="$RT" \
    GIZLET_RUNTIME_1="$MOCK_RT1" \
    GIZLET_RUNTIMES_JSON="$RUNTIMES_JSON_ID" \
    SDL_GAMECONTROLLERCONFIG="19000000010000008811000088010000,r36s_Gamepad,a:b1,b:b0,x:b2,y:b3,platform:Linux," \
    GIZLET_J2ME_DRY_RUN=env \
    "$RT/bin/launch" run --dir="$FAKE_GAME" --entry=game.jar --save="$PW_ENV_SAVE")
if printf '%s\n' "$pw_env_out" | grep -q '^ENV SDL_GAMECONTROLLERCONFIG='; then
    echo "FAIL: legacy SDL_GAMECONTROLLERCONFIG leaked into child_env:" >&2
    printf '%s\n' "$pw_env_out" >&2
    exit 1
fi
for expected_env in \
    'ENV JAVA_HOME=/opt/java8' \
    'ENV PATH=/opt/java8/bin:/usr/lib/freej2me:/usr/bin:/bin' \
    'ENV LD_LIBRARY_PATH=/data/device/runtime/1/lib:/opt/java8/lib/aarch64:/opt/java8/lib/aarch64/server:/opt/java8/lib/aarch64/jli:/opt/java8/lib' \
    'ENV FONTCONFIG_FILE=/opt/java8/conf/fonts/fonts.conf' \
    'ENV PIPEWIRE_RUNTIME_DIR=/run/pipewire' \
    'ENV PIPEWIRE_CONFIG_DIR=/data/device/runtime/1/share/pipewire' \
    'ENV PIPEWIRE_MODULE_DIR=/data/device/runtime/1/lib/pipewire-0.3' \
    'ENV SPA_PLUGIN_DIR=/data/device/runtime/1/lib/spa-0.2'
do
    printf '%s\n' "$pw_env_out" | grep -Fxq "$expected_env" || {
        echo "FAIL: missing '$expected_env' in child_env:" >&2
        printf '%s\n' "$pw_env_out" >&2
        exit 1
    }
done

if [ ! -e /run/pipewire ]; then
    printf '%s\n' "$pw_env_out" | grep -Fxq 'PW_DIR=0' || {
        echo "FAIL: expected PW_DIR=0 when host lacks /run/pipewire" >&2
        exit 1
    }
    if mkdir -p /run/pipewire 2>/dev/null; then
        CREATED_PW_DIR=1
        python3 - <<'PY'
import os, pathlib, socket
os.chmod("/run/pipewire", 0o755)
sock_path = "/run/pipewire/pipewire-0"
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
s.bind(sock_path)
s.close()
os.chmod(sock_path, 0o660)
uid_map = pathlib.Path("/proc/self/uid_map").read_text(encoding="utf-8").split()
if os.geteuid() == 0 and uid_map == ["0", "0", "4294967295"]:
    os.chown(sock_path, 0, 29)
PY
        pw_present_out=$(PATH="$FAKE_BIN:$PATH" \
            XDG_RUNTIME_DIR="$STAGE_CHECK" \
            GIZLET_RUNNER_ROOT="$RT" \
            GIZLET_RUNTIME_1="$MOCK_RT1" \
            GIZLET_RUNTIMES_JSON="$RUNTIMES_JSON_ID" \
            GIZLET_J2ME_DRY_RUN=env \
            "$RT/bin/launch" run --dir="$FAKE_GAME" --entry=game.jar --save="$PW_ENV_SAVE")
        printf '%s\n' "$pw_present_out" | grep -Fxq 'PW_DIR=1' || { echo "FAIL: expected PW_DIR=1" >&2; exit 1; }
        printf '%s\n' "$pw_present_out" | grep -Fxq 'PW_SOCK=1' || { echo "FAIL: expected PW_SOCK=1" >&2; exit 1; }
        printf '%s\n' "$pw_present_out" | grep -Fxq 'PW_RO_FLAGS=1' || {
            echo "FAIL: expected PW_RO_FLAGS=1 (ro,nosuid,nodev,noexec)" >&2
            exit 1
        }
        if python3 -c 'import os, pathlib, sys; sys.exit(0 if (os.geteuid() == 0 and pathlib.Path("/proc/self/uid_map").read_text().split() == ["0", "0", "4294967295"]) else 1)'; then
            pw_groups=$(printf '%s\n' "$pw_present_out" | awk -F= '$1 == "GROUPS" { print $2 }')
            case ",$pw_groups," in
                *,29,*) ;;
                *) echo "FAIL: drop_nobody groups missing pipewire socket gid 29 (got: $pw_groups)" >&2; exit 1 ;;
            esac
        fi
        rm -rf /run/pipewire
        CREATED_PW_DIR=0
    fi
fi
echo "PASS: Java 8 & PipeWire env vars, /run/pipewire ro bind mount, and socket group forwarding"

if GIZLET_RUNNER_ROOT="$RT" GIZLET_RUNTIME_1="$MOCK_RT1" GIZLET_JAVA8_ROOT="$MOCK_JAVA8" \
    "$RT/bin/launch" run --dir="$FAKE_GAME" --entry=../etc/passwd --save="$FAKE_SAVE" 2>/dev/null; then
    echo "FAIL: accepted .. path traversal" >&2
    exit 1
fi

echo "ALL SMOKE TESTS PASSED"
