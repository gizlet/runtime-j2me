# runtime-j2me

`io.gizlet.runtime-j2me`: FreeJ2ME-Plus Java ME (J2ME / MIDP / DoJa) shared runtime (`runtime = 1`, `kind = "runtime"`, `entry = "bin/launch"`, `rootfs = "runtime.sqfs"`, `runtimes = ["github.com/gizlet/runtime-java8"]`). `bin/launch` is the static C container launcher in `app/launch.c` + `app/j2me_cfg.c`; `usr/lib/freej2me/freej2me-sdl` is the native ARM64 SDL2 KMSDRM frontend in `frontend/freej2me_sdl.c`; `usr/share/freej2me/freej2me-sdl.jar` is FreeJ2ME-Plus compiled strictly for Java 8 (`major <= 52`) with `patches/gizlet_audio_and_io.patch`.

## Runner contract
`bin/launch run --dir=<app_dir> --entry=<relpath> --save=<save_dir> [-- [--width W] [--height H] [--rotate 0|90|180|270] [--fps N] [--phone N] [--sound on|off] [--scale nearest|linear]]` (also `--help`, `--version`)
- `--dir`, `--entry`, and `--save` default to `GIZLET_APP_DIR` (falling back to `GIZLET_PAYLOAD_ROOT`), `GIZLET_ENTRY`, and `GIZLET_SAVE_DIR`. `--entry` must be a canonical relative path inside `--dir` pointing to a regular file (`.jar`, `.jad`, `.kjx`, `.msd`).
- Resolves `io.gizlet.runtime-java8` from `GIZLET_JAVA8_ROOT` (testing override), then `GIZLET_RUNTIMES_JSON` (matching `id == "io.gizlet.runtime-java8"` or `mount_names` containing `jre8.squashfs` / `zulu8.squashfs`), then `/run/gizlet/mnt/io.gizlet.runtime-java8`, and bind-mounts it read-only at `/opt/java8`.
- Captures host `gizlet input resolve --sh` (with `PR_SET_PDEATHSIG(SIGKILL)`) before entering private namespaces and writes `/save/config/freej2me/input.cfg`.
- Runs `freej2me-sdl` with `JAVA_HOME=/opt/java8`, `PATH=/opt/java8/bin:/usr/lib/freej2me:/usr/bin:/bin`, `LD_LIBRARY_PATH=/data/device/runtime/1/lib:/opt/java8/lib/aarch64:/opt/java8/lib/aarch64/server:/opt/java8/lib/aarch64/jli:/opt/java8/lib`, PipeWire/ALSA/Mesa env vars, and `HOME=/save`. All FreeJ2ME-Plus writable files (`freej2me_system/`, `config/`, `rms/`) live under `/save/work`.
- Supports `GIZLET_J2ME_DRY_RUN=1|env|sleep` test hooks.

## Invariants
- **No bundled JRE & Runtime 1 sharing**: `runtime.sqfs` must NEVER contain JRE files (`rt.jar`, `libjvm.so`, `bin/java`), absolute/escaping symlinks, or Runtime 1 libraries (`libc6`, `ld-linux-aarch64.so.1`, `libstdc++`, `libgcc_s`, Mesa/EGL/GLES/GBM/DRM/LLVM, ALSA, PipeWire, SDL2, libudev, zlib, zstd, FLAC, freetype, libpng16, gconv). `runtime/build_runtime.sh` and `tests/smoke_test.sh` enforce this.
- **Java 8 bytecode compatibility**: `freej2me-sdl.jar` is compiled with `javac --release 8`; both `runtime/build_freej2me.sh` and `tests/smoke_test.sh` assert every `.class` entry has major version `<= 52`.
- **Non-root & sandbox**: runs as an unprivileged UID (20001+) with `PR_SET_NO_NEW_PRIVS`, no `/dev/uinput`, symlink/hard-link defenses inside `/save`, optional read-only `/run/pipewire` bind mount (`ro,nosuid,nodev,noexec`), and orphan-free SIGTERM/SIGKILL cleanup (including `PR_SET_PDEATHSIG(SIGTERM)` on the Java subprocess).
- **Controls**: Fn (`SDL_CONTROLLER_BUTTON_GUIDE`) is strictly ignored and reserved for Gizlet OS.
- **Build & compliance**: Bazel only (`MODULE.bazel` pins `gizlet_os` `d5a50933b374918d328e13f5604b514b26dc565f` and Debian `forky` snapshot `20261208T000000Z`). Never commit copyrighted `.jar`/`.jad` games, BIOS files, or credentials. Validate with `./scripts/ci.sh` and `check-project.py`. Releases ship `dist/sources/io.gizlet.runtime-j2me-<ver>-NOTICE.md` and `*-source.tar` (containing this repo, upstream `freej2me-plus` tarball, Debian `glibc` source, and `relink/launch-relink.tar`).
