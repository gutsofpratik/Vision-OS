cmake_minimum_required(VERSION 3.21)
project(glass-mirror VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick DBus)
find_package(GlassUI REQUIRED) # from glass-ui package; build that first
qt_add_executable(glass-mirror src/main.cpp src/backend.cpp)
qt_add_qml_module(glass-mirror
    URI GlassMirror VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/GlassMirror
    SOURCES src/backend.h
    QML_FILES qml/Main.qml)
set_target_properties(glass-mirror PROPERTIES
    QT_QML_IMPORT_PATH "${GLASSUI_QML_IMPORT_PATH}")
target_include_directories(glass-mirror PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/../../common)
target_link_libraries(glass-mirror PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus GlassUI::glass-ui)
install(TARGETS glass-mirror RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.glassos.Mirror.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/org.glassos.Mirror.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
# The stock KDE Connect windows never surface in the launcher:
# Mirroring is their Vision face (Pratik Dec 23, 2026). The
# daemon autostart and kdeconnect:// handler stay untouched.
# Overrides live in /usr/local/share/applications: XDG order
# shadows /usr/share without a pacman file conflict against
# the kdeconnect package that owns the originals.
install(FILES data/org.kde.kdeconnect.app.desktop
              data/org.kde.kdeconnect.nonplasma.desktop
              data/org.kde.kdeconnect.sms.desktop
    DESTINATION /usr/local/share/applications)
