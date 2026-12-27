# Comparito

**Español** · [English](README.en.md)

Aplicación de escritorio nativa para comparar archivos y carpetas, desarrollada en **C++20** y **Qt 5.15 Widgets** con integración para **KDE Plasma 5** (tema Breeze, iconos del sistema y soporte X11).

- **Página oficial y descarga rápida (`.deb`):** https://igorov.github.io/comparito/es/
- **Última versión publicada:** [GitHub Releases](https://github.com/igorov/comparito/releases)

![Demo animada de Comparito](docs/assets/comparito-demo.gif)

## Requisitos

Entorno objetivo: **Debian 12 (bookworm)** con **KDE Plasma 5.27 / Qt 5.15**.

Dependencias de compilación:

- Compilador con soporte **C++20** (`g++` 12+)
- **CMake** >= 3.20
- **Ninja**
- **Qt 5.15** (`Core`, `Gui`, `Widgets`, `Concurrent`, `Test`)

Instalación de dependencias en Debian / Ubuntu:

```bash
sudo apt update
sudo apt install -y build-essential cmake ninja-build qtbase5-dev qttools5-dev-tools
```

## Compilar

Desde la raíz del repositorio:

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

*(Si prefieres compilar sin pruebas, añade `-DBUILD_TESTING=OFF` al configurar CMake.)*

## Probar

Ejecuta la suite de pruebas unitarias de `comparito_core` con CTest:

```bash
ctest --test-dir build --output-on-failure
```

También puedes ejecutar el binario de pruebas directamente:

```bash
./build/comparito_tests
```

## Ejecutar

Abrir la aplicación sin argumentos:

```bash
./build/comparito
```

Abrir directamente una comparación de carpetas o archivos desde la terminal:

```bash
./build/comparito <ruta-izquierda> <ruta-derecha>
```

Si ambas rutas son carpetas se abre la vista de comparación de carpetas; en caso contrario se abre la comparación de archivos.

Opciones disponibles:

```bash
./build/comparito --help
./build/comparito --version
```

## Instalar e integrar en KDE Plasma 5

### Instalación en el sistema (`/usr/local` o `/usr`)

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
sudo cmake --install build
```

### Instalación local en el perfil del usuario (`~/.local`, sin `sudo`)

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build
cmake --install build
update-desktop-database ~/.local/share/applications || true
```

Esto instala automáticamente:
- Binario `comparito` en `bin/`
- Lanzador `comparito.desktop` en `share/applications/`
- Icono escalable `comparito.svg` en `share/icons/hicolor/scalable/apps/`
- Metadatos AppStream `io.github.igorov.comparito.metainfo.xml` en `share/metainfo/`
- Página de manual `comparito(1)` en `share/man/man1/`

## Construir paquete `.deb` (Debian / Ubuntu)

El repositorio incluye el directorio `debian/` listo para generar un paquete `.deb` nativo de tu distribución:

```bash
sudo apt install -y debhelper devscripts lintian
dpkg-buildpackage -us -uc -b
```

El archivo `.deb` resultante se genera en el directorio superior (`../comparito_0.1.1-1_amd64.deb`) y puede instalarse con:

```bash
sudo apt install ../comparito_0.1.1-1_amd64.deb
```

Para auditar el paquete con las reglas oficiales de calidad de Debian:

```bash
lintian -iI --pedantic ../comparito_*.changes
```

## Estructura del proyecto

```text
.
├── CHANGELOG.md
├── CMakeLists.txt
├── debian/                   # Metadatos de empaquetado oficial Debian (.deb)
├── resources/
│   ├── comparito.1           # Página de manual man(1)
│   ├── comparito.desktop     # Entrada de escritorio FreeDesktop / KDE Plasma
│   ├── comparito.qrc         # Recurso Qt con el icono integrado
│   ├── comparito.svg         # Icono vectorial escalable de la aplicación
│   └── io.github.igorov.comparito.metainfo.xml
├── src/
│   ├── main.cpp              # Punto de entrada y CLI (QCommandLineParser)
│   ├── core/                 # Motor de diff y comparación de carpetas (comparito_core)
│   ├── models/               # Modelos Qt para el árbol de carpetas y filtros
│   └── ui/                   # Vistas de comparación y ventana principal (Qt5::Widgets)
└── tests/
    └── test_comparito_core.cpp
```

## Licencia

Distribuido bajo la licencia **GNU Affero General Public License v3.0 (AGPL-3.0)**. Consulta el archivo [LICENSE](LICENSE) para más detalles.
