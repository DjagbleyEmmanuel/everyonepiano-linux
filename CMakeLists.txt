cmake_minimum_required(VERSION 3.16)

project(everyonepiano-linux
    VERSION 1.4.3
    DESCRIPTION "Native Linux player for Everyone Piano .eop scores"
    HOMEPAGE_URL "https://github.com/DjagbleyEmmanuel/everyonepiano-linux"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets Multimedia Svg Network)

# Optional ALSA sequencer support for real MIDI keyboards.
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(ALSA QUIET alsa)
endif()
pkg_check_modules(JACK QUIET jack)
if(JACK_FOUND)
    add_compile_definitions(EOP_HAVE_JACK)
    include_directories(${JACK_INCLUDE_DIRS})
    link_libraries(${JACK_LIBRARIES})
    message(STATUS "JACK enabled")
endif()
if(ALSA_FOUND)
    add_compile_definitions(EOP_HAVE_ALSA)
    include_directories(${ALSA_INCLUDE_DIRS})
    link_libraries(${ALSA_LIBRARIES})
    message(STATUS "ALSA MIDI input enabled")
else()
    message(STATUS "ALSA not found - MIDI input disabled")
endif()

# VST3 SDK (optional - vendors only when present in third_party/vst3_sdk)
option(EOP_ENABLE_VST3 "Enable VST3 audio hosting (needs Steinberg SDK)" ON)
if(EOP_ENABLE_VST3 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/vst3_sdk/pluginterfaces/base/funknown.h")
    add_compile_definitions(EOP_HAVE_VST3_SDK)
    include_directories(${CMAKE_CURRENT_SOURCE_DIR}/third_party/vst3_sdk)
    include_directories(${CMAKE_CURRENT_SOURCE_DIR}/third_party/vst3_sdk/pluginterfaces)
    include_directories(${CMAKE_CURRENT_SOURCE_DIR}/third_party/vst3_sdk/base)
    include_directories(${CMAKE_CURRENT_SOURCE_DIR}/third_party/vst3_sdk/public.sdk)
    message(STATUS "VST3 SDK found")
endif()
include(GNUInstallDirs)

set(EOP_LIB_SOURCES
    src/mainwindow.cpp
    src/mainwindow.h
    src/eop.cpp
    src/eop.h
    src/eopwriter.cpp
    src/eopwriter.h
    src/pianosynth.cpp
    src/pianosynth.h
    src/audioengine.cpp
    src/audioengine.h
    src/songplayer.cpp
    src/songplayer.h
    src/keymap.cpp
    src/keymap.h
    src/pianokeyboardwidget.cpp
    src/pianokeyboardwidget.h
    src/keyboardmapwidget.cpp
    src/keyboardmapwidget.h
    src/waterfallwidget.cpp
    src/waterfallwidget.h
    src/staffwidget.cpp
    src/staffwidget.h
    src/controlpanel.cpp
    src/controlpanel.h
    src/stepperwidget.cpp
    src/stepperwidget.h
    src/settingsdialog.cpp
    src/settingsdialog.h
    src/midiinput.cpp
    src/midiinput.h
    src/theme.cpp
    src/theme.h
    src/pluginmanager.cpp
    src/pluginmanager.h
    src/plugindialog.cpp
    src/plugindialog.h
    src/instruments.cpp
    src/instruments.h
    src/instrumentdialog.cpp
    src/instrumentdialog.h
    src/tonepanel.cpp
    src/tonepanel.h
    src/chord.cpp
    src/chord.h
    src/pianoroll.cpp
    src/pianoroll.h
    src/practice.cpp
    src/practice.h
    src/midilearn.cpp
    src/midilearn.h
    src/soundfont.cpp
    src/soundfont.h
    src/vst3host.cpp
    src/vst3host.h
    src/latencydialog.cpp
    src/latencydialog.h
    src/updatechecker.cpp
    src/updatechecker.h
    src/ai.cpp
    src/ai.h
    src/aipanel.cpp
    src/aipanel.h
    src/knobwidget.cpp
    src/knobwidget.h
    src/windowglow.cpp
    src/windowglow.h
    src/midiexport.cpp
    src/midiexport.h
    src/midiimport.cpp
    src/midiimport.h
    src/waveexport.cpp
    src/waveexport.h
    resources/resources.qrc
)

add_executable(everyonepiano-linux src/main.cpp ${EOP_LIB_SOURCES})

target_include_directories(everyonepiano-linux PRIVATE src)
target_link_libraries(everyonepiano-linux PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Multimedia
    Qt6::Svg
    Qt6::Network
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(everyonepiano-linux PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# ---------------------------------------------------------------------------
# Development tools (off by default; not installed)
# ---------------------------------------------------------------------------
option(EOP_BUILD_DEV_TOOLS "Build screenshot and export test helpers" OFF)

if(EOP_BUILD_DEV_TOOLS)
    add_executable(ui_shot tests/ui_shot.cpp ${EOP_LIB_SOURCES})
    target_include_directories(ui_shot PRIVATE src)
    target_link_libraries(ui_shot PRIVATE
        Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Multimedia Qt6::Svg)

    add_executable(settings_shot tests/settings_shot.cpp ${EOP_LIB_SOURCES})
    target_include_directories(settings_shot PRIVATE src)
    target_link_libraries(settings_shot PRIVATE
        Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Multimedia Qt6::Svg)

    add_executable(export_test tests/export_test.cpp ${EOP_LIB_SOURCES})
    target_include_directories(export_test PRIVATE src)
    target_link_libraries(export_test PRIVATE
        Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Multimedia Qt6::Svg)

    add_executable(instrument_test tests/instrument_test.cpp src/pianosynth.cpp src/pianosynth.h)
    target_include_directories(instrument_test PRIVATE src)
    target_link_libraries(instrument_test PRIVATE Qt6::Core)

    add_executable(decay_test tests/decay_test.cpp src/pianosynth.cpp src/pianosynth.h)
    target_include_directories(decay_test PRIVATE src)
    target_link_libraries(decay_test PRIVATE Qt6::Core)

    add_executable(live_audio_test tests/live_audio_test.cpp
        src/audioengine.cpp src/audioengine.h
        src/pianosynth.cpp src/pianosynth.h
        src/vst3host.cpp src/vst3host.h)

    add_executable(ai_mock_test tests/ai_mock_test.cpp
        src/ai.cpp src/ai.h
        src/eop.cpp src/eop.h)
    target_include_directories(ai_mock_test PRIVATE src)
    target_link_libraries(ai_mock_test PRIVATE Qt6::Core Qt6::Network)
    target_include_directories(live_audio_test PRIVATE src third_party/vst3_sdk third_party/vst3_sdk/pluginterfaces)
    target_link_libraries(live_audio_test PRIVATE Qt6::Core Qt6::Multimedia)
endif()

# ---------------------------------------------------------------------------
# Installation
# ---------------------------------------------------------------------------
install(TARGETS everyonepiano-linux
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

install(FILES README.md
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/everyonepiano-linux)

install(FILES packaging/everyonepiano-linux.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

install(FILES resources/icons/everyonepiano.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
        RENAME everyonepiano-linux.svg)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/everyonepiano-256.png")
    install(FILES resources/icons/everyonepiano-256.png
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps
            RENAME everyonepiano-linux.png)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/everyonepiano-128.png")
    install(FILES resources/icons/everyonepiano-128.png
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/128x128/apps
            RENAME everyonepiano-linux.png)
endif()

install(FILES packaging/everyonepiano-linux.1
        DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)

install(FILES packaging/eop-mime.xml
        DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages
        RENAME everyonepiano-linux.xml)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/demo/ode_to_joy.eop")
    install(FILES resources/demo/ode_to_joy.eop
            DESTINATION ${CMAKE_INSTALL_DATADIR}/everyonepiano-linux/demo)
endif()

# ---------------------------------------------------------------------------
# Packaging (CPack / DEB)
# ---------------------------------------------------------------------------
set(CPACK_PACKAGE_NAME "everyonepiano-linux")
set(CPACK_PACKAGE_VENDOR "Priderock-Elohimmanuel")
set(CPACK_PACKAGE_CONTACT "Priderock-Elohimmanuel")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY
    "Native Linux player and learning tool for Everyone Piano .eop scores")
set(CPACK_PACKAGE_DESCRIPTION
    "EveryonePiano Linux plays Everyone Piano .eop scores with a built-in piano synthesizer. It provides an 88-key piano, the original computer-keyboard overlay, falling-note and staff views, per-hand controls, recording, and MIDI/WAV export.")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_DEBIAN_PACKAGE_NAME "everyonepiano-linux")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Priderock-Elohimmanuel")
set(CPACK_DEBIAN_PACKAGE_SECTION "sound")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/DjagbleyEmmanuel/everyonepiano-linux")
set(CPACK_DEBIAN_PACKAGE_DEPENDS
    "libc6 (>= 2.31), libstdc++6 (>= 11), libqt6core6 (>= 6.2), libqt6gui6 (>= 6.2), libqt6widgets6 (>= 6.2), libqt6multimedia6 (>= 6.2), libqt6svg6 (>= 6.2), libqt6network6 (>= 6.2), libasound2 (>= 1.2)")
set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
    "${CMAKE_CURRENT_SOURCE_DIR}/packaging/postinst;${CMAKE_CURRENT_SOURCE_DIR}/packaging/postrm")
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_GENERATOR "DEB")
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
include(CPack)
