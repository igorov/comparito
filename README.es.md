# Comparito

[English](README.md) · **Español**

Aplicación de escritorio nativa para comparar y fusionar archivos, carpetas, archivos comprimidos e imágenes — escrita en **C++20** con soporte dual **Qt 5.15 / Qt 6** Widgets (integración nativa en **KDE Plasma 5 y 6 / Breeze**, **AppImage** universal para Linux y versión **Windows x64** portable).

- **Página oficial y descargas:** https://igorov.github.io/comparito/es/
- **Última versión (`.deb`, `AppImage`, Windows `.exe`):** [GitHub Releases](https://github.com/igorov/comparito/releases/latest)
- **Autor:** [Igorov](https://github.com/igorov)

![Demo animada de Comparito](docs/assets/comparito-demo.gif)

## ¿Qué hace diferente a Comparito?

**Comparito** combina la **velocidad nativa en C++** y las funciones prácticas de herramientas comerciales (*Beyond Compare*, *Araxis Merge*) con la **interfaz limpia e intuitiva** de *Meld*, sin la complejidad visual de *KDiff3*, sin Electron ni lentitud de Python, y **100 % libre (AGPL-3.0)**.

## Características principales (v0.2.0)

### Diff, edición y fusión
- **Edición bidireccional y fusión granular:** edita ambos paneles directamente, transfiere **líneas individuales diferentes** o **bloques (*hunks*) completos** (`→` / `←` en el margen, `Alt+Right` / `Alt+Left`, `Alt+Shift+Right` / `Alt+Shift+Left`), `Undo` / `Redo` unificado y guardado atómico (`QSaveFile`).
- **Editor 3-Way Merge e integración con Git:** resolución de conflictos `Local / Base / Remote` (`Ctrl+M`, `F8`/`Shift+F8`, `Alt+1`/`Alt+2`/`Alt+3`) compatible con `git difftool` y `git mergetool` (`--merge`, `-o`).
- **Motor Myers intra-línea:** vistas lado a lado y unificada, ignorar espacios, **resaltado de sintaxis** (C/C++, Python, JS/TS, JSON, XML/HTML, YAML/INI, Bash, SQL, Rust/Go, CMake) y **minimapa vertical** clicable.
- **Búsqueda en código e Ir a línea:** `Ctrl+F` (`F3`/`Shift+F3`) con mayúsculas y regex, más `Ctrl+G`.
- **Bloc de notas / Portapapeles (`Ctrl+N`, `--scratchpad`):** pega y compara texto, logs o JSON al instante sin crear archivos temporales.

### Formatos inteligentes, imágenes y binarios
- **Normalización estructural:** formatea y compara **JSON** (claves ordenadas), **XML** (canónico y atributos ordenados) y **CSV/TSV** (tabla alineada).
- **Comparación visual de imágenes:** vista lado a lado con zoom/paneo sincronizados, **cortina deslizable**, **mezcla alfa** y **mapa de píxeles diferentes** con tolerancia.
- **Inspección binaria:** sumas **SHA-256**, desplazamiento del primer byte distinto y volcado hexadecimal + ASCII.

### Carpetas, comprimidos, sincronización y reportes
- **Doble árbol sincronizado:** escaneo recursivo asíncrono (*Byte a byte* o *Tamaño + fecha*), filtros por estado, exclusiones glob y **soporte `.gitignore`**.
- **Comparación de `.zip`, `.tar`, `.tar.gz` y `.tgz`:** comparación transparente contra carpetas u otros comprimidos (lector C++20 autocontenido con protección *Zip-Slip*).
- **Sincronización de carpetas con vista previa:** modos *Espejo*, *Actualizar* y *Bidireccional* mostrando exactamente qué se copiará o borrará antes de ejecutar.
- **Arrastrar y soltar + historial:** suelta archivos/carpetas desde Dolphin/Explorador y reabre pares desde `Archivo → Comparaciones recientes`.
- **Reportes HTML y parches (`Ctrl+E`):** reportes HTML5 autocontenidos (claro/oscuro) para archivos y carpetas, o parches `.patch`.
- **Menú contextual para KDE Dolphin:** *«Seleccionar como lado izquierdo»*, *«Comparar con lado izquierdo»* y *«Comparar seleccionados»*.
- **Qt 5 / Qt 6 y bilingüe:** compila de forma nativa en **Qt 5.15** (Debian 12 / Plasma 5) y **Qt 6** (Plasma 6, Fedora, Arch, Ubuntu 24.04). Interfaz **English / Español** automática.

## Instalación rápida

### Debian / Ubuntu (`.deb`)

```bash
curl -LO https://github.com/igorov/comparito/releases/latest/download/comparito-latest-amd64.deb
curl -LO https://github.com/igorov/comparito/releases/latest/download/SHA256SUMS.txt
sha256sum --ignore-missing -c SHA256SUMS.txt
sudo apt install ./comparito-latest-amd64.deb
```

### Linux Universal (`AppImage`)

```bash
curl -LO https://github.com/igorov/comparito/releases/latest/download/Comparito-latest-x86_64.AppImage
chmod +x Comparito-latest-x86_64.AppImage
./Comparito-latest-x86_64.AppImage
```

### Windows 10 / 11 (`x64` portable `.exe`)

Descarga `Comparito-latest-win64-portable.zip` desde [GitHub Releases](https://github.com/igorov/comparito/releases/latest), descomprímelo y ejecuta `comparito.exe` (**sin permisos de administrador**).

## Configuración con Git (`difftool` y `mergetool`)

```bash
git config --global diff.tool comparito
git config --global difftool.comparito.cmd 'comparito "$LOCAL" "$REMOTE"'
git config --global difftool.prompt false

git config --global merge.tool comparito
git config --global mergetool.comparito.cmd 'comparito --merge "$LOCAL" "$BASE" "$REMOTE" -o "$MERGED"'
git config --global mergetool.comparito.trustExitCode true
```

## Compilar desde código fuente (Qt 5 o Qt 6)

```bash
# Debian / Ubuntu (Qt 5)
sudo apt update
sudo apt install -y build-essential cmake ninja-build qtbase5-dev qttools5-dev-tools git

# O en Ubuntu 24.04+ / Debian 13+ (Qt 6)
# sudo apt install -y build-essential cmake ninja-build qt6-base-dev qt6-tools-dev-tools git

cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
sudo cmake --install build
```

Puedes forzar la versión de Qt con `-DCOMPARITO_QT_MAJOR=5` o `-DCOMPARITO_QT_MAJOR=6`.

## Licencia

Distribuido bajo la licencia **GNU Affero General Public License v3.0 (AGPL-3.0)**. Consulta [LICENSE](LICENSE).
