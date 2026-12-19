cmake_minimum_required(VERSION 3.21)
project(glass-calendar VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick Network DBus)
# Optional: system keychain for the CalDAV password. Without it the
# app falls back to GLASS_CALDAV_PASSWORD or a labelled 0600 file.
find_package(Qt6Keychain QUIET)
find_package(GlassUI REQUIRED) # from glass-ui package; build that first
qt_add_executable(glass-calendar src/main.cpp src/backend.cpp
    src/caldav.cpp src/icalendar.cpp)
qt_add_qml_module(glass-calendar
    URI GlassCalendar VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/GlassCalendar
    SOURCES src/backend.h
    QML_FILES qml/Main.qml)
set_target_properties(glass-calendar PROPERTIES
    QT_QML_IMPORT_PATH "${GLASSUI_QML_IMPORT_PATH}")
target_include_directories(glass-calendar PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/../../common) # QML singleton registration includes backend header
target_compile_definitions(glass-calendar PRIVATE GLASS_HAVE_QTDBUS)
target_link_libraries(glass-calendar PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network Qt6::DBus
    GlassUI::glass-ui)
add_subdirectory(daemon) # glass-calendard + systemd/D-Bus unit files
if(Qt6Keychain_FOUND)
    target_compile_definitions(glass-calendar PRIVATE GLASS_HAVE_QTKEYCHAIN)
    target_link_libraries(glass-calendar PRIVATE qt6keychain)
endif()
install(TARGETS glass-calendar RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.glassos.Calendar.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/org.glassos.Calendar.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES data/org.glassos.Calendar.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
