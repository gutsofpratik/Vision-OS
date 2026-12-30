cmake_minimum_required(VERSION 3.21)
project(glass-shell VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick DBus Widgets Concurrent)
# LayerShellQt (Qt6/KF6) is required for real layer-shell surfaces on Arch.
# Ubuntu noble ships only the Qt5/KF5 build, so allow a compile/test fallback:
# plain windows, loudly warned, never presented as layer-shell.
find_package(LayerShellQt QUIET)
find_package(KF6GlobalAccel QUIET)
if(NOT TARGET LayerShellQt::Interface)
    message(WARNING "LayerShellQt (Qt6) not found: building glass-shell "
        "fallback with plain windows for compile/QML testing only. "
        "This is NOT a layer-shell session; Arch packaging depends on "
        "layer-shell-qt and gets the real surfaces.")
endif()
# Shell QML imports GlassUI.GlassIcon (MacTahoe symbolic system icons) at runtime:
# the glass-ui package/module must be installed alongside glass-shell.
# QUIET + import-path only (no link): makepkg clean chroots build the
# shell without glass-ui installed, but where it exists qmllint must
# resolve GlassUI -- without this all_qmllint reported 1175 warnings,
# 1121 of them unresolved-GlassIcon cascade noise.
find_package(GlassUI QUIET)
qt_add_executable(glass-shell src/main.cpp src/appsmodel.cpp src/systemcontroller.cpp
    src/notificationserver.cpp src/focusedapp.cpp src/mpris.cpp src/trayhost.cpp
    src/locksurfaces.cpp src/surfacehost.cpp)
