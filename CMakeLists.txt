cmake_minimum_required(VERSION 3.22)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(MonoFix VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        9.0.7
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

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
    COPY_PLUGIN_AFTER_BUILD     FALSE)

target_sources(MonoFix PRIVATE
    Params.cpp
    Analyzer.cpp
    AutoAlign.cpp
    PluginProcessor.cpp
    PluginEditor.cpp
    CorrelatorView.cpp
    MeterView.cpp
    Theme.cpp)

target_compile_definitions(MonoFix PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_REPORT_APP_USAGE=0)

target_compile_options(MonoFix PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

target_link_libraries(MonoFix
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)
