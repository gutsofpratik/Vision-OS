cmake_minimum_required(VERSION 3.21)
project(glass-ui VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick DBus ShaderTools)
# Shared design-system library: one QML module (URI GlassUI) + a small
# C++ preferences object. Apps `import GlassUI` and link GlassUI::glass-ui.
# Compiled 2026-12-17 on Ubuntu Qt 6.4.2 (see iso/build-logs/); Arch Qt is
# newer. QML module installs to ${libdir}/qt6/qml/GlassUI, which is on the
# default import path on both Arch (/usr/lib/qt6/qml) and Ubuntu multiarch.
qt_add_library(glass-ui SHARED src/glasspreferences.cpp src/glassappmenu.cpp
    src/glassicontint.cpp src/glassleading.cpp src/glassshare.cpp
    src/glassblur.cpp)
# Sidebar vibrancy: KWin blur-behind via KF6 WindowSystem when present
# (Arch/ISO). Optional so Ubuntu dev builds without KF6 still compile;
# GlassBlur::apply is a no-op there and the frost fill stands alone.
find_package(KF6WindowSystem QUIET)
if(KF6WindowSystem_FOUND)
    target_compile_definitions(glass-ui PRIVATE GLASS_HAVE_KWINDOWSYSTEM)
    target_link_libraries(glass-ui PRIVATE KF6::WindowSystem)
