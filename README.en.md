# Comparito

[Español](README.md) · **English**

Native desktop application for comparing files and folders side by side, built with **C++20** and **Qt 5.15 Widgets** (with clean **KDE Plasma 5 / Breeze** integration on Linux, universal **AppImage**, and portable **Windows x64** builds).

- **Website & downloads:** https://igorov.github.io/comparito/
- **Latest release (`.deb`, `AppImage`, Windows `.exe`):** [GitHub Releases](https://github.com/igorov/comparito/releases/latest)
- **Author:** [Igorov](https://github.com/igorov)

![Animated demo of Comparito](docs/assets/comparito-demo.gif)

## Features

- **Synchronized dual-tree folder comparison** (master-detail layout with synchronized scrolling, expansion, and selection, plus one-click *Left ↔ Right* file copy with confirmation).
- **Myers line-by-line diff engine** with intra-line character highlighting, side-by-side and unified views, *ignore whitespace* toggle, and hunk navigation (`F7` / `Shift+F7`).
- **Asynchronous recursive scanning** (`Byte-by-byte` or `Size + mtime`) with cancel button, status counters, instant filter (`Ctrl+F`), and glob ignore patterns (`.git, build, node_modules`).
- **Binary file inspection** using **SHA-256** checksums, first differing byte offset, and side-by-side hexadecimal/ASCII dump.
- **Native packaging & cross-platform releases:** Debian/Ubuntu (`.deb`), universal Linux (`AppImage`), and portable Windows 10/11 (`x64` `.zip`, **no admin rights required**).

## Quick Install

### Debian / Ubuntu (`.deb`)

```bash
curl -LO https://github.com/igorov/comparito/releases/download/v0.1.2/comparito_0.1.1-1_amd64.deb
curl -LO https://github.com/igorov/comparito/releases/download/v0.1.2/SHA256SUMS.txt
sha256sum --ignore-missing -c SHA256SUMS.txt
sudo apt install ./comparito_0.1.1-1_amd64.deb
```

### Universal Linux (`AppImage`)

```bash
curl -LO https://github.com/igorov/comparito/releases/download/v0.1.2/Comparito-v0.1.2-x86_64.AppImage
chmod +x Comparito-v0.1.2-x86_64.AppImage
./Comparito-v0.1.2-x86_64.AppImage
```

### Windows 10 / 11 (`x64` Portable `.exe`)

Download `Comparito-v0.1.2-win64-portable.zip` from [GitHub Releases](https://github.com/igorov/comparito/releases/tag/v0.1.2), extract anywhere, and run `comparito.exe` (no administrator permissions required).

## Build from Source (Linux)

```bash
sudo apt update
sudo apt install -y build-essential cmake ninja-build qtbase5-dev qttools5-dev-tools git
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
sudo cmake --install build
```

## Usage

```bash
comparito                         # Open GUI
comparito dir_left/ dir_right/    # Compare two folders recursively
comparito file_a.txt file_b.txt   # Compare two files side by side
comparito --help
man comparito
```

## License

Licensed under the **GNU Affero General Public License v3.0 (AGPL-3.0)**. See [LICENSE](LICENSE).
