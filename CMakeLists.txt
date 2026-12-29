cmake_minimum_required(VERSION 3.20)
project(comparito VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Dual Qt support: prefers Qt 6 when available, otherwise Qt 5.15 (Debian 12 / Plasma 5).
# Force a specific major with -DCOMPARITO_QT_MAJOR=5 or -DCOMPARITO_QT_MAJOR=6.
set(COMPARITO_QT_MAJOR "" CACHE STRING "Force Qt major version (5 or 6); empty = auto-detect")
if(COMPARITO_QT_MAJOR STREQUAL "5")
    set(QT_VERSION_MAJOR 5)
elseif(COMPARITO_QT_MAJOR STREQUAL "6")
    set(QT_VERSION_MAJOR 6)
else()
    find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core)
endif()

if(QT_VERSION_MAJOR EQUAL 5)
    find_package(Qt5 5.15 REQUIRED COMPONENTS Core Gui Widgets Concurrent Test)
else()
    find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Concurrent Test)
endif()
message(STATUS "Comparito: building against Qt ${QT_VERSION_MAJOR}")

find_program(QT_LRELEASE_EXECUTABLE
    NAMES lrelease-qt${QT_VERSION_MAJOR} lrelease
    HINTS
        /usr/lib/qt${QT_VERSION_MAJOR}/bin
        "/usr/lib/qt${QT_VERSION_MAJOR}/libexec"
        "${Qt${QT_VERSION_MAJOR}_DIR}/../../../bin"
        "${Qt${QT_VERSION_MAJOR}_DIR}/../../../libexec"
)
if(NOT QT_LRELEASE_EXECUTABLE)
    message(FATAL_ERROR "Could not find Qt lrelease executable (install qttools5-dev-tools or qt6-tools-dev-tools).")
endif()

set(COMPARITO_ES_TS "${CMAKE_CURRENT_SOURCE_DIR}/translations/comparito_es.ts")
set(COMPARITO_ES_QM "${CMAKE_CURRENT_BINARY_DIR}/comparito_es.qm")
add_custom_command(
    OUTPUT "${COMPARITO_ES_QM}"
    COMMAND "${QT_LRELEASE_EXECUTABLE}" -silent "${COMPARITO_ES_TS}" -qm "${COMPARITO_ES_QM}"
    DEPENDS "${COMPARITO_ES_TS}"
    VERBATIM
)

set(COMPARITO_I18N_QRC "${CMAKE_CURRENT_BINARY_DIR}/comparito_i18n.qrc")
file(WRITE "${COMPARITO_I18N_QRC}"
"<RCC>\n"
"    <qresource prefix=\"/i18n\">\n"
"        <file alias=\"comparito_es.qm\">${COMPARITO_ES_QM}</file>\n"
"    </qresource>\n"
"</RCC>\n"
)

add_custom_target(comparito_translations DEPENDS "${COMPARITO_ES_QM}")

add_library(comparito_core STATIC
    src/core/DiffTypes.h
    src/core/DiffEngine.h
    src/core/DiffEngine.cpp
    src/core/FolderEntry.h
    src/core/FolderComparator.h
    src/core/FolderComparator.cpp
    src/core/StructuralFormatter.h
    src/core/StructuralFormatter.cpp
    src/core/GitIgnoreMatcher.h
    src/core/GitIgnoreMatcher.cpp
    src/core/ArchiveSupport.h
    src/core/ArchiveSupport.cpp
    src/core/FolderSyncPlanner.h
    src/core/FolderSyncPlanner.cpp
    src/core/ThreeWayMergeEngine.h
    src/core/ThreeWayMergeEngine.cpp
    src/core/HtmlReportGenerator.h
    src/core/HtmlReportGenerator.cpp
)

target_include_directories(comparito_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(comparito_core PUBLIC Qt${QT_VERSION_MAJOR}::Core)
target_compile_definitions(comparito_core PUBLIC COMPARITO_VERSION="${PROJECT_VERSION}")
if(MSVC)
    target_compile_options(comparito_core PRIVATE /W4 /utf-8)
else()
    target_compile_options(comparito_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

set(COMPARITO_PLATFORM_SOURCES)
if(WIN32)
    list(APPEND COMPARITO_PLATFORM_SOURCES resources/comparito.rc)
endif()

add_executable(comparito WIN32
    resources/comparito.qrc
    "${COMPARITO_I18N_QRC}"
    ${COMPARITO_PLATFORM_SOURCES}
    src/main.cpp
    src/models/FolderTreeModel.h
    src/models/FolderTreeModel.cpp
    src/models/FolderFilterProxyModel.h
    src/models/FolderFilterProxyModel.cpp
    src/ui/SyntaxHighlighter.h
    src/ui/SyntaxHighlighter.cpp
    src/ui/DiffOverviewBar.h
    src/ui/DiffOverviewBar.cpp
    src/ui/ImageDiffWidget.h
    src/ui/ImageDiffWidget.cpp
    src/ui/CodeDiffPane.h
    src/ui/CodeDiffPane.cpp
    src/ui/DiffViewerWidget.h
    src/ui/DiffViewerWidget.cpp
    src/ui/PathHistoryCombo.h
    src/ui/PathHistoryCombo.cpp
    src/ui/FolderSyncDialog.h
    src/ui/FolderSyncDialog.cpp
    src/ui/FolderCompareWidget.h
    src/ui/FolderCompareWidget.cpp
    src/ui/FileCompareWidget.h
    src/ui/FileCompareWidget.cpp
    src/ui/ThreeWayMergeWidget.h
    src/ui/ThreeWayMergeWidget.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
)

target_include_directories(comparito PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_dependencies(comparito comparito_translations)
target_link_libraries(comparito PRIVATE
    comparito_core
    Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Concurrent
)
if(MSVC)
    target_compile_options(comparito PRIVATE /W4 /utf-8)
else()
    target_compile_options(comparito PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(comparito_tests
        tests/test_comparito_core.cpp
    )
    target_include_directories(comparito_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(comparito_tests PRIVATE comparito_core Qt${QT_VERSION_MAJOR}::Test)
    if(MSVC)
        target_compile_options(comparito_tests PRIVATE /W4 /utf-8)
    else()
        target_compile_options(comparito_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME comparito_tests COMMAND comparito_tests)
endif()

include(GNUInstallDirs)

install(TARGETS comparito
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(FILES resources/comparito.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)
install(FILES resources/comparito.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
)
install(FILES resources/io.github.igorov.comparito.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo
)
install(FILES resources/comparito.1
    DESTINATION ${CMAKE_INSTALL_MANDIR}/man1
)
if(UNIX AND NOT APPLE)
    # KDE Dolphin service menu (Plasma 5.27+ and Plasma 6 read kio/servicemenus)
    install(FILES resources/comparito-dolphin.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/kio/servicemenus
        PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE
    )
endif()
