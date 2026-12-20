# Eventide Browser: project memory

Read this first in every session. Keep it current: update **Progress** and
**Decisions** as work lands.

## Identity

- **Eventide Browser** is an independent desktop browser, first developed in
  October 2026 and now being rebuilt from scratch with a better architecture.
- **Name:** always "Eventide" or "Eventide Browser". The project was called
  *Solos Browser* until 2026-12-20, when the owner renamed all branding to
  Eventide. Don't reintroduce "Solos" anywhere. The local folder is
  `~/Desktop/Development/Sololabs/Eventide Browser`.
- A Chromium fork: Blink, V8, C++, native Chromium Views.
  **Never** Electron, CEF, QtWebEngine or any other framework without the
  owner's explicit approval.
- **Publisher / company line:** Sololabs (BRANDING `COMPANY_*`, copyright,
  package vendor, AppStream developer). App ID: `com.sololabs.Eventide`.
- Visual identity: the **tide logo** (`branding/logo/eventide.svg`): a ringed
  blue sun setting into the tide on a navy-to-black disc, with a white wave
  line and a fainter blue tide line. Vertical tabs by default, minimal
  toolbar, custom new tab page. Tagline: **"Chromium inside."**
- Logo colours: night `#1F208B` to `#000000`, sun `#3D6AFE` to `#254099`,
  sea `#0B0C3A` to `#000000`, ring and wave `#FFFFFF`, tide line `#7E9BFF`.
- Retired logo: `eventide-wheel.svg` (+ `eventide-wheel-reference.png`), the
  owner's first design, a three-segment wheel. It was retired because it
  closely followed the Chromium logo (see D10). Don't use it or derive new
  marks from it.
- **UI palette follows the logo** (owner decision 2026-12-20; this replaces
  the original spec's plum/charcoal/muted-pink). The installer
  (`installer/linux/data/style.css`) is the reference implementation:
  - surfaces: window `#141418`, side panels `#0D0D11`, raised `#1B1B20`,
    borders `#2C2C34`
  - text: primary `#E9E9EE`, secondary `#9A9AA6`, muted `#8A8A96`
  - accent: buttons `#4F74FF` (hover `#6585FF`), selection, focus and
    progress `#5B7CFF`, highlight text `#7E9BFF`, selected tint `#161B36`
  - brand: night `#1F208B`, sun `#3D6AFE`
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
branding/logo/        eventide.svg (tide logo): source of all icons
tools/branding.py     generated branding overlay (BRANDING, strings, icons)
tools/package.py      Linux dist: payload staging, installer build, .tar.xz
installer/linux/      graphical installer (GTK 3, C++, meson)
packaging/linux/      desktop entry template, AppStream metainfo, launcher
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
  "Dusk"). The Chromium version and User-Agent stay upstream for site
  compatibility.
- **D8 Toolchain.** Chromium's bundled clang and Debian sysroot
  (`use_sysroot=true`) give builds that don't depend on Fedora's compilers.
- **D9 License.** Eventide code and patches are © Sololabs, BSD-3-Clause,
  matching Chromium. The owner may change this.
- **D10 Logo and trademarks.** The first logo (three-segment wheel) closely
  followed the Chromium logo, a Google trademark, in the same product
  category. On 2026-12-20 the owner replaced it with the tide logo, which
  keeps the palette but not the wheel construction. Rule: Eventide marks must
  not resemble Chromium's or Chrome's logos. "Chromium inside" is fine as a
  factual statement, but never imply that Google endorses Eventide. Consider a
  trademark-attorney check before a commercial launch.
