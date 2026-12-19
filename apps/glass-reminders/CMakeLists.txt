cmake_minimum_required(VERSION 3.21)
project(glass-reminders VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick DBus)
find_package(GlassUI REQUIRED) # from glass-ui package; build that first
qt_add_executable(glass-reminders src/main.cpp src/backend.cpp)
qt_add_qml_module(glass-reminders
    URI GlassReminders VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/GlassReminders
    SOURCES src/backend.h
    QML_FILES qml/Main.qml)
set_target_properties(glass-reminders PROPERTIES
    QT_QML_IMPORT_PATH "${GLASSUI_QML_IMPORT_PATH}")
target_include_directories(glass-reminders PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/../../common) # QML singleton registration includes backend header
target_compile_definitions(glass-reminders PRIVATE GLASS_HAVE_QTDBUS)
target_link_libraries(glass-reminders PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus GlassUI::glass-ui)
add_subdirectory(daemon) # glass-remindd + systemd/D-Bus unit files
install(TARGETS glass-reminders RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.glassos.Reminders.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/org.glassos.Reminders.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES data/org.glassos.Reminders.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
