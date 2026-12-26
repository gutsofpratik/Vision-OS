# glass-alarmd -- background alarm daemon for Glass Clock.
# Builds standalone (cmake -S daemon -B build-alarmd) or as part of the
# glass-clock package (add_subdirectory from ../CMakeLists.txt).
cmake_minimum_required(VERSION 3.21)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(glass-alarmd VERSION 0.1.0 LANGUAGES CXX)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)
find_package(Qt6 REQUIRED COMPONENTS Core DBus)

add_executable(glass-alarmd main.cpp ../src/menubarstate.cpp)
target_include_directories(glass-alarmd PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
target_link_libraries(glass-alarmd PRIVATE Qt6::Core Qt6::DBus)

install(TARGETS glass-alarmd RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
# The preset enables the unit in every user session by default
# (systemd user presets, /usr/lib/systemd/user-preset); it ships with
# the unit so the clock package can never install one without the
# other. Per-user opt-out: systemctl --user disable glass-alarmd.
install(FILES glass-alarmd.service
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/systemd/user)
install(FILES 90-glass-clock.preset
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/systemd/user-preset)
install(FILES org.glassos.AlarmDaemon.service
    DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/glass-clock
    RENAME daemon-README.md)
# Bundled original alarm tones (synthesised, ../sounds). The daemon and
# Clock preview resolve them from share/glass-clock/sounds.
install(FILES ../sounds/glass-dawn.wav ../sounds/glass-chime.wav
              ../sounds/glass-pulse.wav ../sounds/glass-ping.wav
    DESTINATION ${CMAKE_INSTALL_DATADIR}/glass-clock/sounds)

option(GLASS_ALARMD_TESTS "Build the fake notification server used by tests/run-logic-test.sh" OFF)
if(GLASS_ALARMD_TESTS)
    add_executable(fake-notifications tests/fake-notifications.cpp)
    target_link_libraries(fake-notifications PRIVATE Qt6::Core Qt6::DBus)
endif()
