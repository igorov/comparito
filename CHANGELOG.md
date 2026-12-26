# Changelog

Todos los cambios relevantes de **Comparito** se documentan en este archivo.

El formato está basado en [Keep a Changelog](https://keepachangelog.com/es-ES/1.1.0/)
y el proyecto sigue [Versionado Semántico](https://semver.org/lang/es/).

## [0.1.0] - 2026-12-26

### Añadido
- Motor de diferencias línea a línea basado en el algoritmo de **Myers** con resaltado intra-línea (`comparito_core`).
- Comparación recursiva asíncrona de carpetas en segundo plano con filtrado por estado y búsqueda rápida.
- Verificación de archivos binarios mediante sumas criptográficas **SHA-256**.
- Interfaz gráfica nativa en **C++20 + Qt 5.15 Widgets** integrada con **KDE Plasma 5 / Breeze**.
- Interfaz de línea de comandos (`comparito [izquierda] [derecha]`, `--help`, `--version`) y página de manual `comparito(1)`.
- Icono vectorial propio (`comparito.svg`), lanzador FreeDesktop (`comparito.desktop`) y manifiesto AppStream (`io.github.igorov.comparito.metainfo.xml`).
- Reglas de instalación estándar CMake (`GNUInstallDirs`) y estructura de empaquetado oficial Debian (`debian/`).
