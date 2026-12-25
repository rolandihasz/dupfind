# DupFind

A duplicate **file** and **folder** finder and cleaner for **Windows** and **Debian-based
Linux**, built with **Qt 6 (Widgets)** and **C++**.

It locates files that share the same content — and, as a creative extra, whole folders whose
total sizes match — lets you hand-pick what to remove, and then either sends it to the
**Recycle Bin / Trash** (reversible) or deletes it **permanently**.

Hashing is done with **BLAKE3** (vendored, v1.8.9): extremely fast and collision-resistant,
so "same size + same hash" really means "same content."

---

## Features

- **Two scan modes**
  - **Fast** — groups files by size, hashes only a small *prefix* (default 64 KiB) of each
    size-group, then fully hashes only the surviving candidates. Ideal for multi-terabyte
    trees where most files are unique.
  - **Thorough** — fully hashes every file in scope. Slower, but the most accurate.
- **Scan any folders or whole drives**, including the drive/root directory itself.
- **Result filters** — minimum file size, directory-name exclusions, symlink handling, and
  worker-thread count are all configurable in *Options…*.
- **Folder-level candidates** — a second tab lists folders whose subtree sizes match, so you
  can spot directory trees that are likely duplicates of one another.
- **Interactive `QTableView` results** with per-row checkboxes. Redundant copies are
  pre-selected; the *keeper* is left unchecked. **Check all / Uncheck all /
  Auto-select** buttons make bulk choices easy. **Double-click any row** to open its
  location in your file manager (file rows open their containing folder — DupFind never
  launches a file directly).
- **Keeper strategy** — choose which copy of each group counts as the keeper:
  **Oldest** (default), **Newest**, or **Shortest path**. Changing it re-picks keepers
  and re-applies the default selection instantly.
- **Modern dark/light UI** — a one-click theme switch in the header; dark is the default.
  Rounded corners, accent colours, pill buttons, focus rings and a live
  "♻ Reclaimable …" badge follow current desktop-app trends (Fluent / Material style),
  with proper hover and pressed states.
- **Report export** — *Export report…* writes the full scan results as **CSV**, a styled
  **HTML** page, or plain **TXT** — handy for records, sharing or further analysis.
- **Safe deletion**
  - **Trash** (default, recommended): Windows Recycle Bin or the freedesktop Trash —
    reversible.
  - **Permanent**: a real delete with **no undo** — use with care.

---

## Requirements

- **Qt 6** (the Widgets module; any recent Qt 6.x).
- A **C++20-capable compiler**: MSVC 2019+, GCC 10+, or Clang 10+.
- **qmake** (ships with Qt).
- BLAKE3 is vendored under `third_party/blake3/`, so there are **no dependencies beyond Qt**.

---

## Build with Qt Creator (recommended)

`dupfind.pro` is a standard qmake project file — Qt Creator opens, edits and builds it
natively.

### Windows
1. Install Qt 6 (with Qt Creator) from the official Qt installer.
2. Open **`dupfind.pro`** in Qt Creator.
3. Choose a Kit (e.g. *Desktop Qt 6.x MSVC* or *Desktop Qt 6.x MinGW*).
4. **Build** (Ctrl+B), then **Run** (Ctrl+R).

### Debian-based Linux (Debian, Ubuntu, …)
```bash
sudo apt update
sudo apt install build-essential qt6-base-dev qmake6
# Qt Creator (optional, easiest path):
sudo apt install qtcreator
```
Then open `dupfind.pro` in Qt Creator, or build from the command line (below).

---

## Build from the command line (qmake)

From a shell with Qt's qmake on your `PATH`. On Windows use the *Qt Command Prompt*
(setups the compiler + Qt env). On Debian/Ubuntu the Qt 6 qmake binary is usually
**`qmake6`** (a few distributions name it `qmake` or ship it in `qt6-base-dev-tools`).

```bash
qmake6 dupfind.pro          # Windows: just `qmake dupfind.pro`
make -j"$(nproc)"           # Linux
#  Windows: use `nmake` (MSVC) or `mingw32-make` (MinGW) instead of `make`
./dupfind                   # the binary is TARGET-based: dupfind / dupfind.exe
```

> **C++ standard.** The project sets `CONFIG += c++20` because MSVC's C++23 support is
> uneven across versions. If you build with **GCC or Clang** and want C++23, change that
> line to `CONFIG += c++23` — the code compiles cleanly under either.

---

## Releases & CI

Prebuilt **Windows x64**, **Debian-based Linux** and **Red Hat-family Linux** binaries are
built automatically by GitHub Actions whenever a `v*` tag is pushed, and attached to a
GitHub Release. See [RELEASE.md](RELEASE.md) for the full instructions — or build one
yourself with `scripts/build-release.ps1` (Windows) / `scripts/build-release.sh` (Linux).

