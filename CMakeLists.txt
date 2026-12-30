cmake_minimum_required(VERSION 3.22)
project(EasyDrawVocalFX VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: usa -DJUCE_DIR=/ruta/a/JUCE o se descarga automaticamente.
set(JUCE_DIR "" CACHE PATH "Carpeta de JUCE (opcional)")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.15 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND FORMATS AU)
endif()

juce_add_plugin(EasyDraw
    COMPANY_NAME "EasyDraw"
    PRODUCT_NAME "EASY DRAW VOCAL FX"
    PLUGIN_MANUFACTURER_CODE Ezdr
    PLUGIN_CODE Edvf
    FORMATS ${FORMATS}
    VST3_CATEGORIES Fx
    AU_MAIN_TYPE kAudioUnitType_Effect
    MICROPHONE_PERMISSION_ENABLED TRUE)

juce_generate_juce_header(EasyDraw)

target_sources(EasyDraw PRIVATE
    Source/EffectManager.cpp
    Source/SelectionManager.cpp
    Source/AudioPreviewManager.cpp
    Source/PresetManager.cpp
    Source/PluginProcessor.cpp
    Source/WaveformEditor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(EasyDraw PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_USE_MP3AUDIOFORMAT=1)

target_link_libraries(EasyDraw
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

if(MSVC)
    target_compile_options(EasyDraw PUBLIC /utf-8)
endif()

option(EASYDRAW_TESTS "Compilar pruebas" ON)
if(EASYDRAW_TESTS)
    enable_testing()
    add_executable(EasyDrawTests Tests/Tests.cpp)
    target_link_libraries(EasyDrawTests PRIVATE EasyDraw)
    target_include_directories(EasyDrawTests PRIVATE Source $<TARGET_PROPERTY:EasyDraw,INCLUDE_DIRECTORIES>)
    target_compile_definitions(EasyDrawTests PRIVATE $<TARGET_PROPERTY:EasyDraw,COMPILE_DEFINITIONS>)
    add_test(NAME dsp_y_estado COMMAND EasyDrawTests)
endif()
