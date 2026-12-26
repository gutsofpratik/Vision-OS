# glass-calendard -- background alert daemon for Glass Calendar.
# Builds standalone (cmake -S daemon -B build-calendard) or as part
# of the glass-calendar package (add_subdirectory from ../CMakeLists.txt).
# It links the app's own backend sources so recurrence expansion,
# EXDATEs and overrides behave identically in app and daemon.
cmake_minimum_required(VERSION 3.21)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(glass-calendard VERSION 0.1.0 LANGUAGES CXX)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)
find_package(Qt6 REQUIRED COMPONENTS Core Gui DBus Qml Network)

add_executable(glass-calendard main.cpp
    ../src/backend.cpp ../src/caldav.cpp ../src/icalendar.cpp)
target_include_directories(glass-calendard PRIVATE ../src ${CMAKE_CURRENT_SOURCE_DIR}/../../../common)
target_link_libraries(glass-calendard PRIVATE
    Qt6::Core Qt6::Gui Qt6::DBus Qt6::Qml Qt6::Network)

install(TARGETS glass-calendard RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
# The preset enables the unit in every user session by default
# (systemd user presets, /usr/lib/systemd/user-preset); it ships with
# the unit so the calendar package can never install one without the
# other. Per-user opt-out: systemctl --user disable glass-calendard.
install(FILES glass-calendard.service
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/systemd/user)
install(FILES 90-glass-calendar.preset
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/systemd/user-preset)
install(FILES org.glassos.CalendarDaemon.service
    DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/glass-calendar
    RENAME daemon-README.md)

option(GLASS_CALENDARD_TESTS "Build the fake notification server used by tests/run-alert-test.sh" OFF)
if(GLASS_CALENDARD_TESTS)
    add_executable(fake-notifications tests/fake-notifications.cpp)
    target_link_libraries(fake-notifications PRIVATE Qt6::Core Qt6::DBus)
endif()