endif()
target_include_directories(glass-ui PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/glass-ui>)
# Singleton marking must precede qt_add_qml_module, else the generated
# qmldir omits `singleton` and Theme is not a singleton at runtime.
set_source_files_properties(qml/Theme.qml
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
# GlassWindow's chrome rects are internal (loaded by relative
# Loader source, never imported as types): keep them out of the
# qmldir. The PerCorner file uses Qt 6.7+ per-corner Rectangle
# radii; it is only ever loaded after GlassWindow feature-detects
# them at runtime, so Qt 6.4 builds/runs never parse it as a type
# (qmlcachegen tolerates the unknown properties at build time).
set_source_files_properties(qml/GlassWindowCornerRect.qml
                            qml/GlassWindowCornerRectPerCorner.qml
    PROPERTIES QT_QML_SKIP_QMLDIR_ENTRY TRUE)
qt_add_qml_module(glass-ui
    URI GlassUI VERSION 1.0
    # GlassWindow's root is QtQuick.Window's Window; without this the
    # generated qmldir lacks the dependency and qmllint in consumer apps
    # reports "GlassWindow was not found" (runtime loads fine).
    # No QtQuick.Effects dependency: GlassIcon tinting is an SVG
    # text swap now (MultiEffect rendered nothing on software RHI),
    # so importing GlassUI no longer loads the Effects plugin.
    DEPENDENCIES QtQuick.Window QtQuick.Shapes
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/GlassUI
    SOURCES src/glasspreferences.h src/glassappmenu.h
            src/glassicontint.h src/glassleading.h src/glassblur.h
    QML_FILES
        qml/Theme.qml qml/GlassWindow.qml
        qml/GlassWindowCornerRect.qml qml/GlassWindowCornerRectPerCorner.qml
        qml/GlassPanel.qml qml/GlassButton.qml
        qml/GlassToggle.qml qml/GlassSlider.qml qml/GlassTextField.qml
        qml/TrafficLights.qml qml/TileColumnsIcon.qml qml/GroupedSection.qml qml/SettingsRow.qml
        qml/SidebarItem.qml qml/EmptyState.qml qml/GlassDialog.qml
        qml/GlassAlert.qml qml/GlassSheet.qml qml/GlassPopover.qml
        qml/GlassContextMenu.qml
        qml/GlassToolbar.qml qml/GlassScrollEdge.qml qml/GlassSurface.qml qml/GlassSidebar.qml qml/GlassSidebarSection.qml qml/GlassSectionLabel.qml qml/GlassCapsule.qml
        qml/GlassIcon.qml qml/GlassGroup.qml qml/GlassIconButton.qml
        qml/GlassSegmented.qml qml/GlassTitle.qml
        qml/GlassSidebarToggle.qml qml/GlassNavButtons.qml
        qml/GlassSpring.qml qml/GlassChevron.qml qml/GlassDisclosure.qml qml/GlassTooltip.qml
        qml/GlassPopupButton.qml qml/GlassScrollBar.qml
        qml/GlassSharePopover.qml qml/GlassSlab.qml
        qml/VisionLogo.qml qml/IconMap.js)
target_link_libraries(glass-ui PUBLIC Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus)
# MacTahoe symbolic system-icon subset (GPL-3.0, vendored;
# assets/system-icons/mactahoe) embedded as Qt resources:
# GlassIcon.qml loads qrc:/glass-ui/system-icons/<vision-name>.svg.
# Monorepo layout: assets/ sits beside apps/ (packaging builds in place).
set(GLASSUI_ICON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../assets/system-icons/mactahoe")
file(GLOB GLASSUI_ICON_FILES CONFIGURE_DEPENDS "${GLASSUI_ICON_DIR}/*.svg")
if(NOT GLASSUI_ICON_FILES)
    message(FATAL_ERROR "MacTahoe symbolic subset missing at ${GLASSUI_ICON_DIR}")
endif()
qt_add_resources(glass-ui "glass-system-icons"
    PREFIX "/glass-ui/system-icons" BASE "${GLASSUI_ICON_DIR}"
    FILES ${GLASSUI_ICON_FILES})
# Vision logo (Pratik's eye/spiral mark, Dec 26 2026):
# colourful mark for About/hello/everywhere, white mono mark
# for dark surfaces (same asset as the Plymouth boot logo).
# VisionLogo.qml loads qrc:/glass-ui/logo/vision-logo*.png.
# Originals + derivation: assets/logo/source/.
set(GLASSUI_LOGO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../assets/logo")
qt_add_resources(glass-ui "glass-logo"
    PREFIX "/glass-ui/logo" BASE "${GLASSUI_LOGO_DIR}"
    FILES "${GLASSUI_LOGO_DIR}/vision-logo.png"
          "${GLASSUI_LOGO_DIR}/vision-logo-mono.png")
# Tahoe Liquid Glass shaders (MacShell, MIT): qsb-compiled into
# resources; GlassSlab loads qrc:/glass-ui/shaders/liquidglass.frag.qsb.
# dockglass/genie ship alongside for Dock/minimise
# surfaces. (Dec 26: contourglow cursor sweep deleted.)
# minimise surfaces as they adopt them.
qt_add_shaders(glass-ui "glass-shaders"
    PREFIX "/glass-ui/shaders"
    FILES shaders/liquidglass.frag shaders/dockglass.frag
          shaders/genie.frag shaders/genie.vert
          shaders/cornerclip.frag)
install(TARGETS glass-ui EXPORT GlassUITargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES src/glasspreferences.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/glass-ui)
# QML module payload: without plugin + qmldir installed, `import GlassUI`
# fails at runtime even though linking succeeds (found on first compile).
set(GLASSUI_QML_INSTALL_DIR ${CMAKE_INSTALL_LIBDIR}/qt6/qml/GlassUI)
install(TARGETS glass-uiplugin
    LIBRARY DESTINATION ${GLASSUI_QML_INSTALL_DIR}
    RUNTIME DESTINATION ${GLASSUI_QML_INSTALL_DIR})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/GlassUI/qmldir
              ${CMAKE_CURRENT_BINARY_DIR}/GlassUI/glass-ui.qmltypes
    DESTINATION ${GLASSUI_QML_INSTALL_DIR})
install(DIRECTORY qml/ DESTINATION ${GLASSUI_QML_INSTALL_DIR}/qml
    FILES_MATCHING PATTERN "*.qml" PATTERN "*.js")
# Vision logo (Pratik's mark, assets/logo): hicolor so the
# system has a real logo asset (About Icon=vision-logo,
# os-release LOGO=vision-logo), not only the QML image.
# First-run hello + About only -- installer stays clean.
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/../../assets/logo/vision-logo.png
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/512x512/apps)
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/../../assets/logo/vision-logo-mono.png
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/512x512/apps)
install(EXPORT GlassUITargets NAMESPACE GlassUI::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/GlassUI)
configure_package_config_file(cmake/GlassUIConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/GlassUIConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/GlassUI)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/GlassUIConfig.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/GlassUI)
