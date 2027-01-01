cmake_minimum_required(VERSION 3.21)
project(glass-store VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)
# Network: QNetworkInformation reachability for honest offline state
# (unknown when no backend answers; never guessed).
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick Network Concurrent)
find_package(GlassUI REQUIRED) # from glass-ui package; build that first
qt_add_executable(glass-store src/main.cpp src/backend.cpp src/appstream.cpp)
# AppStream catalogs are usually gzip-compressed; zlib is optional so
# the Store still builds without it (gzip catalogs are then reported
# as skipped in the Sources page, never silently ignored).
find_package(ZLIB)
if(ZLIB_FOUND)
    target_compile_definitions(glass-store PRIVATE GLASS_HAVE_ZLIB)
    target_link_libraries(glass-store PRIVATE ZLIB::ZLIB)
endif()
qt_add_qml_module(glass-store
    URI GlassStore VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/GlassStore
    SOURCES src/backend.h
    QML_FILES qml/Main.qml)
set_target_properties(glass-store PROPERTIES
    QT_QML_IMPORT_PATH "${GLASSUI_QML_IMPORT_PATH}")
target_include_directories(glass-store PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/../../common) # QML singleton registration includes backend header
target_link_libraries(glass-store PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network Qt6::Concurrent GlassUI::glass-ui)
install(TARGETS glass-store RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.glassos.Store.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/org.glassos.Store.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)

# Pure download-policy harness (metered gate + offload units);
# off by default so packaging builds are unchanged.
option(GLASS_STORE_TESTS "Build glass-store unit harnesses" OFF)
if(GLASS_STORE_TESTS)
    enable_testing()
    add_executable(storecatalog-test tests/storecatalog_test.cpp)
    target_include_directories(storecatalog-test PRIVATE src)
    target_link_libraries(storecatalog-test PRIVATE Qt6::Core)
    add_test(NAME storecatalog COMMAND storecatalog-test)
    add_executable(downloadpolicy-test tests/downloadpolicy_test.cpp)
    target_include_directories(downloadpolicy-test PRIVATE src)
    target_link_libraries(downloadpolicy-test PRIVATE Qt6::Core)
    add_test(NAME downloadpolicy COMMAND downloadpolicy-test)
    add_executable(compatroute-test tests/compatroute_test.cpp)
    target_include_directories(compatroute-test PRIVATE src)
    target_link_libraries(compatroute-test PRIVATE Qt6::Core)
    add_test(NAME compatroute COMMAND compatroute-test)
    add_executable(appstream-test tests/appstream_test.cpp src/appstream.cpp)
    target_include_directories(appstream-test PRIVATE src)
    target_link_libraries(appstream-test PRIVATE Qt6::Core)
    if(ZLIB_FOUND)
        target_compile_definitions(appstream-test PRIVATE GLASS_HAVE_ZLIB)
        target_link_libraries(appstream-test PRIVATE ZLIB::ZLIB)
    endif()
    add_test(NAME appstream COMMAND appstream-test)
    add_executable(appstream-override-gate-test
        tests/appstream-override-gate-test.cpp src/appstream.cpp)
    target_include_directories(appstream-override-gate-test PRIVATE src)
    target_link_libraries(appstream-override-gate-test PRIVATE Qt6::Core)
    if(ZLIB_FOUND)
        target_compile_definitions(appstream-override-gate-test
            PRIVATE GLASS_HAVE_ZLIB)
        target_link_libraries(appstream-override-gate-test
            PRIVATE ZLIB::ZLIB)
    endif()
    add_test(NAME appstream-override-gate
        COMMAND appstream-override-gate-test)
    add_executable(trustedexe-test tests/trustedexe_test.cpp)
    target_include_directories(trustedexe-test PRIVATE src)
    target_link_libraries(trustedexe-test PRIVATE Qt6::Core)
    add_test(NAME trustedexe COMMAND trustedexe-test)
    add_executable(permedit-test tests/permedit_test.cpp)
    target_include_directories(permedit-test PRIVATE src)
    target_link_libraries(permedit-test PRIVATE Qt6::Core)
    add_test(NAME permedit COMMAND permedit-test)
    add_executable(installgate-test tests/installgate_test.cpp)
    target_include_directories(installgate-test PRIVATE src)
    add_test(NAME installgate COMMAND installgate-test)
endif()

# The same snapshot served by Pages is available before the first reply
# and when offline. Non-Arch development builds can use local AppStream.
find_package(Python3 QUIET COMPONENTS Interpreter)
if(Python3_FOUND AND EXISTS "/usr/share/swcatalog/xml/extra.xml.gz"
        AND EXISTS "/usr/share/swcatalog/xml/core.xml.gz")
    set(catalog "${CMAKE_CURRENT_BINARY_DIR}/store-v1.json")
    set(generator "${CMAKE_CURRENT_SOURCE_DIR}/../../scripts/build-store-catalog.py")
    set(catalog_args)
    set(catalog_dbs)
    if(EXISTS "/var/lib/pacman/sync/core.db" AND EXISTS "/var/lib/pacman/sync/extra.db")
        list(APPEND catalog_args --sync /var/lib/pacman/sync)
        foreach(repo core extra multilib)
            if(EXISTS "/var/lib/pacman/sync/${repo}.db")
                list(APPEND catalog_dbs "/var/lib/pacman/sync/${repo}.db")
            endif()
        endforeach()
    endif()
    add_custom_command(OUTPUT "${catalog}"
        BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/store-paged-v1/0.json"
        COMMAND "${Python3_EXECUTABLE}" "${generator}" "${catalog}" ${catalog_args}
        DEPENDS "${generator}" ${catalog_dbs} /usr/share/swcatalog/xml/core.xml.gz
                /usr/share/swcatalog/xml/extra.xml.gz VERBATIM)
    add_custom_target(store-catalog DEPENDS "${catalog}")
    add_dependencies(glass-store store-catalog)
    install(DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/store-paged-v1"
            DESTINATION ${CMAKE_INSTALL_DATADIR}/glass-store FILES_MATCHING PATTERN "*.json")
    install(FILES "${catalog}" DESTINATION ${CMAKE_INSTALL_DATADIR}/glass-store)
endif()
