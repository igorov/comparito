# Comparito

Aplicación de escritorio nativa para comparar archivos y carpetas, desarrollada en **C++20** y **Qt 5.15 Widgets** con integración para **KDE Plasma 5** (tema Breeze, iconos del sistema y soporte X11).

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
sudo apt install -y build-essential cmake ninja-build qtbase5-dev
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

Actualmente `CMakeLists.txt` no define reglas de `cmake --install`. Para instalar el ejecutable y el lanzador de escritorio localmente:

1. **Copiar el binario (opcional):**

   ```bash
   mkdir -p ~/.local/bin
   cp build/comparito ~/.local/bin/
   ```

2. **Registrar el archivo `.desktop` en el menú de aplicaciones:**

   ```bash
   mkdir -p ~/.local/share/applications
   cp resources/comparito.desktop ~/.local/share/applications/
   ```

   Edita `~/.local/share/applications/comparito.desktop` y ajusta la línea `Exec=` si clonaste el proyecto en otra ruta o si copiaste el binario a `~/.local/bin/`:

   ```ini
   Exec=/ruta/a/comparito %F
   ```

3. **Actualizar la caché de aplicaciones de escritorio (si hace falta):**

   ```bash
   update-desktop-database ~/.local/share/applications
   ```

## Estructura del proyecto

```text
.
├── CMakeLists.txt
├── resources/
│   └── comparito.desktop     # Entrada de escritorio para KDE Plasma / XDG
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
