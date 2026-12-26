# Especificación del Entorno para el Agente de Desarrollo — Comparito

Este documento describe el sistema operativo, el entorno de escritorio, las librerías gráficas y las herramientas de desarrollo disponibles en la máquina destino para el desarrollo de **Comparito** (aplicación de escritorio para comparación de archivos y carpetas).

## 1. Sistema Operativo y Hardware

| Propiedad | Valor |
| --- | --- |
| **Distribución** | Debian GNU/Linux 12 (*bookworm*) |
| **ID / Codename** | `debian` / `bookworm` |
| **Arquitectura** | `x86_64` |
| **Kernel** | `6.12.95+deb12-amd64` |

## 2. Entorno de Escritorio y Sesión Gráfica

| Propiedad | Valor |
| --- | --- |
| **Entorno de escritorio** | KDE Plasma `5.27.5` (`plasma-desktop 4:5.27.5-2`, `plasma-workspace 4:5.27.5-2+deb12u2`) |
| **Tema nativo** | Breeze (`4:5.27.5-2`) |
| **Servidor gráfico / Sesión** | `X11` (`XDG_SESSION_TYPE=x11`) |
| **Variables de sesión** | `DESKTOP_SESSION=plasma`, `XDG_CURRENT_DESKTOP=KDE`, `KDE_SESSION_VERSION=5` |

## 3. Frameworks Gráficos (Qt / KDE)

| Componente | Estado / Versión |
| --- | --- |
| **Qt 5** | Instalado en runtime — `5.15.8` (`libqt5widgets5: 5.15.8+dfsg-11+deb12u3`) |
| **KDE Frameworks 5** | Instalado en runtime — `5.103.0` |
| **Qt 6 / KF6** | **No instalado** (`kf6-config`, `qtpaths6`, `qmake6` no disponibles) |
| **Paquetes `-dev` (Qt5/KF5/GTK3)** | **No instalados** (p. ej. `qtbase5-dev` no está instalado; `qmake` en `/usr/lib/qt5/bin/qmake` no existe) |

## 4. Herramientas de Desarrollo Disponibles

| Herramienta / Lenguaje | Versión / Estado |
| --- | --- |
| **Python** | `3.11.2` (`/usr/bin/python3`) |
| **PyQt5** | Instalado — `5.15.9` (`python3-pyqt5: 5.15.9+dfsg-1`, `python3-pyqt5.sip: 12.11.1-1`) |
| **PyQt6 / PySide6** | **No instalados** |
| **C / C++** | `gcc`, `g++ 12.2.0`, `clang` |
| **Build tools** | `cmake 3.25.1`, `ninja` |
| **Rust** | `rustc` / `cargo 1.94.1` (`~/.cargo/bin/`) |
| **Node.js / npm** | `node v24.18.0`, `npm` (vía `nvm`) |
| **Git** | Instalado (`/usr/bin/git`) |

## 5. Directrices para el Agente de Desarrollo

1. **Compatibilidad estricta con el entorno actual:**
   - La aplicación debe apuntar a **Debian 12 (bookworm)** con **KDE Plasma 5.27.5 (Qt 5.15 / KF5 5.103)** sobre **X11**.
   - **No** asumir la existencia de Qt 6, KF6, PyQt6, PySide6 ni Wayland como entorno por defecto.

2. **Stack seleccionado:**
   - **C++20 + Qt 5.15 Widgets (`CMake` + `Ninja`)**: integración nativa completa con KDE Plasma 5.27 (tema Breeze, fuentes, iconos `QIcon::fromTheme(...)` y diálogos nativos de archivos/carpetas).
   - Requiere el paquete de desarrollo `qtbase5-dev` (`sudo apt install -y qtbase5-dev`) para compilar contra Qt `5.15.8`.
   - Separación modular entre `comparito_core` (motor de comparación de carpetas y diff Myers) y la capa de interfaz `Qt5::Widgets`.

3. **Integración con el escritorio KDE Plasma 5:**
   - Respetar el tema del sistema (**Breeze**) y los iconos estándar de FreeDesktop/Breeze (`QIcon.fromTheme(...)`).
   - Proveer un archivo `.desktop` válido para su instalación local en `~/.local/share/applications/` si el usuario desea lanzarla desde el menú de aplicaciones de Plasma.
   - Garantizar correcto funcionamiento en sesión **X11** y evitar dependencias exclusivas de APIs de Qt 6.

4. **Directorio del proyecto:**
   - Raíz del workspace: `/home/igorov/projects/genai/comparito`
