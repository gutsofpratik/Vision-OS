cmake_minimum_required(VERSION 3.21)
project(glass-writer VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick)
find_package(GlassUI REQUIRED) # from glass-ui package; build that first
qt_add_executable(glass-writer src/main.cpp src/backend.cpp)
qt_add_qml_module(glass-writer
    URI GlassWriter VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/GlassWriter
    SOURCES src/backend.h
    QML_FILES qml/Main.qml)
set_target_properties(glass-writer PROPERTIES
    QT_QML_IMPORT_PATH "${GLASSUI_QML_IMPORT_PATH}")
target_include_directories(glass-writer PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/../../common) # QML singleton registration includes backend header
target_link_libraries(glass-writer PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick GlassUI::glass-ui)
install(TARGETS glass-writer RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.glassos.Writer.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/org.glassos.Writer.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES data/org.glassos.Writer.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