---

## Using DupFind

1. **Choose what to scan** — *Options…* → *Add folder…* / *Add drive…*. Add a drive root
   (e.g. `C:\` or `/`) to scan an entire volume.
2. **Pick a mode** — *Fast* for a quick pass, *Thorough* for certainty.
3. **Tune filters** — minimum file size, excluded directory names (defaults already skip
   `.git`, `node_modules`, `__pycache__`, `.cache`, `$RECYCLE.BIN`,
   `System Volume Information`, `lost+found`, `.Trash`, …), whether to follow symlinks, and
   the worker-thread count (`0` = auto).
4. **Start** — watch the *walk* and *hash* progress bars; *Cancel* stops at any time and
   still reports partial statistics.
5. **Review results** — the **Files** tab lists duplicate groups (size, modified date, role,
   path); the **Folders** tab lists same-size folder candidates. Use the checkbox buttons to
   choose, or pick a **Keep** strategy (Oldest / Newest / Shortest path) to decide which copy
   survives automatically. Double-click a row to open its folder.
6. **Export (optional)** — *Export report…* saves the results as CSV, HTML or TXT.
7. **Delete** — pick **Trash** (recommended) or **Permanent**, then **Delete**. A
   confirmation dialog lists exactly what will be removed and how many bytes it will free.

---

## How it works

1. **Walk** the tree in parallel (a shared work-queue + N worker threads), recording each
   file's path, size and mtime.
2. **Group by size** — files of different sizes can never be duplicates, so this prunes
   almost everything cheaply.
3. **Fingerprint** — in *Fast* mode, hash a small prefix of each size-group; only files
   sharing size **and** prefix survive as candidates.
4. **Confirm** — fully hash the candidates with BLAKE3 and group by digest. *Thorough* mode
   fully hashes every file instead.
5. **Folder pass** — aggregate subtree sizes bottom-up and group folders by total size
   (candidate level; contents are not compared).
6. **Keeper selection** — within each duplicate group one copy is the *keeper* (left
   unchecked); the rest are pre-selected for deletion. The strategy is configurable:
   **Oldest** (by mtime, default), **Newest**, or **Shortest path** — ties always break by
   shortest path, then lexicographically, so results are deterministic.

---

## Notes & caveats

- **Memory at terabyte scale.** While computing duplicates, DupFind keeps the *metadata*
  (path / size / mtime) of every file it has seen in RAM. The file **count** drives memory,
  not the total bytes — a tree with tens of millions of files can use several GB. The
  **Minimum file size** filter is the main lever: excluding tiny files (which usually
  dominate the count) dramatically cuts both memory and scan time. For truly enormous trees,
  scan sub-folders in separate runs.
- **Hard links are not special-cased.** Each hard link is treated as a distinct file, so a
  hard-link set appears as a duplicate group. Deleting the extra links lowers the link count
  but frees no space until the *last* link is removed.
- **Symlinks are skipped by default** to avoid cycles and double-counting. If you enable
  *Follow symlinks*, a canonical-path guard prevents infinite loops.
- **Read-only files on Windows** will fail to delete (the Recycle Bin / `DeleteFile` refuses
  them). Clear the read-only attribute first if you need those removed; the tool reports the
  failures rather than forcing them.
- **Recycle Bin is per-drive.** On Windows, trashed items are batched per drive root, so a
  selection spanning several drives is removed in several passes.
- **Folder results are candidates, not confirmed duplicates.** Two folders with the same
  total size are *likely* related, but their contents are **not** compared. Verify before
  deleting.
- **Permanent delete is irreversible.** Prefer **Trash** unless you are certain.
- **SIMD.** BLAKE3 is compiled in its *portable* configuration (`BLAKE3_NO_SSE2`,
  `BLAKE3_NO_SSE41`, `BLAKE3_NO_AVX2`, `BLAKE3_NO_AVX512`, `BLAKE3_USE_NEON=0`) so the
  project builds cleanly with MSVC, MinGW-w64, GCC and Clang on both platforms. At terabyte
  scale hashing is usually I/O-bound anyway, so this is the right trade-off. If you want the
  SIMD speed-ups, add `blake3_sse2.c` / `blake3_sse41.c` / `blake3_avx2.c` /
  `blake3_avx512.c` / `blake3_neon.c` to `SOURCES` and drop the matching `BLAKE3_NO_*`
  defines in `dupfind.pro`.
- **Linux GUI** needs a display server (X11/Wayland) to run; it builds fine headlessly.

---

## Third-party code

`third_party/blake3/` contains the BLAKE3 reference implementation (v1.8.9), released under
**CC0-1.3** (public domain). The rest of the project is original code.