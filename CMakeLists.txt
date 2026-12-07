cmake_minimum_required(VERSION 3.22)
project(OptiPCx VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(OPTIPCX_BUILD_VST3 "Compilar VST3/Standalone (usa JUCE)" ON)
option(OPTIPCX_BUILD_VST2 "Compilar DLL VST2 (wrapper proprio, sem JUCE)" ON)

# ---------------------------------------------------------------- VST2 (sem JUCE)
if(OPTIPCX_BUILD_VST2)
    add_library(OptiPCx_VST2 MODULE
        Source/Vst2/Vst2Plugin.cpp Source/Vst2/Vst2Gui.cpp Source/Vst2/Vst2Gui.h Source/Vst2/vst2_abi.h Source/TrioUi.h Source/ParamTable.h Source/Dsp.h)
    set_target_properties(OptiPCx_VST2 PROPERTIES
        OUTPUT_NAME "OptiPCx" PREFIX ""
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/vst2"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/vst2")
    if(WIN32)
        set_target_properties(OptiPCx_VST2 PROPERTIES SUFFIX ".dll")
        target_link_libraries(OptiPCx_VST2 PRIVATE user32 gdi32)
    endif()
    if(MSVC)
        target_compile_options(OptiPCx_VST2 PRIVATE /W3 /fp:fast /O2 /utf-8)
        target_link_options(OptiPCx_VST2 PRIVATE /DEBUG:NONE)
    endif()
endif()

# ---------------------------------------------------------------- VST3 (JUCE)
if(OPTIPCX_BUILD_VST3)
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)

    juce_add_plugin(OptiPCx
        COMPANY_NAME "OptiPCx"
        PLUGIN_MANUFACTURER_CODE Opcx
        PLUGIN_CODE Opx1
        FORMATS VST3 Standalone
        PRODUCT_NAME "OptiPCx"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE)

    target_sources(OptiPCx PRIVATE
        Source/Dsp.h Source/ParamTable.h Source/TrioUi.h
        Source/PluginProcessor.h Source/PluginProcessor.cpp
        Source/PluginEditor.h Source/PluginEditor.cpp)

    target_compile_options(OptiPCx PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    target_compile_definitions(OptiPCx PUBLIC
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)

    target_link_libraries(OptiPCx
        PRIVATE juce::juce_audio_utils juce::juce_audio_processors
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
