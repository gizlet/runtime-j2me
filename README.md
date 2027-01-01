# gizlet/runtime-j2me

`io.gizlet.runtime-j2me`: Shared FreeJ2ME-Plus Java ME (J2ME / MIDP / DoJa) runtime for Gizlet OS (`j2me`), built as a Schema 3 `kind = "runtime"` package (`runtime = 1`, `entry = "bin/launch"`, `rootfs = "runtime.sqfs"`). It declares `runtimes = ["github.com/gizlet/runtime-java8"]` so Gizlet OS mounts the shared OpenJDK 8 JRE instead of duplicating a JRE inside this package. Requires Gizlet OS 0.11.9 or later.

## Architecture

- **`bin/launch`** (`app/launch.c`, `app/j2me_cfg.c`): Statically linked ARM64 container launcher.
  - Parses `GIZLET_RUNTIMES_JSON` (matching `id == "io.gizlet.runtime-java8"` or `mount_names` containing `jre8.squashfs` / `zulu8.squashfs`, with `GIZLET_JAVA8_ROOT` override for testing) and bind-mounts the shared Java 8 JRE read-only at `/opt/java8`.
  - Runs unprivileged (`CLONE_NEWUSER|CLONE_NEWPID|CLONE_NEWNS` + `pivot_root` + `PR_SET_NO_NEW_PRIVS`, dropping to `nobody` when mapped on root invocations).
  - Bind-mounts Gizlet OS Runtime 1 at `/data/device/runtime/1` and `/lib/ld-linux-aarch64.so.1`, `--dir` read-only at `/game`, `--save` read-write at `/save`, and optional `/run/pipewire` read-only (`ro,nosuid,nodev,noexec`).
  - Exports `JAVA_HOME=/opt/java8`, `PATH=/opt/java8/bin:...`, `LD_LIBRARY_PATH=/data/device/runtime/1/lib:/opt/java8/lib/aarch64:/opt/java8/lib/aarch64/server:/opt/java8/lib/aarch64/jli:/opt/java8/lib`, PipeWire/ALSA/Mesa env vars, and `HOME=/save`.
- **`usr/lib/freej2me/freej2me-sdl`** (`frontend/freej2me_sdl.c`, `frontend/j2me_input.{h,c}`): Native ARM64 SDL2 KMSDRM frontend linking strictly against Runtime 1 (`libSDL2-2.0.so.0`, `libm.so.6`, `libc.so.6`; zero X11/Wayland/FreeImage dependencies).
  - Launches `/opt/java8/bin/java -Djava.awt.headless=true -jar /usr/share/freej2me/freej2me-sdl.jar ...` with `cwd = /save/work` and `PR_SET_PDEATHSIG(SIGTERM)`.
  - Streams RGB24 frames via FreeJ2ME-Plus's binary pipe protocol with aspect-ratio-preserving scaling, dynamic LCD resize, rotation (`0`/`90`/`180`/`270`), and automatic `Shift_JIS`/`EUC_KR` encoding restart.
  - Consumes Gizlet OS's canonical Linux `xpad` Xbox 360 virtual gamepad (`045e:028e`, `Microsoft X-Box 360 pad`) via native `SDL_GameController` (without `SDL_GAMECONTROLLERCONFIG` overrides) and applies all 16 resolved bindings from `/save/config/freej2me/input.cfg` (`gizlet input resolve --sh`, honoring `GIZLET_SWAP_AB` and `GIZLET_INPUT_CONFIG` once without double-swapping) to FreeJ2ME-Plus keypad keys `0..19`, while strictly reserving **Fn (Guide)** for Gizlet OS.
- **`usr/share/freej2me/freej2me-sdl.jar`**: Headless FreeJ2ME-Plus JAR compiled with `javac --release 8` (all `.class` files verified major version `<= 52` for Java 8 compatibility), patched (`patches/gizlet_audio_and_io.patch`) for full pipe reads, literal `+` path handling, and silent fallback when no MIDI SoundFont or audio device is available.

## Runner contract

```sh
bin/launch run --dir=<app_dir> --entry=<relpath> --save=<save_dir> \
  [-- [--width W] [--height H] [--rotate 0|90|180|270] [--fps N] [--phone N] [--sound on|off] [--scale nearest|linear]]
```

- Supports `.jar`, `.jad`, `.kjx`, and `.msd` entries under `--dir` (mounted read-only at `/game`).
- Defaults to `240x320`, `0°` rotation, `60` FPS, sound `on`, `nearest` scaling.
- Isolates all writable state (`freej2me_system/`, `config/`, `rms/`) under `--save/work` and input config under `--save/config/freej2me/input.cfg`.

## Default Handheld Controls

| Handheld Input | J2ME Phone Key |
| --- | --- |
| D-Pad | Up / Down / Left / Right |
| Left Analog Stick | Num 2 / 8 / 4 / 6 |
| A (resolved confirm) | Fire / OK |
| B (resolved cancel) | Num 0 |
| Select / Start | Left Softkey / Right Softkey |
| Y / X | Num 7 / Num 9 |
| L1 / R1 | Num 1 / Num 3 |
| L2 / R2 | `*` / `#` |
| L3 / R3 | Num 5 / CLR |
| Fn (Guide) | Reserved for Gizlet OS (ignored) |

## Build, test, and package

Builds are hermetic through Bazel (`@gizlet_os`, pinned Debian `forky` snapshot `20261208T000000Z`) and run identically on Apple Silicon macOS (`libkrun`) and ARM64 Linux CI:

```sh
./scripts/ci.sh           # runs ./scripts/dev.sh all (+ host UID 20001 check on Linux ARM64)
./scripts/dev.sh test     # C unit tests, VM smoke test (ELF/JAR/e2e/container), packaging test
./scripts/dev.sh package  # emits dist/*.gzl, dist/sources/*-NOTICE.md and *-source.tar
```

No copyrighted `.jar`/`.jad` games, BIOS files, or credentials are included in this repository.
