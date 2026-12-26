cmake_minimum_required(VERSION 3.20)
project(comparito VERSION 0.1.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt5 5.15 REQUIRED COMPONENTS Core Gui Widgets Concurrent Test)

find_program(QT_LRELEASE_EXECUTABLE
    NAMES lrelease-qt5 lrelease
    HINTS /usr/lib/qt5/bin "${Qt5_DIR}/../../../bin"
)
if(NOT QT_LRELEASE_EXECUTABLE)
    message(FATAL_ERROR "Could not find Qt 5 lrelease executable (install qttools5-dev-tools).")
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
)

target_include_directories(comparito_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(comparito_core PUBLIC Qt5::Core)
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
    src/ui/CodeDiffPane.h
    src/ui/CodeDiffPane.cpp
    src/ui/DiffViewerWidget.h
    src/ui/DiffViewerWidget.cpp
    src/ui/FolderCompareWidget.h
    src/ui/FolderCompareWidget.cpp
    src/ui/FileCompareWidget.h
    src/ui/FileCompareWidget.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
)

target_include_directories(comparito PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_dependencies(comparito comparito_translations)
target_link_libraries(comparito PRIVATE comparito_core Qt5::Gui Qt5::Widgets Qt5::Concurrent)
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
    target_link_libraries(comparito_tests PRIVATE comparito_core Qt5::Test)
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
