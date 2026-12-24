#!/usr/bin/env bash
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
"$ROOT/scripts/dev.sh" all

# On ARM64 Linux CI hosts where sudo is available, verify real non-root
# UID 20001 + NoNewPrivs=1 + loop-mounted runtime.sqfs + GIZLET_RUNTIMES_JSON Java 8 bind.
if [ "$(uname -s)/$(uname -m)" = "Linux/aarch64" ] && command -v sudo >/dev/null 2>&1 && sudo -n true 2>/dev/null; then
    echo "=== Host verification: UID 20001 + NoNewPrivs=1 + loop-mounted runtime.sqfs ==="
    gzl=$(ls -t "$ROOT"/dist/io.gizlet.runtime-j2me-*-aarch64-unknown-linux-gnu-lite.gzl | head -n 1)
    work=$(mktemp -d)
    mnt="$work/mnt"
    game="$work/My J2ME Game"
    java8="$work/mock-java8"
    cleanup_host() {
        sudo umount "$game" 2>/dev/null || true
        sudo umount "$mnt" 2>/dev/null || true
        sudo rm -rf "$work"
    }
    trap cleanup_host EXIT

    pkg="$work/pkg"
    rt1="$work/rt1"
    save="$work/save"
    mkdir -p "$pkg" "$mnt" "$game" "$rt1/lib" "$save" "$java8/bin" "$java8/lib/aarch64/server" "$java8/lib/aarch64/jli"
    python3 -I -m zipfile -e "$gzl" "$pkg"
    chmod 0755 "$pkg/bin/launch"
    sudo mount -t squashfs -o loop,ro,nodev,nosuid,noatime "$pkg/runtime.sqfs" "$mnt"
    sudo mount -t tmpfs -o mode=0755,noatime,nodiratime tmpfs "$game"
    sudo sh -c ': > "$1/game.jar" && chmod 0444 "$1/game.jar"' _ "$game"
    printf '#!/bin/sh\nexit 0\n' > "$java8/bin/java"
    chmod 0755 "$java8/bin/java"
    for lib in ld-linux-aarch64.so.1 libc.so.6; do
        for dir in /lib /lib/aarch64-linux-gnu /usr/lib/aarch64-linux-gnu; do
            if [ -e "$dir/$lib" ]; then
                cp -L "$dir/$lib" "$rt1/lib/$lib"
                break
            fi
        done
    done
    chmod 0755 "$work" "$rt1" "$rt1/lib" "$pkg" "$pkg/bin" "$java8" "$java8/bin"
    chmod 0755 "$rt1/lib/ld-linux-aarch64.so.1"
    chmod 0644 "$rt1/lib/libc.so.6"
    sudo chown 20001:20001 "$save"
    sudo chmod 0700 "$save"

    sudo python3 - "$pkg/bin/launch" "$mnt" "$rt1" "$java8" "$game" "$save" <<'PY'
import ctypes, json, os, pathlib, subprocess, sys

launch_bin, mnt, rt1, java8, game, save = sys.argv[1:]
libc = ctypes.CDLL("libc.so.6", use_errno=True)
PR_SET_NO_NEW_PRIVS = 38

def drop_privs():
    os.setgid(20001)
    os.setuid(20001)
    os.umask(0o007)
    if libc.prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0:
        err = ctypes.get_errno()
        raise OSError(err, os.strerror(err))

runtimes_json = json.dumps([
    {
        "id": "io.gizlet.runtime-java8",
        "mount_names": ["jre8.squashfs", "zulu8.squashfs"],
        "path": java8,
    }
])

res = subprocess.run(
    [launch_bin, "run", f"--dir={game}", "--entry=game.jar", f"--save={save}", "--", "--width", "240", "--height", "320", "--rotate", "90"],
    env={
        "PATH": "/usr/bin:/bin",
        "HOME": "/nonexistent-host-home",
        "XDG_RUNTIME_DIR": "/nonexistent-xdg-runtime",
        "TMPDIR": "/nonexistent-host-tmpdir",
        "GIZLET_RUNNER_ROOT": mnt,
        "GIZLET_RUNTIME_1": rt1,
        "GIZLET_RUNTIMES_JSON": runtimes_json,
        "GIZLET_J2ME_DRY_RUN": "1",
    },
    preexec_fn=drop_privs,
    capture_output=True,
    text=True,
)
if res.returncode != 0:
    sys.stderr.write(res.stdout + res.stderr)
    raise SystemExit(f"host UID 20001 J2ME launch failed: {res.returncode}")
expected = "DRY_RUN root=/ save=/save game=/game/game.jar ld_ok=1 rt1_ok=1 java8_ok=1 java8_ro=1 game_ro=1 jar_ok=1 caps_zero=1 remount_denied=1 width=240 height=320 rotate=90"
assert expected in res.stdout, res.stdout
cfg = pathlib.Path(save) / "config" / "freej2me" / "input.cfg"
assert cfg.is_file(), "missing host UID 20001 input.cfg"
assert os.stat(cfg).st_uid == 20001, f"expected uid 20001, got {os.stat(cfg).st_uid}"
print("PASS: host UID 20001 + NoNewPrivs=1 + loop squashfs + GIZLET_RUNTIMES_JSON Java 8 bind")
PY
fi
