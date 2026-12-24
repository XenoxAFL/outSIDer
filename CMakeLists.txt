cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
# Universal binary (Apple Silicon + Intel). Comment out to build only for your Mac.
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")

project(OutSIDer VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(BK_BUILD_TESTS "Build the offline render test" ON)
option(BK_COPY_AFTER_BUILD "Install the plugins into the system plugin folders after building" ON)
# Optional: point to local checkouts instead of downloading
set(BK_JUCE_DIR "" CACHE PATH "Local JUCE checkout (optional)")
set(BK_CLAP_JUCE_DIR "" CACHE PATH "Local clap-juce-extensions checkout (optional)")

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# ---------------------------------------------------------------- JUCE
if(BK_JUCE_DIR)
    add_subdirectory(${BK_JUCE_DIR} JUCE EXCLUDE_FROM_ALL)
else()
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.15
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ---------------------------------------------------------------- CLAP
if(BK_CLAP_JUCE_DIR)
    add_subdirectory(${BK_CLAP_JUCE_DIR} clap-juce-extensions EXCLUDE_FROM_ALL)
else()
    FetchContent_Declare(clap-juce-extensions
        GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
        GIT_TAG        main
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(clap-juce-extensions)
endif()

# ---------------------------------------------------------------- reSIDfp
add_subdirectory(external/residfp)

# ---------------------------------------------------------------- Engine (JUCE free)
add_library(bk_engine STATIC
    source/engine/SidEngine.cpp
    source/engine/Presets.cpp
    source/engine/Importer.cpp
    source/engine/Cpu6502.cpp
    source/engine/SidImport.cpp
    source/engine/SidPreview.cpp)
target_include_directories(bk_engine PUBLIC source/engine)

# MSVC: our sources are UTF-8 (umlauts, symbols in UI strings)
if(MSVC)
    target_compile_options(bk_engine PRIVATE /utf-8 /Zc:__cplusplus)
    target_compile_options(residfp PRIVATE /utf-8 /Zc:__cplusplus /wd4244 /wd4267)
    target_compile_definitions(residfp PRIVATE _USE_MATH_DEFINES)
endif()
target_link_libraries(bk_engine PUBLIC residfp)
set_target_properties(bk_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---------------------------------------------------------------- Plugin
juce_add_plugin(OutSIDer
    COMPANY_NAME                "Particular-Sound"
    COMPANY_WEBSITE             "https://www.particular-sound.de"
    BUNDLE_ID                   "de.particular-sound.outsider"
    PLUGIN_MANUFACTURER_CODE    Ptsd
    PLUGIN_CODE                 Otsd
    PRODUCT_NAME                "outSIDer"
    DESCRIPTION                 "C64 SID synthesizer (reSIDfp)"
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     ${BK_COPY_AFTER_BUILD}
    AU_MAIN_TYPE                kAudioUnitType_MusicDevice
    VST3_CATEGORIES             Instrument Synth
    FORMATS                     AU VST3 Standalone)

# factory presets made by Frank: every .outsider file in resources/presets is built in
file(GLOB BK_FACTORY_PRESETS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/presets/*.outsider)

juce_add_binary_data(OutSIDer_Resources SOURCES
    resources/Montserrat-Medium.ttf
    resources/Montserrat-SemiBold.ttf
    resources/Montserrat-Bold.ttf
    resources/logo.png
    ${BK_FACTORY_PRESETS})

target_sources(OutSIDer PRIVATE
    source/plugin/PluginProcessor.cpp
    source/plugin/PluginEditor.cpp
    source/plugin/VoiceSequencer.cpp
    source/plugin/PresetBrowser.cpp
    source/plugin/SidBrowser.cpp
    source/plugin/ProgramList.cpp
    source/plugin/Widgets.cpp
    source/plugin/LookAndFeel.cpp)

target_include_directories(OutSIDer PRIVATE source/plugin)
if(MSVC)
    target_compile_options(OutSIDer PRIVATE /utf-8 /Zc:__cplusplus)
endif()

# ASIO for the Windows standalone app. The Steinberg ASIO SDK is GPLv3 (like outSIDer)
# but not bundled here: pass its folder with -DBK_ASIO_SDK_DIR=... (the CI downloads it).
set(BK_ASIO_SDK_DIR "" CACHE PATH "Steinberg ASIO SDK folder (Windows, optional)")
if(WIN32 AND BK_ASIO_SDK_DIR)
    if(NOT EXISTS "${BK_ASIO_SDK_DIR}/common/iasiodrv.h")
        message(FATAL_ERROR "BK_ASIO_SDK_DIR does not contain common/iasiodrv.h: ${BK_ASIO_SDK_DIR}")
    endif()
    target_include_directories(OutSIDer PRIVATE "${BK_ASIO_SDK_DIR}/common")
    target_compile_definitions(OutSIDer PUBLIC JUCE_ASIO=1)
    message(STATUS "ASIO enabled (${BK_ASIO_SDK_DIR})")
endif()

target_compile_definitions(OutSIDer PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(OutSIDer
    PRIVATE
        bk_engine
        OutSIDer_Resources
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

clap_juce_extensions_plugin(TARGET OutSIDer
    CLAP_ID "de.particular-sound.outsider"
    CLAP_FEATURES instrument synthesizer "mono" "stereo")

# ---------------------------------------------------------------- Test
if(BK_BUILD_TESTS)
    # browser demo: the factory bank as JSON (web/site/presets.json)
    add_executable(web_presets tests/web_presets.cpp)
    target_include_directories(web_presets PRIVATE source/plugin web/src $<TARGET_PROPERTY:OutSIDer,INCLUDE_DIRECTORIES>)
    target_compile_definitions(web_presets PRIVATE $<TARGET_PROPERTY:OutSIDer,COMPILE_DEFINITIONS>)
    target_compile_features(web_presets PRIVATE cxx_std_17)
    target_link_libraries(web_presets PRIVATE OutSIDer)
endif()

if(BK_BUILD_TESTS)
    add_executable(render_presets tests/render_presets.cpp)
    target_link_libraries(render_presets PRIVATE bk_engine)

    # program change list test, linked against the plugin's shared code
    add_executable(pc_test tests/pc_test.cpp)
    target_include_directories(pc_test PRIVATE source/plugin $<TARGET_PROPERTY:OutSIDer,INCLUDE_DIRECTORIES>)
    target_compile_definitions(pc_test PRIVATE $<TARGET_PROPERTY:OutSIDer,COMPILE_DEFINITIONS>)
    target_compile_features(pc_test PRIVATE cxx_std_17)
    target_link_libraries(pc_test PRIVATE OutSIDer)
endif()

# Portable Linux build (e.g. for Maschine+): no fontconfig (our font is embedded),
# libstdc++/libgcc linked in, unused shared libraries dropped. Pair it with a static,
# position independent FreeType found first via PKG_CONFIG_PATH (see the CI workflow).
option(BK_PORTABLE_LINUX "Linux: link C++ runtime statically, no fontconfig" OFF)
if(BK_PORTABLE_LINUX AND UNIX AND NOT APPLE)
    target_compile_definitions(OutSIDer PUBLIC JUCE_USE_FONTCONFIG=0)
    foreach(t OutSIDer_VST3 OutSIDer_CLAP OutSIDer_Standalone)
        if(TARGET ${t})
            target_link_options(${t} PRIVATE -static-libstdc++ -static-libgcc -Wl,--as-needed)
        endif()
    endforeach()
    # x86-64-v2 (SSE4.2, from about 2009 on; Maschine+ has an Intel Atom E3940): about 10 % less CPU for the 6581
    foreach(t residfp bk_engine OutSIDer)
        if(TARGET ${t})
            target_compile_options(${t} PRIVATE -march=x86-64-v2)
        endif()
    endforeach()
    message(STATUS "Portable Linux build")
endif()
