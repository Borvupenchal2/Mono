cmake_minimum_required(VERSION 3.22)

# Static MSVC runtime: the .vst3 does not need the VC++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
endif()

project(MonoFix VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(MONOFIX_BUILD_TESTS "Build the MonoFixTests console runner" OFF)
option(MONOFIX_LTO "Link-time optimisation" ON)

# Cross-compiling (e.g. MinGW from Linux): the VST3 manifest step would have to run
# the Windows DLL on the build machine, so it is skipped (hosts don't need it).
if(CMAKE_CROSSCOMPILING)
    set(MONOFIX_VST3_MANIFEST FALSE)
else()
    set(MONOFIX_VST3_MANIFEST TRUE)
endif()
set(MONOFIX_JUCE_DIR "" CACHE PATH "Optional: path to a local JUCE checkout (otherwise downloaded)")

#-------------------------------------------------------------------------------
# JUCE
if(MONOFIX_JUCE_DIR)
    add_subdirectory("${MONOFIX_JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        9.0.7
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

#-------------------------------------------------------------------------------
# Plugin
juce_add_plugin(MonoFix
    COMPANY_NAME                "MonoFix"
    PRODUCT_NAME                "MonoFix"
    BUNDLE_ID                   "com.monofix.monofix"
    PLUGIN_MANUFACTURER_CODE    Mnfx
    PLUGIN_CODE                 Mfx1
    FORMATS                     VST3 Standalone
    VST3_CATEGORIES             Fx Spatial Analyzer
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_AUTO_MANIFEST          ${MONOFIX_VST3_MANIFEST})

set(MONOFIX_SOURCES
    Source/Params.cpp
    Source/Analyzer.cpp
    Source/AutoAlign.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/CorrelatorView.cpp
    Source/MeterView.cpp
    Source/Theme.cpp)

target_sources(MonoFix PRIVATE ${MONOFIX_SOURCES})

set(MONOFIX_DEFINES
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_STANDALONE_FILTER_WINDOW_USE_KIOSK_MODE=0
    # MonoFix is GPLv3 code: the JUCE 7 licence allows removing the splash screen
    # under GPLv3 (JUCE 8/9 no longer have one).
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(MonoFix PUBLIC ${MONOFIX_DEFINES})

# Sources contain UTF-8 text (French UI)
target_compile_options(MonoFix PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/utf-8>
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wno-float-equal>)   # exact compares are intentional (bit-exact paths)

target_link_libraries(MonoFix
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags)

if(MONOFIX_LTO)
    target_link_libraries(MonoFix PUBLIC juce::juce_recommended_lto_flags)
endif()

# MinGW: big object files + fully static runtime (no libstdc++/winpthread DLLs needed)
if(MINGW)
    add_compile_options(-Wa,-mbig-obj)
    target_compile_options(MonoFix PUBLIC -Wa,-mbig-obj)
    target_link_options(MonoFix PUBLIC -static -static-libgcc -static-libstdc++)
endif()

#-------------------------------------------------------------------------------
# Optional test runner: DSP null tests, filter response, AUTO alignment, CPU bench
if(MONOFIX_BUILD_TESTS)
    juce_add_console_app(MonoFixTests PRODUCT_NAME "MonoFixTests")
    target_sources(MonoFixTests PRIVATE Tests/MonoFixTests.cpp ${MONOFIX_SOURCES})
    target_include_directories(MonoFixTests PRIVATE Source)
    target_compile_definitions(MonoFixTests PRIVATE ${MONOFIX_DEFINES} JUCE_MODAL_LOOPS_PERMITTED=1)
    target_compile_options(MonoFixTests PRIVATE
        $<$<CXX_COMPILER_ID:MSVC>:/utf-8>
        $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wno-float-equal>)
    target_link_libraries(MonoFixTests
        PRIVATE
            juce::juce_audio_utils
            juce::juce_dsp
            juce::juce_recommended_config_flags)
    if(MINGW)
        target_compile_options(MonoFixTests PRIVATE -Wa,-mbig-obj)
        target_link_options(MonoFixTests PRIVATE -static -static-libgcc -static-libstdc++)
    endif()
endif()
