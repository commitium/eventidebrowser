<p align="center">
  <img src="branding/logo/eventide.svg" width="128" alt="Eventide Browser logo">
</p>

<h1 align="center">Eventide Browser</h1>
<p align="center"><em>Chromium inside.</em></p>

Eventide is a lightweight, fast, visually distinctive desktop web browser built on
Chromium (Blink + V8) with native Chromium Views, made by Sololabs. It has a
minimal interface with vertical tabs by default.
It needs no account and runs no unnecessary background services.

> **Status:** 0.1.0 "Dusk" is in progress. It sets up the build system,
> patch series and branding, then produces a working, secure executable.
> Eventide-exclusive features come after that.

## Principles

- Performance first, measured rather than claimed.
- Minimal, distraction-free interface.
- Native desktop integration. Linux first; Windows and macOS planned.
- Privacy without breaking websites.
- Chromium's security mechanisms are kept intact.
- Full Chromium extension compatibility.

## Planned features

Spaces (tab workspaces) · Sleep (inactive-tab memory management) · Shield
(ad and tracker blocking) · Command (command palette) · Vault (local password
manager) · Themes · Split View · Compact Mode.

## Building

```sh
./eventide doctor
./eventide all          # bootstrap, sync Chromium, patch, brand, build
./eventide run
```

`./eventide package` then builds a Linux `.tar.xz` containing the graphical
installer:

<p align="center"><img src="docs/images/installer.png" width="640" alt="Eventide installer"></p>

See [docs/BUILDING.md](docs/BUILDING.md) and [docs/PATCHES.md](docs/PATCHES.md).

## License

Eventide's own code and patches are © Sololabs, BSD-3-Clause (see [LICENSE](LICENSE)).
Chromium is © The Chromium Authors under its own licenses.
