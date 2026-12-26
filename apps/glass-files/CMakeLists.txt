cmake_minimum_required(VERSION 3.21)
project(glass-files VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick DBus)
find_package(GlassUI REQUIRED) # from glass-ui package; build that first
qt_add_executable(glass-files src/main.cpp src/filesmodel.cpp src/contextmenu.cpp src/pathsafety.cpp src/appinstall.cpp src/archivebrowse.cpp src/openwith.cpp src/savedsearch.cpp src/grouping.cpp src/permissions.cpp src/filekind.cpp src/contentsniff.cpp src/tagscan.cpp src/mimeicon.cpp src/mimeiconprovider.cpp)
qt_add_qml_module(glass-files
    URI GlassFiles VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/GlassFiles
    SOURCES src/filesmodel.h
    QML_FILES qml/Main.qml qml/Sidebar.qml qml/FileList.qml qml/GetInfo.qml
              qml/TagDots.qml qml/ColumnView.qml qml/GalleryView.qml
              qml/FileIcon.qml qml/IconView.qml qml/FilePane.qml
              qml/SpringLoader.qml qml/SpringProgress.qml
              qml/FileGridCell.qml qml/GroupedGrid.qml
              qml/PortalPicker.qml qml/Preview.qml
    IMPORTS QtQml.Models)
set_target_properties(glass-files PROPERTIES
    QT_QML_IMPORT_PATH "${GLASSUI_QML_IMPORT_PATH}")
target_include_directories(glass-files PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/../../common) # QML singleton registration includes backend header
target_link_libraries(glass-files PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick GlassUI::glass-ui)
install(TARGETS glass-files RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.glassos.Files.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/org.glassos.Files.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)

# File-chooser portal backend (Dec 23 2026): foreign apps'
# Open/Save/Save-Image-As through xdg-desktop-portal get the
# Vision picker instead of the raw KDE/GTK chooser. Own D-Bus
# service binary; PortalPicker.qml is embedded in THIS binary
# as qrc:/GlassFiles/qml/PortalPicker.qml (batch644 F1: it was
# The GlassFiles QML module's resources live in the glass-files
# binary only; the standalone portal/preview binaries must embed
# their own QML or qrc:/GlassFiles/qml/... does not exist in
# them (verified offscreen Dec 26: engine load failed).
qt_add_resources(glass-file-portal "glass-portal-qml"
    PREFIX "/GlassFiles/qml" BASE "${CMAKE_CURRENT_SOURCE_DIR}/qml"
    FILES qml/PortalPicker.qml)
# in no target at all, so the service exited on empty
# rootObjects and the portal fell back to the KDE chooser).
qt_add_executable(glass-file-portal src/portalmain.cpp)
qt_add_resources(glass-file-portal "portal-picker"
    PREFIX "/GlassFiles/qml"
    BASE "qml"
    FILES qml/PortalPicker.qml)
target_include_directories(glass-file-portal PRIVATE src
    ${CMAKE_CURRENT_SOURCE_DIR}/../../common)
target_link_libraries(glass-file-portal PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus GlassUI::glass-ui)
install(TARGETS glass-file-portal RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/glass.portal
    DESTINATION ${CMAKE_INSTALL_DATADIR}/xdg-desktop-portal/portals)
install(FILES data/org.freedesktop.impl.portal.desktop.glass.service
    DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)

# System document viewer (Dec 26 2026): glass-preview is a
# hidden handler, not an app -- NoDisplay desktop entry, no
# metainfo (Store must not list it), ships in glass-files like
# glass-file-portal. PDF rendering uses Poppler tools (declared
# in packaging/glass-files depends); Office/ODF/EPUB reading
# view is DocView (src/docview.cpp), shared with Quick Look.
qt_add_executable(glass-preview src/previewmain.cpp src/docview.cpp
    src/archivebrowse.cpp)
qt_add_resources(glass-preview "glass-preview-qml"
    PREFIX "/GlassFiles/qml" BASE "${CMAKE_CURRENT_SOURCE_DIR}/qml"
    FILES qml/Preview.qml)
target_include_directories(glass-preview PRIVATE src
    ${CMAKE_CURRENT_SOURCE_DIR}/../../common)
target_link_libraries(glass-preview PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick GlassUI::glass-ui)
install(TARGETS glass-preview RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.glassos.Preview.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
