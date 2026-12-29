# Comparito

**English** · [Español](README.es.md)

Native desktop application for comparing and merging files, folders, archives, and images — written in **C++20** with dual **Qt 5.15 / Qt 6** Widgets support (native integration on **KDE Plasma 5 & 6 / Breeze**, universal Linux **AppImage**, and portable **Windows x64** builds).

- **Website & downloads:** https://igorov.github.io/comparito/
- **Latest release (`.deb`, `AppImage`, Windows `.exe`):** [GitHub Releases](https://github.com/igorov/comparito/releases/latest)
- **Author:** [Igorov](https://github.com/igorov)

![Animated demo of Comparito](docs/assets/comparito-demo.gif)

## What makes Comparito different?

**Comparito** combines the **native C++ speed** and practical extras of commercial tools (*Beyond Compare*, *Araxis Merge*) with the **clean, approachable UI** of *Meld* — without *KDiff3*'s intimidating interface, without Electron/Python slowdowns, and **100% free & open source (AGPL-3.0)**.

## Key Features (v0.2.0)

### Diff, Editing & Merging
- **Interactive two-way editing & granular merge:** edit both Left and Right panes directly, transfer **individual differing lines** or entire **hunks** (`→` / `←` clickable gutter arrows, `Alt+Right` / `Alt+Left`, `Alt+Shift+Right` / `Alt+Shift+Left`), unified two-side `Undo` / `Redo`, and atomic saves (`QSaveFile`).
- **3-Way Merge editor & Git integration:** dedicated `Local / Base / Remote` conflict resolver (`Ctrl+M`, `F8`/`Shift+F8`, `Alt+1`/`Alt+2`/`Alt+3`) with `git difftool` and `git mergetool` exit-code support (`--merge`, `-o`).
- **Myers intra-line diff engine:** side-by-side and unified views with character-level highlighting, whitespace ignoring, **multi-language syntax highlighting** (C/C++, Python, JS/TS, JSON, XML/HTML, YAML/INI, Bash, SQL, Rust/Go, CMake), and a clickable **vertical overview minimap**.
- **In-file search & Go to line:** `Ctrl+F` (`F3`/`Shift+F3`) with case-sensitive and regex toggles, plus `Ctrl+G` jump to real line number.
- **Scratchpad / Clipboard diff (`Ctrl+N`, `--scratchpad`):** paste and compare code, logs, or JSON snippets immediately without creating temporary files.

### Smart Formats, Images & Binary Files
- **Structural normalization:** canonicalize and compare **JSON** (sorted keys), **XML** (canonical indentation and sorted attributes), and **CSV/TSV** (aligned column tables) to eliminate formatting noise.
- **Visual image comparison:** side-by-side synchronized zoom/pan, **swipe curtain**, **alpha blend**, and **pixel diff map** with adjustable tolerance (`.png`, `.jpg`, `.webp`, `.bmp`, `.gif`, `.ico`).
- **Binary inspection:** **SHA-256** checksums, first differing byte offset, and side-by-side hexadecimal + ASCII dump.

### Folders, Archives, Sync & Reports
- **Synchronized dual-tree folder comparison:** master-detail layout with async recursive scanning (*Byte-by-byte* or *Size + date*), status filters, glob ignores, and **`.gitignore` support**.
- **Transparent archive comparison:** compare `.zip`, `.tar`, `.tar.gz`, and `.tgz` archives directly against each other or against regular folders (self-contained C++20 DEFLATE/ZIP/GZIP/TAR reader with *Zip-Slip* protection).
- **Folder synchronization with preview:** *Mirror Left ↔ Right*, *Update*, and *Two-way keep newest* with a full action table before copying or deleting a single file.
- **Drag & drop + history:** drop files or folders from Dolphin/Explorer and reopen recent pairs from `File → Recent Comparisons`.
- **Self-contained HTML audit reports & patches (`Ctrl+E`):** export dark/light-aware HTML5 reports for both files and folders, or standard unified `.patch` files.
- **KDE Dolphin service menu:** right-click *"Select as Left Side"*, *"Compare with Left Side"*, or *"Compare Selected (2 items)"*.
- **Dual Qt 5 / Qt 6 & bilingual UI:** compiles cleanly on both **Qt 5.15** (Debian 12 / Plasma 5) and **Qt 6** (Plasma 6, Fedora, Arch, Ubuntu 24.04). Full **English / Español** UI with automatic OS detection.

## Quick Install

### Debian / Ubuntu (`.deb`)

```bash
curl -LO https://github.com/igorov/comparito/releases/latest/download/comparito-latest-amd64.deb
curl -LO https://github.com/igorov/comparito/releases/latest/download/SHA256SUMS.txt
sha256sum --ignore-missing -c SHA256SUMS.txt
sudo apt install ./comparito-latest-amd64.deb
```

### Universal Linux (`AppImage`)

```bash
curl -LO https://github.com/igorov/comparito/releases/latest/download/Comparito-latest-x86_64.AppImage
chmod +x Comparito-latest-x86_64.AppImage
./Comparito-latest-x86_64.AppImage
```

### Windows 10 / 11 (`x64` Portable `.exe`)

Download `Comparito-latest-win64-portable.zip` from [GitHub Releases](https://github.com/igorov/comparito/releases/latest), extract anywhere, and run `comparito.exe` (**no administrator permissions required**).

## Git Difftool & Mergetool Setup

```bash
git config --global diff.tool comparito
git config --global difftool.comparito.cmd 'comparito "$LOCAL" "$REMOTE"'
git config --global difftool.prompt false

git config --global merge.tool comparito
git config --global mergetool.comparito.cmd 'comparito --merge "$LOCAL" "$BASE" "$REMOTE" -o "$MERGED"'
git config --global mergetool.comparito.trustExitCode true
```

## Build from Source (Qt 5 or Qt 6)

No extra dependencies beyond **Qt Base** and **Qt Tools** (`lrelease`).

```bash
# Debian / Ubuntu (Qt 5)
sudo apt update
sudo apt install -y build-essential cmake ninja-build qtbase5-dev qttools5-dev-tools git

# Or on Ubuntu 24.04+ / Debian 13+ (Qt 6)
# sudo apt install -y build-essential cmake ninja-build qt6-base-dev qt6-tools-dev-tools git

cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
sudo cmake --install build
```

You can explicitly force a Qt major version with `-DCOMPARITO_QT_MAJOR=5` or `-DCOMPARITO_QT_MAJOR=6`.

### User-local install (`~/.local`, no `sudo`)

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build
cmake --install build
update-desktop-database ~/.local/share/applications || true
```

### Build a local `.deb` package

```bash
sudo apt install -y debhelper devscripts lintian
dpkg-buildpackage -us -uc -b
lintian -iI --pedantic ../comparito_*.changes
sudo apt install ../comparito_*_$(dpkg --print-architecture).deb
```

## Usage

```bash
comparito                                        # Open GUI
comparito dir_left/ dir_right/                   # Compare folders (or .zip/.tar.gz archives)
comparito file_a.txt file_b.txt                  # Compare files or images side by side
comparito --scratchpad                           # Open blank / clipboard comparison
comparito --merge local base remote -o merged    # 3-way merge (exit 0 if saved, 1 otherwise)
comparito --help
man comparito
```

## Project Structure

```text
.
├── CMakeLists.txt
├── debian/                   # Debian packaging metadata (.deb)
├── docs/                     # GitHub Pages product website (EN / ES)
├── resources/                # Icon, .desktop, Dolphin service menu, AppStream, man(1)
├── src/
│   ├── main.cpp              # Entry point & CLI parser
│   ├── core/                 # comparito_core (Myers diff, 3-way, sync, archives, HTML, .gitignore)
│   ├── models/               # Qt item & filter proxy models
│   └── ui/                   # Qt 5/6 Widgets UI (editor, syntax, minimap, image diff, merge)
├── tests/
│   └── test_comparito_core.cpp
└── translations/
    └── comparito_es.ts       # Spanish UI translation
```

## License

Licensed under the **GNU Affero General Public License v3.0 (AGPL-3.0)**. See [LICENSE](LICENSE).