# Fail-closed lock cover (lockguard.cpp): separate process that
# blacks out every output while the session is locked but the
# shell is dead/restarting, so a shell crash never exposes the
# desktop. No QML/auth -- it can only paint black.
qt_add_executable(glass-lockguard src/lockguard.cpp)
target_link_libraries(glass-lockguard PRIVATE Qt6::Core Qt6::Gui)
target_include_directories(glass-lockguard PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/../common) # glassfont.h
# Singleton marking must precede qt_add_qml_module (see glass-ui).
set_source_files_properties(qml/Theme.qml qml/ShellState.qml
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(glass-shell
    URI GlassShell VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/GlassShell
    SOURCES src/appsmodel.h src/systemcontroller.h src/paneldata.h src/clipboardconceal.h src/compatguard.h
        src/notificationserver.h src/shellprefs.h src/trustedtool.h src/focusedapp.h src/mpris.h src/trayhost.h
        src/locksurfaces.h src/surfacehost.h
    QML_FILES
        qml/Main.qml qml/Theme.qml qml/ShellState.qml qml/GlassPanel.qml qml/GlassEdge.qml qml/GlassBackdrop.qml
        qml/Wallpaper.qml qml/StageStrip.qml qml/MenuBar.qml qml/Dock.qml qml/SearchOverlay.qml qml/TextFieldLike.qml
        qml/Launcher.qml qml/ControlCentre.qml qml/ToggleTile.qml
        qml/SliderLike.qml qml/LockScreen.qml qml/PillButton.qml
        qml/NotificationCard.qml qml/NotificationCentre.qml
        qml/BannerToasts.qml qml/WidgetsPanel.qml qml/GlassScrollBar.qml
        qml/AccessibilityPanel.qml qml/WelcomeHello.qml
        qml/SystemDialog.qml qml/TileMenu.qml
    IMPORTS QtQml.Models Qt.labs.folderlistmodel)
if(GlassUI_FOUND)
    set_target_properties(glass-shell PROPERTIES
        QT_QML_IMPORT_PATH "${GLASSUI_QML_IMPORT_PATH}")
endif()
target_include_directories(glass-shell PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/../common) # QML singleton registration includes backend header
target_link_libraries(glass-shell PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Concurrent)
# PAM (pam_unix) verifies the lock-screen password. Arch's pam package ships
# the headers; without them authAvailable is false and locking is refused
# outright (no click-to-unlock fallback), loudly warned here.
find_path(PAM_INCLUDE_DIR security/pam_appl.h)
find_library(PAM_LIBRARY pam)
if(PAM_INCLUDE_DIR AND PAM_LIBRARY)
    target_include_directories(glass-shell PRIVATE ${PAM_INCLUDE_DIR})
    target_link_libraries(glass-shell PRIVATE ${PAM_LIBRARY})
    target_compile_definitions(glass-shell PRIVATE GLASS_HAVE_PAM)
else()
    message(WARNING "libpam headers/library not found: locking will be "
        "refused (authAvailable=false). Arch packaging must build "
        "against pam for the real lock.")
endif()
if(TARGET KF6::GlobalAccel)
    target_link_libraries(glass-shell PRIVATE KF6::GlobalAccel)
    target_compile_definitions(glass-shell PRIVATE GLASS_HAVE_GLOBAL_ACCEL)
endif()
if(TARGET LayerShellQt::Interface)
    target_link_libraries(glass-shell PRIVATE LayerShellQt::Interface)
    target_compile_definitions(glass-shell PRIVATE GLASS_HAVE_LAYER_SHELL)
    target_link_libraries(glass-lockguard PRIVATE LayerShellQt::Interface)
    target_compile_definitions(glass-lockguard PRIVATE GLASS_HAVE_LAYER_SHELL)
endif()
# Administrator authentication agent (Dec 23 Settings freeze):
# plain Widgets so the password dialog paints on the first
# frame -- the KDE agent's Kirigami dialog took minutes on
# the VM while Settings sat input-dead behind pkexec.
# QUIET find like LayerShellQt: compile-test hosts without
# polkit-qt6 still build the shell; Arch packaging depends
# on polkit-qt6 and ships the agent, session script falls
# back to the KDE agent when the binary is absent.
find_package(PolkitQt6-1 QUIET COMPONENTS Agent Core)
if(TARGET PolkitQt6-1::Agent)
    qt_add_executable(glass-polkit-agent src/polkitagent.cpp)
    target_link_libraries(glass-polkit-agent PRIVATE
        Qt6::Core Qt6::Gui Qt6::Widgets
        PolkitQt6-1::Agent PolkitQt6-1::Core)
    target_include_directories(glass-polkit-agent PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../common) # glassfont.h
    install(TARGETS glass-polkit-agent
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
else()
    message(WARNING "PolkitQt6-1 not found: glass-polkit-agent "
        "not built; session falls back to the KDE polkit agent.")
endif()
# Foreign-window compat chrome: native KDecoration3 plugin
# (org.glassos.visionglass). Aurorae v2 cannot clip rounded
# bottom corners, show cluster-hover glyphs, or follow shell
# Dark/Light + Clear/Tinted; the plugin can, and its shadow-only
# style lets CSD browsers keep tabs+buttons in one row while KWin
# still adds shadow/outline/rounded clipping. QUIET find like
# LayerShellQt for compile-test hosts; Arch packaging depends on
# kdecoration + kcoreaddons and asserts the plugin is installed.
find_package(KDecoration3 QUIET)
find_package(KF6CoreAddons QUIET)
if(TARGET KDecoration3::KDecoration)
    add_library(visionglass-decoration MODULE
        decoration/visionglassdecoration.cpp)
    set_target_properties(visionglass-decoration PROPERTIES
        OUTPUT_NAME org.glassos.visionglass PREFIX "")
    target_link_libraries(visionglass-decoration PRIVATE
        Qt6::Core Qt6::Gui Qt6::DBus KDecoration3::KDecoration)
    if(TARGET KF6::CoreAddons)
        target_link_libraries(visionglass-decoration PRIVATE
            KF6::CoreAddons)
    endif()
    install(TARGETS visionglass-decoration
        LIBRARY DESTINATION
            ${CMAKE_INSTALL_LIBDIR}/qt6/plugins/org.kde.kdecoration3)
else()
    message(WARNING "KDecoration3 not found: VisionGlass native "
        "decoration not built; foreign windows fall back to the "
        "Aurorae VisionGlass theme. Arch packaging must build "
        "against kdecoration for the real compat chrome.")
endif()
install(TARGETS glass-shell glass-lockguard RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
# Mission Control hot-corner edge script (Dec 23 2026): KWin
# electric borders cannot name a custom effect, so corners set
# to Mission Control are registered by this script instead of
# the stock Overview border. Installed here (not only in the
# PKGBUILD) so every cmake install ships it.
install(FILES data/kwin/glass-mission-control-edges/metadata.json
    DESTINATION ${CMAKE_INSTALL_DATADIR}/kwin/scripts/glass-mission-control-edges)
install(FILES data/kwin/glass-mission-control-edges/contents/code/main.js
    DESTINATION ${CMAKE_INSTALL_DATADIR}/kwin/scripts/glass-mission-control-edges/contents/code)
install(FILES data/glass-shell.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
# SDDM greeter theme: logout terminates the session, so the
# greeter — not the shell lock — is the screen logout lands on.
# It must be the Vision lock/login presentation, never stock
# SDDM. The conf.d drop-in selects it on live and installed
# systems alike (glass-shell is in both package sets).
install(FILES data/sddm/themes/vision/Main.qml
              data/sddm/themes/vision/metadata.desktop
              data/sddm/themes/vision/theme.conf
    DESTINATION ${CMAKE_INSTALL_DATADIR}/sddm/themes/vision)
# Absolute /etc: SYSCONFDIR under a /usr prefix resolves to
# /usr/etc here, which SDDM never reads. DESTDIR staging in
# makepkg still lands it at $pkgdir/etc/sddm.conf.d.
install(FILES data/sddm/conf.d/vision-theme.conf
    DESTINATION /etc/sddm.conf.d)
# Complete Wayland-greeter recipe (--drm + layer-shell env;
# without them the greeter exits instantly, blank VT --
# Pratik VM Dec 21 20:20 IST) + greeter watchdog units so an
# update fixes already-installed systems, no reinstall.
install(FILES data/sddm/conf.d/zz-vision-greeter.conf
    DESTINATION /etc/sddm.conf.d)
install(PROGRAMS data/systemd/glass-greeter-watchdog
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/glassos)
install(FILES data/systemd/glass-greeter-watchdog.service
    DESTINATION /usr/lib/systemd/system)
# Boot-blank P0 Dec 26: sddm itself must restart when it
# exits cleanly after a session error; the watchdog
# stage machine is the backstop, not the only guard.
install(FILES data/systemd/sddm.service.d/10-vision-restart.conf
    DESTINATION /usr/lib/systemd/system/sddm.service.d)
# Automatic updates ship in the package (not installer-written
# /etc units): the old unit ran raw `pacman -Syu` from a
# Persistent timer at boot, holding db.lck with no status and
# blocking manual updates (Pratik VM Dec 21 23:10 IST).
# glass-auto-update yields to manual pacman, cleans stale
# locks, hard-times-out, and writes visible status. The
# lock-cleanup boot unit clears a killed update's stale lock
# before any manual update; glass-remove-installer keeps the
# installer live-ISO-only (Pratik Dec 21 23:17 IST).
install(PROGRAMS data/systemd/glass-auto-update
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/glassos)
install(FILES data/systemd/glass-update-install.service
              data/systemd/glass-update-install.timer
              data/systemd/glass-update-download.service
              data/systemd/glass-update-download.timer
              data/systemd/glass-pacman-lock-cleanup.service
              data/systemd/glass-remove-installer.service
    DESTINATION /usr/lib/systemd/system)
install(FILES data/systemd/90-vision.preset
    DESTINATION /usr/lib/systemd/system-preset)
# Manual-update compat hook: core/driver upgrades done by
# hand (not glass-auto-update) must also drop the
# restart-needed marker (see glass-auto-update mark-restart).
install(FILES data/systemd/glass-core-update.hook
    DESTINATION /usr/share/libalpm/hooks)
# Built-in wallpapers (original art, assets/wallpapers/wallpapers.json):
# Settings ▸ Wallpaper and the shell wallpaper/lock layers resolve
# glass-<id>-<dark|light>.jpg from share/backgrounds/glassos
# (common/glasswallpaper.h). Guarded glob: a tree without the assets
# still configures, and the shell falls back to procedural art.
file(GLOB GLASS_WALLPAPERS
     "${CMAKE_CURRENT_SOURCE_DIR}/../assets/wallpapers/glass-*.jpg"
     "${CMAKE_CURRENT_SOURCE_DIR}/../assets/wallpapers/wallpapers.json")
if(GLASS_WALLPAPERS)
    install(FILES ${GLASS_WALLPAPERS}
        DESTINATION ${CMAKE_INSTALL_DATADIR}/backgrounds/glassos)
endif()
