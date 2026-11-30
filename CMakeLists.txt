cmake_minimum_required(VERSION 3.22)
project(A01 VERSION 0.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
endif()

# ---------------------------------------------------------------- engine (no JUCE)
add_library(a01engine STATIC engine/A01Engine.cpp)
target_include_directories(a01engine PUBLIC engine)
set_target_properties(a01engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_definitions(a01engine PUBLIC _USE_MATH_DEFINES)
endif()

add_executable(a01_render tools/render.cpp)
target_link_libraries(a01_render PRIVATE a01engine)
add_executable(a01_replay tools/replay.cpp)
target_link_libraries(a01_replay PRIVATE a01engine)

# ---------------------------------------------------------------- plugin
option(A01_BUILD_PLUGIN "Build the JUCE plugin" ON)
if(A01_BUILD_PLUGIN)
    set(A01_JUCE_DIR "" CACHE PATH "Path to a JUCE checkout (fetched if empty)")
    if(A01_JUCE_DIR)
        add_subdirectory(${A01_JUCE_DIR} juce)
    else()
        include(FetchContent)
        FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(juce)
    endif()

    set(A01_FORMATS VST3 Standalone)
    if(APPLE)
        list(APPEND A01_FORMATS AU)
    endif()

    juce_add_plugin(A01
        COMPANY_NAME "Starsky Carr"
        COMPANY_WEBSITE "https://starskycarr.com"
        BUNDLE_ID com.starskycarr.a01
        PLUGIN_MANUFACTURER_CODE Stcr
        PLUGIN_CODE A01g
        PRODUCT_NAME "Starsky Octet"
        ICON_BIG "resources/Octet-AppIcon.png"
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Instrument Synth
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        FORMATS ${A01_FORMATS})

    juce_add_binary_data(A01Skin SOURCES
        resources/BarlowCondensed-Medium.ttf resources/BarlowCondensed-SemiBold.ttf
        resources/KnobBody.png resources/MetalFace.png resources/KeyCaps.png)
    target_link_libraries(A01 PRIVATE A01Skin)
    target_sources(A01 PRIVATE plugin/src/PluginProcessor.cpp plugin/src/PluginEditor.cpp plugin/src/HardwareLink.cpp)
    target_include_directories(A01 PRIVATE plugin/src)
    target_compile_definitions(A01 PUBLIC
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
    target_link_libraries(A01 PRIVATE a01engine
        juce::juce_audio_utils juce::juce_audio_processors
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
endif()

option(A01_BUILD_QA "Build UI and audio verifier" OFF)
if(A01_BUILD_PLUGIN AND (A01_BUILD_QA OR (NOT APPLE AND NOT WIN32)))
    juce_add_console_app(A01HostTest PRODUCT_NAME "A01HostTest")
    target_sources(A01HostTest PRIVATE plugin/test/HostTest.cpp)
    target_include_directories(A01HostTest PRIVATE plugin/src engine)
    target_compile_definitions(A01HostTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(A01HostTest PRIVATE A01 juce::juce_audio_formats juce::juce_audio_processors juce::juce_gui_basics)
endif()

if(A01_BUILD_PLUGIN AND A01_BUILD_QA)
    set(A01_DELIVERY_TARGETS A01_Standalone A01_VST3 A01HostTest)
    if(APPLE)
        list(APPEND A01_DELIVERY_TARGETS A01_AU)
    endif()
    add_custom_target(A01_Delivery DEPENDS ${A01_DELIVERY_TARGETS})
endif()
