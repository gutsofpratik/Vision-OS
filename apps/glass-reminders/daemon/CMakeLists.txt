# glass-remindd -- background notification daemon for Glass Reminders.
# Builds standalone (cmake -S daemon -B build-remindd) or as part of
# the glass-reminders package (add_subdirectory from ../CMakeLists.txt).
# QtCore + QtDBus only: it parses reminders.json directly and never
# links the app backend (whose constructor may persist on load).
cmake_minimum_required(VERSION 3.21)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(glass-remindd VERSION 0.1.0 LANGUAGES CXX)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)
find_package(Qt6 REQUIRED COMPONENTS Core Gui DBus)

add_executable(glass-remindd main.cpp)
target_include_directories(glass-remindd PRIVATE ../../../common)
target_link_libraries(glass-remindd PRIVATE Qt6::Core Qt6::Gui Qt6::DBus)

install(TARGETS glass-remindd RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
# The preset enables the unit in every user session by default
# (systemd user presets, /usr/lib/systemd/user-preset); it ships with
# the unit so the reminders package can never install one without
# the other. Per-user opt-out: systemctl --user disable glass-remindd.
install(FILES glass-remindd.service
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/systemd/user)
install(FILES 90-glass-reminders.preset
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/systemd/user-preset)
install(FILES org.glassos.RemindersDaemon.service
    DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/glass-reminders
    RENAME daemon-README.md)

option(GLASS_REMINDD_TESTS "Build the fake notification server used by tests/run-daemon-test.sh" OFF)
if(GLASS_REMINDD_TESTS)
    add_executable(fake-notifications tests/fake-notifications.cpp)
    target_link_libraries(fake-notifications PRIVATE Qt6::Core Qt6::DBus)
endif()
