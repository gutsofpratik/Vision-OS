cmake_minimum_required(VERSION 3.21)
project(glass-screenshot VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick)
find_package(GlassUI REQUIRED) # from glass-ui package; build that first
qt_add_executable(glass-screenshot src/main.cpp src/backend.cpp src/captureoptions.cpp)
qt_add_qml_module(glass-screenshot
    URI GlassScreenshot VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/GlassScreenshot
    SOURCES src/backend.h
    QML_FILES qml/Main.qml)
set_target_properties(glass-screenshot PROPERTIES
    QT_QML_IMPORT_PATH "${GLASSUI_QML_IMPORT_PATH}")
target_include_directories(glass-screenshot PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/../../common) # QML singleton registration includes backend header
target_link_libraries(glass-screenshot PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick GlassUI::glass-ui)
install(TARGETS glass-screenshot RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.glassos.Screenshot.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
# NoDisplay shadow for the Spectacle backend's own launcher entry
# (duplicate of Vision Screenshot): /usr/local/share/applications
# wins desktop-id dedupe over /usr/share/applications and does
# not file-conflict with the spectacle package.
install(FILES data/org.kde.spectacle.desktop
    DESTINATION ${CMAKE_INSTALL_PREFIX}/local/share/applications)
install(FILES data/org.glassos.Screenshot.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
