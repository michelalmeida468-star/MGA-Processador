cmake_minimum_required(VERSION 3.22)
project(MGA_Processador VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(MGA_PROCESSADOR_BUILD_VST3 "Compilar VST3/Standalone (usa JUCE)" ON)
option(MGA_PROCESSADOR_BUILD_VST2 "Compilar DLL VST2 (wrapper proprio, sem JUCE)" ON)
option(MGA_PROCESSADOR_BUILD_TESTS "Executar testes automatizados do motor DSP" ON)

if(MGA_PROCESSADOR_BUILD_TESTS)
    enable_testing()
    add_executable(MGA_Processador_DSP_Tests tests/DspSmokeTests.cpp)
    target_include_directories(MGA_Processador_DSP_Tests PRIVATE Source)
    if(MSVC)
        target_compile_options(MGA_Processador_DSP_Tests PRIVATE /W3 /utf-8)
    else()
        target_compile_options(MGA_Processador_DSP_Tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME MGA_Processador_DSP_Smoke COMMAND MGA_Processador_DSP_Tests)

    add_executable(MGA_Processador_DSP_QualityTests tests/DspQualityTests.cpp)
    target_include_directories(MGA_Processador_DSP_QualityTests PRIVATE Source)
    if(MSVC)
        target_compile_options(MGA_Processador_DSP_QualityTests PRIVATE /W3 /utf-8)
    else()
        target_compile_options(MGA_Processador_DSP_QualityTests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME MGA_Processador_DSP_Quality COMMAND MGA_Processador_DSP_QualityTests)

    add_executable(MGA_Processador_DSP_CharacterizationTests tests/DspCharacterizationTests.cpp)
    target_include_directories(MGA_Processador_DSP_CharacterizationTests PRIVATE Source)
    if(MSVC)
        target_compile_options(MGA_Processador_DSP_CharacterizationTests PRIVATE /W3 /utf-8)
    else()
        target_compile_options(MGA_Processador_DSP_CharacterizationTests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME MGA_Processador_DSP_Characterization COMMAND MGA_Processador_DSP_CharacterizationTests)

    add_executable(MGA_Processador_PresetAuditTests tests/PresetAuditTests.cpp)
    target_include_directories(MGA_Processador_PresetAuditTests PRIVATE Source)
    if(MSVC)
        target_compile_options(MGA_Processador_PresetAuditTests PRIVATE /W3 /utf-8)
    else()
        target_compile_options(MGA_Processador_PresetAuditTests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME MGA_Processador_Preset_Audit COMMAND MGA_Processador_PresetAuditTests)

    add_executable(MGA_Processador_TruePeakStressTests tests/DspTruePeakStressTests.cpp)
    target_include_directories(MGA_Processador_TruePeakStressTests PRIVATE Source)
    if(MSVC)
        target_compile_options(MGA_Processador_TruePeakStressTests PRIVATE /W3 /utf-8)
    else()
        target_compile_options(MGA_Processador_TruePeakStressTests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME MGA_Processador_TruePeak_Stress COMMAND MGA_Processador_TruePeakStressTests)
endif()

if(MGA_PROCESSADOR_BUILD_VST2)
    add_library(MGA_Processador_VST2 MODULE
        Source/Vst2/Vst2Plugin.cpp Source/Vst2/Vst2Gui.cpp Source/Vst2/Vst2Gui.h
        Source/Vst2/vst2_abi.h Source/TrioUi.h Source/ParamTable.h Source/Dsp.h)
    set_target_properties(MGA_Processador_VST2 PROPERTIES
        OUTPUT_NAME "MGA Processador" PREFIX ""
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/vst2"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/vst2")
    if(WIN32)
        set_target_properties(MGA_Processador_VST2 PROPERTIES SUFFIX ".dll")
        target_link_libraries(MGA_Processador_VST2 PRIVATE user32 gdi32 gdiplus ole32 crypt32)
    endif()
    if(MSVC)
        target_compile_options(MGA_Processador_VST2 PRIVATE /W3 /fp:fast /O2 /utf-8)
        target_link_options(MGA_Processador_VST2 PRIVATE /DEBUG:NONE)
    endif()

    if(WIN32 AND MGA_PROCESSADOR_BUILD_TESTS)
        add_executable(MGA_Processador_VST2IdentityHostTest tests/Vst2IdentityHostTest.cpp)
        target_include_directories(MGA_Processador_VST2IdentityHostTest PRIVATE Source/Vst2)
        add_test(NAME MGA_Processador_VST2_HostIdentity
            COMMAND MGA_Processador_VST2IdentityHostTest "$<TARGET_FILE:MGA_Processador_VST2>")
    endif()
endif()

if(MGA_PROCESSADOR_BUILD_VST3)
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)

    juce_add_plugin(MGA_Processador
        COMPANY_NAME "MGA"
        PLUGIN_MANUFACTURER_CODE MGAA
        PLUGIN_CODE MGAP
        FORMATS VST3 Standalone
        PRODUCT_NAME "MGA Processador"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE)

    target_sources(MGA_Processador PRIVATE
        Source/Dsp.h Source/ParamTable.h Source/TrioUi.h
        Source/PluginProcessor.h Source/PluginProcessor.cpp
        Source/PluginEditor.h Source/PluginEditor.cpp)

    target_compile_options(MGA_Processador PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    target_compile_definitions(MGA_Processador PUBLIC
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)

    target_link_libraries(MGA_Processador
        PRIVATE juce::juce_audio_utils juce::juce_audio_processors
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

    if(WIN32 AND MGA_PROCESSADOR_BUILD_TESTS)
        add_executable(MGA_Processador_VST3IdentityHostTest tests/Vst3IdentityHostTest.cpp)
        target_compile_definitions(MGA_Processador_VST3IdentityHostTest PRIVATE
            JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
        target_link_libraries(MGA_Processador_VST3IdentityHostTest PRIVATE
            juce::juce_audio_processors
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    endif()
endif()