- **D11 Our own Linux installer and packaging**, not Chromium's
  `chrome/installer/linux` targets. `./eventide package` builds
  `eventide-browser-<ver>-linux-x64.tar.xz`, which contains a graphical
  installer (`installer/linux`, GTK 3 + C++) and a payload. GTK 3 adds no
  dependency, because Chromium needs it at runtime anyway. The installer's
  look follows the owner's design (two panes, numbered steps, scope cards).
  "Just me" installs to `~/.local/share/sololabs/eventide-browser`;
  "Everyone" installs to `/opt/sololabs/eventide-browser` via pkexec. The
  GUI runs itself with `--unattended` as a child (through pkexec for system
  scope), so the privileged part has no UI. Upgrades replace only directories
  that carry the `.eventide-install` marker, and `uninstall.sh` is written at
  install time. The file manifest in `tools/package.py` must be checked
  against the first real build. An RPM may follow later.
- **D12 Desktop identity:** app ID, desktop file, icon name, StartupWMClass
  and (to patch) the Wayland app_id / X11 WM_CLASS are all
  `com.sololabs.Eventide`. The launcher is `eventide-browser` and the binary
  `eventide`. The profile folder is `~/.config/eventide-browser`.

## Environment

Ultramarine Linux 45 (Fedora-based), KDE Plasma, i7-1265U (10C/12T),
32 GB RAM, 1 TB NVMe (btrfs, zstd). GitHub via `gh`.

## Milestone 0.1.0 "Dusk": functional, secure, branded executable

- [x] Inspect environment, storage and Chromium requirements
- [x] Repository, build tool (`./eventide`), patch system, docs, logo
- [x] Pin Chromium 159.0.8154.112 (latest Linux stable on 2026-12-20)
- [ ] Bootstrap depot_tools and sync Chromium on the host
- [ ] Verify GN args against `gn args out/Release --list`
- [ ] Patch `core/user-data-dir`: profile in `~/.config/eventide-browser`
      (`chrome/common/chrome_paths_linux.cc`) so Chromium profiles are untouched
- [ ] Patch `core/linux-identity`: WM_CLASS / Wayland app_id
      `com.sololabs.Eventide` (matches the desktop entry, see D12)
- [ ] Patch `core/no-api-keys-infobar`: suppress the "Google API keys are
      missing" infobar
- [ ] Verify branding: window title, About page, icons ("Chromium inside" on About)
- [ ] First release build; launch; check `chrome://sandbox`, `chrome://version`
- [x] Graphical installer + `./eventide package` (tested on a mock build)
- [ ] Verify the package manifest against the first real build; test the
      installer on the host (both scopes, pkexec, desktop shortcut)
- [ ] Record build time, binary size, memory with 1 and 10 tabs (method below)

Next milestones: theme and colours → vertical tabs default → new tab page →
exclusive features.

## Progress log

- 2026-12-20: Project started. Environment inspected. Repo scaffolded with
  `./eventide`, patch system, branding, docs; patch workflow tested on a mock
  tree. Found the VS Code terminal is Flatpak-sandboxed (no `gh`, `rpm`,
  `magick`; no host access), so GitHub setup, sync and builds run from a host
  terminal.
- 2026-12-20: Renamed all branding from Solos to Eventide (product name, CLI
  `./eventide`, `EVENTIDE_*` variables, `Eventide-Patch` trailer, profile
  folder `eventide-browser`, logo file) before any checkout or push existed.
- 2026-12-20: New logo from the owner (`Frame 3.png`), traced to
  `eventide.svg` (geometry fitted from pixels; render differs only by
  anti-aliasing). Company line is Sololabs. Milestone renamed to "Dusk".
  Built the graphical installer to match the owner's Solos installer design,
  in the logo's colours; packaging tested end to end on a mock build
  (install, upgrade, system root, uninstall). Folder renamed to
  `Eventide Browser`. Owner created github.com/commitium/eventidebrowser
  (remote `origin`); pushing must happen from a host terminal (the sandbox has
  no GitHub credentials).
- 2026-12-20: UI palette set to follow the logo (navy/blue accents on
  charcoal). Fixed `./eventide bootstrap` so depot_tools' first-run setup
  isn't blocked by DEPOT_TOOLS_UPDATE=0 (tested in the sandbox).
- 2026-12-20: Replaced the wheel logo with the tide logo to avoid Chromium
  trademark confusion (D10); installer and icons regenerated from it.
