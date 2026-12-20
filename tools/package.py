"""Builds the Eventide Linux distribution: installer + payload + archive.

Result, in $EVENTIDE_WORKDIR/dist/:

  eventide-browser-<version>-linux-x64/
    eventide-installer          graphical installer (installer/linux)
    payload/eventide/           browser files from out/<Profile>, renamed
    payload/share/              desktop entry template, metainfo, icons
    README.txt
  eventide-browser-<version>-linux-x64.tar.xz
"""

from __future__ import annotations

import shutil
import subprocess
from pathlib import Path

import branding

APP_ID = "com.sololabs.Eventide"
ICON_SIZES = [16, 24, 32, 48, 64, 128, 256, 512]

# (file in out/<Profile>, name in the install directory, required)
# Check against chrome/installer/linux/common/installer.include and the
# packaging file lists in chrome/installer/linux/BUILD.gn when upgrading.
MANIFEST = [
    ("chrome", "eventide", True),
    ("chrome_sandbox", "chrome-sandbox", True),
    ("chrome_crashpad_handler", "chrome_crashpad_handler", True),
    ("icudtl.dat", "icudtl.dat", True),
    ("resources.pak", "resources.pak", True),
    ("chrome_100_percent.pak", "chrome_100_percent.pak", True),
    ("chrome_200_percent.pak", "chrome_200_percent.pak", True),
    ("v8_context_snapshot.bin", "v8_context_snapshot.bin", True),
    ("snapshot_blob.bin", "snapshot_blob.bin", False),
    ("libEGL.so", "libEGL.so", False),
    ("libGLESv2.so", "libGLESv2.so", False),
    ("libvk_swiftshader.so", "libvk_swiftshader.so", False),
    ("vk_swiftshader_icd.json", "vk_swiftshader_icd.json", False),
    ("libvulkan.so.1", "libvulkan.so.1", False),
    ("libqt5_shim.so", "libqt5_shim.so", False),
    ("libqt6_shim.so", "libqt6_shim.so", False),
    ("xdg-mime", "xdg-mime", False),
    ("xdg-settings", "xdg-settings", False),
]
MANIFEST_DIRS = [  # copied whole when present
    ("MEIPreload", False),
    ("PrivacySandboxAttestationsPreloaded", False),
]


def _copy(src: Path, dst: Path) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)


def stage_payload(repo: Path, out_dir: Path, payload: Path) -> list[str]:
    """Copies browser files and shared data into `payload`. Returns warnings."""
    warnings: list[str] = []
    if payload.exists():
        shutil.rmtree(payload)
    app = payload / "eventide"
    app.mkdir(parents=True)

    for src_name, dst_name, required in MANIFEST:
        src = out_dir / src_name
        if src.exists():
            _copy(src, app / dst_name)
        elif required:
            raise SystemExit(f"Missing required build output: {src}")
        else:
            warnings.append(f"optional file not built: {src_name}")

    locales = out_dir / "locales"
    paks = sorted(locales.glob("*.pak")) if locales.is_dir() else []
    if not paks:
        raise SystemExit(f"No locale packs in {locales}")
    for pak in paks:
        _copy(pak, app / "locales" / pak.name)

    for name, required in MANIFEST_DIRS:
        src = out_dir / name
        if src.is_dir():
            shutil.copytree(src, app / name)
        elif required:
            raise SystemExit(f"Missing required directory: {src}")

    linux = repo / "packaging" / "linux"
    _copy(linux / "eventide-browser", app / "eventide-browser")
    (app / "eventide-browser").chmod(0o755)

    share = payload / "share"
    _copy(linux / f"{APP_ID}.desktop.in", share / "applications" / f"{APP_ID}.desktop.in")
    _copy(linux / f"{APP_ID}.metainfo.xml", share / "metainfo" / f"{APP_ID}.metainfo.xml")
    svg = branding.logo_svg(repo)
    for size in ICON_SIZES:
        branding.render_svg(svg, share / "icons" / "hicolor" / f"{size}x{size}" /
                            "apps" / f"{APP_ID}.png", size)
    _copy(svg, share / "icons" / "hicolor" / "scalable" / "apps" / f"{APP_ID}.svg")
    return warnings


def build_installer(repo: Path, build_dir: Path) -> Path:
    src = repo / "installer" / "linux"
    if not (build_dir / "build.ninja").exists():
        subprocess.run(["meson", "setup", str(build_dir), str(src)], check=True)
    subprocess.run(["ninja", "-C", str(build_dir)], check=True)
    return build_dir / "eventide-installer"


README = """Eventide Browser {version} for Linux x64, by Sololabs

Install:     double-click eventide-installer (or run ./eventide-installer)
Unattended:  ./eventide-installer --unattended [--scope=user|system]
             (system scope must run as root, e.g. with sudo or pkexec)
Uninstall:   run uninstall.sh in the install directory

Chromium inside.
"""


def package(repo: Path, out_dir: Path, dist_root: Path, installer_build: Path,
            version: str, archive: bool = True) -> Path:
    name = f"eventide-browser-{version}-linux-x64"
    dist = dist_root / name
    if dist.exists():
        shutil.rmtree(dist)
    dist.mkdir(parents=True)

    print("  staging payload")
    for w in stage_payload(repo, out_dir, dist / "payload"):
        print(f"    note: {w}")
    print("  building installer")
    shutil.copy2(build_installer(repo, installer_build), dist / "eventide-installer")
    (dist / "README.txt").write_text(README.format(version=version))

    if not archive:
        return dist
    tarball = dist_root / f"{name}.tar.xz"
    print(f"  archiving {tarball.name}")
    subprocess.run(["tar", "-C", str(dist_root), "-I", "xz -T0 -6", "-cf",
                    str(tarball), name], check=True)
    return tarball
