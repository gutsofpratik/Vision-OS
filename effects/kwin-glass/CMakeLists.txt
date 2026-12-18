# Vision OS KWin glass effect. Compiled/packaged against KWin 6.8.4 on
# Arch: find_package(KWin) -> KWin::kwin. Plugin dir must be
# ${KDE_INSTALL_QTPLUGINDIR}/kwin/effects/plugins
# (/usr/lib/qt6/plugins/... on Arch) — see Qt6-order note below.
cmake_minimum_required(VERSION 3.21)
project(kwin-effect-glass VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

include(GNUInstallDirs)

# On Arch: pacman -S extra-cmake-modules qt6-base kwin
# Qt6 MUST be found before KDEInstallDirs: KDEInstallDirs6 derives
# QTPLUGINDIR/PLUGINDIR from Qt's plugin dir, and without Qt6 it falls
# back to lib/plugins — where KWin never looks. VM-verified Dec 18 2026:
# 0.1.0-4 installed to /usr/lib/plugins/kwin/effects/plugins/ and
# listOfEffects did not contain "glass" at all.
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Quick)
find_package(ECM REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
include(KDEInstallDirs)
include(KDECMakeSettings)

find_package(KF6 REQUIRED COMPONENTS CoreAddons Config)
find_package(KWin REQUIRED)
# Direct epoxy use (glViewport/glScissor/blend state); KWinConfig already
# find_dependency(epoxy), this just makes the link explicit.
find_package(epoxy REQUIRED)

add_library(kwin_effect_glass MODULE
    src/glasseffect.cpp
    shaders.qrc
)
target_include_directories(kwin_effect_glass PRIVATE src)
# KWin derives a plugin effect's id from the library file name
# (VM-verified Dec 18 2026: kwin_effect_glass.so registered as
# "kwin_effect_glass", not the metadata Id "glass", so loadEffect glass
# and glassEnabled missed it). Name the library after the effect id.
set_target_properties(kwin_effect_glass PROPERTIES OUTPUT_NAME "glass" PREFIX "")
target_link_libraries(kwin_effect_glass PRIVATE
    Qt6::Core Qt6::Gui
    KF6::CoreAddons KF6::ConfigCore
    KWin::kwin
    epoxy::epoxy
)

install(TARGETS kwin_effect_glass
    LIBRARY DESTINATION ${KDE_INSTALL_QTPLUGINDIR}/kwin/effects/plugins)
# NEVER install metadata.json under share/kwin/effects/<id>/: that path is
# KWin's *scripted* effect package directory (fade etc. live there with
# X-Plasma-API). A C++ plugin's metadata is embedded via
# Q_PLUGIN_METADATA; a share/ copy shadows it and KWin refuses to load:
#   "Failed to load glass effect: invalid X-Plasma-API field: .
#    Available options are javascript, and declarativescript"
# (VM-verified Dec 18 2026, kwin 6.8.4: listOfEffects showed "glass" but
# isEffectSupported/loadEffect returned false.) Shaders are embedded via
# Qt resources (shaders.qrc); inspection copies go under glass-os/, away
# from KWin's effect-package search path.
install(FILES
    shaders/glass.vert
    shaders/kawase_down.frag
    shaders/kawase_up.frag
    shaders/glass_composite.frag
    DESTINATION ${KDE_INSTALL_DATADIR}/glass-os/kwin-effect-glass/shaders)
