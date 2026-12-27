cmake_minimum_required(VERSION 3.21)
project(glass-settings VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick)
find_package(GlassUI REQUIRED) # from glass-ui package; build that first
qt_add_executable(glass-settings src/main.cpp src/settingsbackend.cpp
                  src/personalinputbackend.cpp
                  src/blockall.h src/remotelogin.h src/bluetoothsharing.h src/screensharing.h)
qt_add_qml_module(glass-settings
    URI GlassSettings VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/GlassSettings
    SOURCES src/settingsbackend.h src/personalinputbackend.h
                  src/sambaguest.h
                  src/dnsplan.h
    # Team1*Pane.qml carry the 31 panes and are the live panes
    # routed from Main.qml (General incl. real Software Update
    # check/apply). The older General/Appearance/Wifi/Bluetooth/
    # Sound/Display/Extra/Missing/Placeholder pane files were
    # superseded duplicates and were deleted Dec 18, 2026 — this
    # list is every QML file in qml/, nothing dead on disk.
    QML_FILES qml/Main.qml qml/PaneIcon.qml qml/BackendError.qml
              qml/Team1ConnectPane.qml
              qml/Team1PersonalPane.qml qml/Team1SystemPane.qml
              qml/Team1InputPane.qml)
# qmllint needs the QtCore QML module (Settings type) on its import
# path; GlassUI path alone leaves `import QtCore` unresolved.
set(_qt_qml_paths "${GLASSUI_QML_IMPORT_PATH}")
foreach(_p "/usr/lib/x86_64-linux-gnu/qt6/qml" "/usr/lib/qt6/qml")
    if(EXISTS "${_p}/QtCore/qmldir")
        list(APPEND _qt_qml_paths "${_p}")
    endif()
endforeach()
set_target_properties(glass-settings PROPERTIES
    QT_QML_IMPORT_PATH "${_qt_qml_paths}")
target_include_directories(glass-settings PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/../../common) # QML singleton registration includes backend header
target_link_libraries(glass-settings PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick GlassUI::glass-ui)
install(TARGETS glass-settings RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.glassos.Settings.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/org.glassos.Settings.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
