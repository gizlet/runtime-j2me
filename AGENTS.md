# runtime-j2me

`io.gizlet.runtime-j2me`: Shared FreeJ2ME-Plus Java ME (J2ME) runtime reusing github.com/gizlet/runtime-java8 for Gizlet OS (`j2me`).

## Invariants
- Schema 3 `kind = "runtime"` package (`runtime = 1`, `entry = "bin/launch"`, `rootfs = "runtime.sqfs"`).
- Reuse Runtime 1 (`libc6`, `ld-linux-aarch64.so.1`, `libstdc++`, `libgcc_s`, Mesa/EGL/GLES/GBM/DRM, ALSA, PipeWire, SDL2, udev, zlib, zstd, FreeType, libpng16); never duplicate them in `runtime.sqfs`.
- Run unprivileged (UID 20001+, `NoNewPrivs=1`, no `/dev/uinput`), isolate all writable state in `GIZLET_SAVE_DIR`, bind `/run/pipewire` and export PipeWire env vars.
- Build reproducibly through Bazel (`@gizlet_os`, `debian_rootfs`, `krun_action`) against the Debian `forky` snapshot matching `gizlet/os/runtime/packages.json`.
- Never commit copyrighted ROMs, BIOS files, or credentials. Ship `NOTICE.md` and `dist/sources/*-source.tar`.
