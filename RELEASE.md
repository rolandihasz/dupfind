# Cutting a release

DupFind ships prebuilt binaries for **Windows x64**, **Debian-based Linux x64** and
**Red Hat-family Linux x64**. Releases are built automatically by GitHub Actions
([`.github/workflows/release.yml`](.github/workflows/release.yml)).

## Automatic (recommended)

1. Make sure `main` is green.
2. Tag and push:

   ```bash
   git tag -a v1.0.0 -m "DupFind v1.0.0"
   git push origin v1.0.0
   ```

3. The **Release** workflow builds all three targets and attaches the archives to a
   GitHub Release named after the tag:

   | Asset | Contents |
   |---|---|
   | `dupfind-vX.Y.Z-windows-x64.zip` | portable — extract and run `dupfind.exe`; Qt runtime + MSVC runtime bundled (`windeployqt`) |
   | `dupfind-vX.Y.Z-linux-debian-x64.tar.gz` | built on Ubuntu with the distro's Qt 6; needs `qt6-base` at runtime |
   | `dupfind-vX.Y.Z-linux-redhat-x64.tar.gz` | built in Fedora with `qt6-qtbase-devel`; needs `qt6-qtbase` at runtime |

   You can also trigger the workflow manually (**Actions** tab → *Release* → *Run
   workflow*) on any branch to test a build without tagging; the archives are then
   downloadable from the run page as artifacts.

   > The Windows job installs Qt with [aqtinstall](https://aqtinstall.readthedocs.io).
   > If Qt ever removes the pinned version from its download mirror, bump `QT_VERSION`
   > at the top of `release.yml`.

## Building a release yourself

### Windows x64

From a **Qt Command Prompt** (so `qmake`, `nmake` and `windeployqt` are on PATH), or
after pointing `$env:QT_BIN` at your Qt `bin` directory:

```powershell
.\scripts\build-release.ps1
```

produces `dist\dupfind-<version>-windows-x64.zip`.

### Linux — Debian / Ubuntu

```bash
sudo apt install build-essential qt6-base-dev
./scripts/build-release.sh
```

### Linux — Fedora / Red Hat family

```bash
sudo dnf install gcc gcc-c++ make qt6-qtbase-devel
./scripts/build-release.sh
```

Both scripts do an out-of-source build (`build-win/`, `build-linux/`), name the
package after the latest git tag (or `dev` if there is no tag yet), and write the
archive into `dist/`.

> **Note on RHEL / Rocky / Alma 9:** their AppStream repositories only carry Qt 5,
> so a Qt 6 build needs Fedora or another recent Red Hat-family distro. If you have
> installed Qt 6 to a custom location (e.g. the official installer), put its `bin`
> directory on `PATH` before running the script — it looks for `qmake6`,
> `qmake-qt6` or `qmake` in that order.

## What the Linux binaries need at runtime

The Linux archives link against the system Qt 6 — the target machine needs the Qt 6
runtime installed (`qt6-base` on Debian/Ubuntu, `qt6-qtbase` on Fedora/RHEL-family).
A fully self-contained bundle (AppImage) is not produced; that can be added later if
there is demand.