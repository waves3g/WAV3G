cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
project(WAV3G VERSION 1.0.8 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# static runtime on Windows: the plugin does not need the Visual C++ redistributable
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

include(FetchContent)
if(DEFINED ENV{JUCE_LOCAL_PATH} AND EXISTS "$ENV{JUCE_LOCAL_PATH}/CMakeLists.txt")
    add_subdirectory("$ENV{JUCE_LOCAL_PATH}" juce_build)
else()
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.15
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(WAV3G
    COMPANY_NAME "WAV3G"
    PLUGIN_MANUFACTURER_CODE Wv3g
    PLUGIN_CODE Dclk
    FORMATS VST3
    PRODUCT_NAME "WAV3G"
    VST3_CATEGORIES "Fx"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(WAV3GAssets SOURCES
    assets/logo.png
    assets/fonts/Montserrat-Regular.ttf
    assets/fonts/Montserrat-Medium.ttf
    assets/fonts/Montserrat-SemiBold.ttf
    assets/fonts/Montserrat-Bold.ttf
    assets/skin/background.png
    assets/skin/fader_cap.png
    assets/skin/btn_listen_off.png
    assets/skin/btn_listen_on.png
    assets/skin/btn_bypass_off.png
    assets/skin/btn_bypass_on.png)

target_sources(WAV3G PRIVATE
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    engine/Wav3gEngine.cpp)

target_include_directories(WAV3G PRIVATE engine src)

target_compile_definitions(WAV3G PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    W3G_VERSION="${PROJECT_VERSION}")

if(MSVC)
    target_compile_options(WAV3G PRIVATE /utf-8)
endif()

target_link_libraries(WAV3G
    PRIVATE
        WAV3GAssets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---- optional: test of the plugin's audio code (cmake -DWAV3G_BUILD_TESTS=ON)
option(WAV3G_BUILD_TESTS "Build the processor test" OFF)
if(WAV3G_BUILD_TESTS)
    juce_add_console_app(WAV3GTest PRODUCT_NAME "WAV3GTest")
    target_sources(WAV3GTest PRIVATE tests/ProcessorTest.cpp src/PluginProcessor.cpp src/PluginEditor.cpp engine/Wav3gEngine.cpp)
    target_include_directories(WAV3GTest PRIVATE engine src)
    target_compile_definitions(WAV3GTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=0 W3G_VERSION="${PROJECT_VERSION}")
    target_link_libraries(WAV3GTest PRIVATE WAV3GAssets juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
