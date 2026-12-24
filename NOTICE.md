# Third-Party Notices and Compliance (`io.gizlet.runtime-j2me`)

This package (`io.gizlet.runtime-j2me`) distributes the Gizlet OS shared Java ME (J2ME) runtime built from the open-source FreeJ2ME-Plus project and a native ARM64 SDL2 KMSDRM frontend. It reuses `io.gizlet.runtime-java8` (OpenJDK 8 JRE) and Gizlet OS Runtime 1 (`libc6`, Mesa/EGL/GLES, ALSA, PipeWire, SDL2) at runtime without duplicating them.

## Components

- **Gizlet runtime launcher (`bin/launch`) and SDL2 frontend (`usr/lib/freej2me/freej2me-sdl`)**: MIT License (see `LICENSE` in this repository).
- **FreeJ2ME-Plus (`usr/share/freej2me/freej2me-sdl.jar`)**: GNU General Public License v3.0 or later (`GPL-3.0-or-later`), including vendored ObjectWeb ASM (BSD 3-Clause), JLayer (LGPL-2.1), Libretro API (MIT), and MascotME (MIT).
  - Pinned upstream source: `https://github.com/TASEmulators/freej2me-plus/archive/a53d8e6c6c1a32b8812a22b02ef00b19b1775f75.tar.gz`
  - SHA-256: `211e2bc639a4b342212af2c5bebc1c66162aa0808c322b5e7dcc3dfb1557a824`
- **GNU C Library (`libc6` / `libc6-dev`)**: LGPL-2.1-or-later, statically linked into `bin/launch`. Corresponding Debian source packages and static relink objects (`relink/launch-relink.tar`) are shipped in the release `*-source.tar`.

## Corresponding Source

Complete corresponding source code (this repository, the pinned FreeJ2ME-Plus tarball, Debian `glibc` source packages, and `relink/launch-relink.tar`) is published alongside every release as `io.gizlet.runtime-j2me-<version>-source.tar`.
