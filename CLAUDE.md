# Eventide Browser: project memory

Read this first in every session. Keep it current: update **Progress** and
**Decisions** as work lands.

## Identity

- **Eventide Browser** is an independent desktop browser, first developed in
  October 2026 and now being rebuilt from scratch with a better architecture.
- **Name:** always "Eventide" or "Eventide Browser". The project was called
  *Solos Browser* until 2026-12-20, when the owner renamed all branding to
  Eventide. Don't reintroduce "Solos" anywhere (the local folder is still
  named `Solos Browser`; that is only a directory name).
- A Chromium fork: Blink, V8, C++, native Chromium Views.
  **Never** Electron, CEF, QtWebEngine or any other framework without the
  owner's explicit approval.
- Visual identity: planetary logo (`branding/logo/eventide.svg`), dark plum and
  charcoal UI, muted pink accents, vertical tabs by default, minimal toolbar,
  custom new tab page. Tagline: **"Chromium inside."**
- Palette (working values): charcoal `#1E1C21`, plum `#3B1F3A` / `#4A2347`,
  muted pink `#D99AB6`, highlight `#F2C9DA`.
- Philosophy: performance first; minimal UI; native integration; privacy
  without breaking sites; no unnecessary background services; no mandatory
  accounts or AI subscriptions.
- Platforms: Linux first. Windows and macOS planned.

### Feature roadmap

Standard: vertical and horizontal tabs, tab groups, pinned tabs, custom
omnibox with suggestions, bookmarks, history, downloads, private browsing,
extensions, configurable search engines, session restore, DevTools, multiple
profiles.

Eventide exclusives: **Spaces** (tab workspaces), **Sleep** (inactive-tab
memory management), **Shield** (ad and tracker blocking), **Command** (command
palette), **Vault** (local passwords), **Themes**, **Split View**,
**Compact Mode** (collapsible sidebar).

Performance reference: the original prototype reportedly used ~147 MB with 1
tab and ~470.5 MB with 10 Wikipedia tabs. These are unverified historical
numbers, not targets. Measure, don't assume.

## Repository layout

```
eventide                 Python CLI driving the whole build (./eventide --help)
CHROMIUM_VERSION      pinned Chromium stable tag
EVENTIDE_VERSION         Eventide product version
config/args/          GN args: common.gn + release.gn / debug.gn profiles
config/fedora-packages.txt
patches/series        ordered patch list; patches/<area>/<name>.patch
branding/logo/        eventide.svg: source of all icons
tools/branding.py     generated branding overlay (BRANDING, strings, icons)
docs/                 BUILDING.md, PATCHES.md
```

Chromium itself lives in `$EVENTIDE_WORKDIR` (default `~/eventide-build`), **not**
in this repo: `depot_tools/`, `chromium/src/` (branch `eventide`, baseline tag
`eventide-baseline`), `chromium/src/out/Release/`.

## Development rules

1. Change Chromium only through `patches/` (see docs/PATCHES.md). Each commit
   on the `eventide` branch carries an `Eventide-Patch: <path>` trailer. Run
   `./eventide patch export` and commit the patch files to this repo.
2. Keep patches small and focused. Put new code in new files
   (`chrome/browser/eventide/`, `chrome/browser/ui/views/eventide/`) rather than
   editing upstream files.
3. Never weaken Chromium security: keep the sandbox, site isolation and
   process model; don't remove security UI. Track Chromium stable updates
   promptly, since they carry security fixes.
4. A milestone isn't done until the browser builds and runs from a clean
   `./eventide all`.
5. Performance claims need measurements (method + numbers) recorded here.
6. Build and run on the **host**, not inside a Flatpak sandbox (the owner's
   VS Code is a Flatpak; its terminal is sandboxed).
7. Use git for everything; small commits with clear messages.
8. No accounts, telemetry or AI services added to the product.

## Architectural decisions

- **D1 Patch series, not a source fork.** Eventide is a pinned Chromium tag plus
  `patches/series`, like ungoogled-chromium/Helium. Small repo, reviewable
  diffs, mechanical rebases.
- **D2 Checkout outside the repo.** The repo path contains a space, which
  Chromium's build rejects. `EVENTIDE_WORKDIR` (default `~/eventide-build`).
- **D3 Git-native patch workflow.** Patches are applied with `git am` as one
  commit each and exported with `git format-patch`. No quilt dependency.
- **D4 Branding is generated** by `tools/branding.py` from `eventide.svg` and
  key/string substitutions, not stored as binary patches. Note: rewriting
  product names in `chromium_strings.grd` changes grit message IDs, so
  translations of those strings fall back to English until Eventide ships its
  own `.xtb` updates.
- **D5 Non-official builds for 0.1.0.** `is_official_build=false` avoids
  ThinLTO/PGO link cost on a laptop. Official builds enable CFI, a security
  hardening, so public release binaries must use an official-build profile
  (to add later, together with measurements).
- **D6 Proprietary codecs on** (H.264/AAC) for website compatibility. Patent
  licensing must be reviewed before distributing binaries publicly.
- **D7 Versioning.** Eventide has its own version (`EVENTIDE_VERSION`, 0.1.0
  "Sunrise"). The Chromium version and User-Agent stay upstream for site
  compatibility.
- **D8 Toolchain.** Chromium's bundled clang and Debian sysroot
  (`use_sysroot=true`) give builds that don't depend on Fedora's compilers.
- **D9 License.** Eventide code and patches are BSD-3-Clause, matching Chromium.
  The owner may change this.

## Environment

Ultramarine Linux 45 (Fedora-based), KDE Plasma, i7-1265U (10C/12T),
32 GB RAM, 1 TB NVMe (btrfs, zstd). GitHub via `gh`.

## Milestone 0.1.0 "Sunrise": functional, secure, branded executable

- [x] Inspect environment, storage and Chromium requirements
- [x] Repository, build tool (`./eventide`), patch system, docs, logo
- [x] Pin Chromium 159.0.8154.112 (latest Linux stable on 2026-12-20)
- [ ] Bootstrap depot_tools and sync Chromium on the host
- [ ] Verify GN args against `gn args out/Release --list`
- [ ] Patch `core/user-data-dir`: profile in `~/.config/eventide-browser`
      (`chrome/common/chrome_paths_linux.cc`) so Chromium profiles are untouched
- [ ] Patch `core/linux-identity`: desktop file name, WM_CLASS
      (`eventide-browser`), app id
- [ ] Patch `core/no-api-keys-infobar`: suppress the "Google API keys are
      missing" infobar
- [ ] Verify branding: window title, About page, icons ("Chromium inside" on About)
- [ ] First release build; launch; check `chrome://sandbox`, `chrome://version`
- [ ] Record build time, binary size, memory with 1 and 10 tabs (method below)

Next milestones: theme and colours → vertical tabs default → new tab page →
exclusive features.

## Progress log

- 2026-12-20: Project started. Environment inspected. Repo scaffolded with
  `./eventide`, patch system, branding, docs; patch workflow tested on a mock
  tree. Found the VS Code terminal is Flatpak-sandboxed (no `gh`, `rpm`,
  `magick`; no host access), so GitHub setup, sync and builds run from a host
  terminal. GitHub repo: `eventide-browser` (private), created with `gh`.
- 2026-12-20: Renamed all branding from Solos to Eventide (product name, CLI
  `./eventide`, `EVENTIDE_*` variables, `Eventide-Patch` trailer, profile
  folder `eventide-browser`, logo file) before any checkout or push existed.
