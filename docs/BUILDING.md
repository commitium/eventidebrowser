# Building Eventide Browser

## Requirements

- Linux x86-64 (developed on Ultramarine 45 / Fedora 45, KDE Plasma).
- ~150 GB free disk (no-history checkout ≈ 35 GB, release build ≈ 50–80 GB).
- 16 GB RAM minimum; 32 GB recommended.
- Host packages: `sudo dnf install $(cat config/fedora-packages.txt)`.

Chromium's own clang, libc++, GN, Ninja and Debian sysroot are downloaded by
the checkout, so the result does not depend on the host compiler.

**Run builds from a host terminal** (Konsole, etc.). Flatpak IDEs such as the
Flatpak VS Code run commands inside a bubblewrap sandbox; Chromium's sandbox
cannot nest inside it and host tools are not visible. `./eventide doctor`
warns about this.

## Where things live

The Chromium build cannot handle paths containing spaces, so the checkout lives
outside this repository:

```
$EVENTIDE_WORKDIR            default: ~/eventide-build
  depot_tools/
  chromium/.gclient
  chromium/src/           Chromium, patched on branch "eventide"
  chromium/src/out/Release
```

## Steps

```sh
./eventide doctor            # check disk, RAM, tools, sandbox
./eventide bootstrap         # clone depot_tools
./eventide sync              # fetch pinned Chromium + deps + hooks (hours)
./eventide patch apply       # apply patches/series as commits
./eventide brand             # apply logo, names, strings
./eventide build             # gn gen + autoninja chrome chrome_sandbox
./eventide run               # launch out/Release/chrome
```

Then package it:

```sh
./eventide package        # -> $EVENTIDE_WORKDIR/dist/eventide-browser-<ver>-linux-x64.tar.xz
./eventide installer --screenshots /tmp/shots   # installer only + page renders
```

The archive contains `eventide-installer` (graphical; `--unattended` for
scripts) and the payload. Building the installer needs `meson`, `ninja`,
`g++` and `gtk3-devel`.

`./eventide all` runs every build step. Pass `-j N` to `build` to cap parallel jobs
if the machine runs out of memory (each compile job can use 1–2 GB).

Profiles live in `config/args/`: `release` (default) and `debug`
(component build, fast incremental linking): `./eventide build --profile debug`.

## Expected times (i7-1265U, 32 GB)

The first full release build takes several hours. Later builds are
incremental. These are estimates; record real numbers in CLAUDE.md.
