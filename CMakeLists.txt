cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
project(Velour VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Use a local JUCE checkout with -DJUCE_DIR=/path/to/JUCE, otherwise fetch it.
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        9.0.6
        GIT_SHALLOW    ON)
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(VELOUR_FORMATS AU VST3 Standalone)
    set(VELOUR_COPY TRUE)   # installs into ~/Library/Audio/Plug-Ins after each build
else()
    set(VELOUR_FORMATS VST3)
    set(VELOUR_COPY FALSE)
endif()

juce_add_plugin(Velour
    COMPANY_NAME                "raymalonemac"
    BUNDLE_ID                   "com.raymalonemac.velour"
    PLUGIN_MANUFACTURER_CODE    Rmlm
    PLUGIN_CODE                 Vlrs
    PRODUCT_NAME                "Velour"
    FORMATS                     ${VELOUR_FORMATS}
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     ${VELOUR_COPY}
    VST3_CATEGORIES             Fx Dynamics EQ
    AU_MAIN_TYPE                kAudioUnitType_Effect)

target_sources(Velour PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/DSP/ResonanceSuppressor.cpp)

target_include_directories(Velour PRIVATE Source)

target_compile_definitions(Velour PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Velour
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# DSP unit tests (no JUCE needed): cmake --build build --target velour_tests && ./build/velour_tests
add_executable(velour_tests EXCLUDE_FROM_ALL tests/test_dsp.cpp Source/DSP/ResonanceSuppressor.cpp)
target_include_directories(velour_tests PRIVATE Source)
