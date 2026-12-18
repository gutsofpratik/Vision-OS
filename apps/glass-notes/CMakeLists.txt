cmake_minimum_required(VERSION 3.21)
project(glass-notes VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick)
find_package(GlassUI REQUIRED) # from glass-ui package; build that first
# Note lock: AES-256-GCM + PBKDF2 via OpenSSL EVP (libsodium is not in
# the image). QPdfWriter is in QtGui, already linked. Packaging must
# add `openssl` to depends (parent wires PKGBUILD).
find_package(OpenSSL REQUIRED)
qt_add_executable(glass-notes src/main.cpp src/backend.cpp src/notecrypto.cpp)
qt_add_qml_module(glass-notes
    URI GlassNotes VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/GlassNotes
    SOURCES src/backend.h
    QML_FILES qml/Main.qml)
set_target_properties(glass-notes PROPERTIES
    QT_QML_IMPORT_PATH "${GLASSUI_QML_IMPORT_PATH}")
target_include_directories(glass-notes PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/../../common) # QML singleton registration includes backend header
target_link_libraries(glass-notes PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick GlassUI::glass-ui
    OpenSSL::Crypto)
install(TARGETS glass-notes RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.glassos.Notes.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/org.glassos.Notes.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES data/org.glassos.Notes.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
