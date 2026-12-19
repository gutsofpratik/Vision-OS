cmake_minimum_required(VERSION 3.21)
project(glass-text VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick QuickDialogs2)
find_package(GlassUI REQUIRED) # from glass-ui package; build that first
qt_add_executable(glass-text src/main.cpp src/backend.cpp)
qt_add_qml_module(glass-text
    URI GlassTextEditor VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/GlassTextEditor
    SOURCES src/backend.h
    QML_FILES qml/Main.qml qml/TextAreaLike.qml)
set_target_properties(glass-text PROPERTIES
    QT_QML_IMPORT_PATH "${GLASSUI_QML_IMPORT_PATH}")
target_include_directories(glass-text PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/../../common) # QML singleton registration includes backend header
target_link_libraries(glass-text PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickDialogs2 GlassUI::glass-ui)
install(TARGETS glass-text RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.glassos.TextEditor.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/org.glassos.TextEditor.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES data/org.glassos.TextEditor.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
