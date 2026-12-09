cmake_minimum_required(VERSION 3.22)
project(OptiPCxStudio VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(OPTIPCX_BUILD_APP   "Compilar o aplicativo (JUCE)" ON)
option(OPTIPCX_BUILD_TESTS "Compilar os testes do nucleo (sem JUCE)" OFF)

# ------------------------------------------------------------ testes do nucleo (apenas biblioteca padrao)
if(OPTIPCX_BUILD_TESTS)
    enable_testing()
    foreach(t test_core test_chain)
        add_executable(${t} tests/${t}.cpp)
        add_test(NAME ${t} COMMAND ${t})
    endforeach()
endif()

# ------------------------------------------------------------ aplicativo
if(OPTIPCX_BUILD_APP)
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)

    juce_add_gui_app(OptiPCxStudio
        PRODUCT_NAME "OptiPCx Studio"
        COMPANY_NAME "OptiPCx"
        VERSION 0.1.0)

    target_sources(OptiPCxStudio PRIVATE
        app/Main.cpp app/AppCore.cpp app/AppCore.h app/StreamWorker.cpp app/StreamWorker.h app/Ui.h
        core/Dsp.h core/ParamTable.h core/TrioUi.h core/Chain.h core/Mpx.h core/Rds.h core/DelayLine.h core/Resampler.h core/Encoders.h core/StreamProto.h)

    target_compile_definitions(OptiPCxStudio PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_OGGVORBIS=1 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_FLAC=1
        JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_REPORT_APP_USAGE=0)
    target_compile_options(OptiPCxStudio PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

    # Codecs opcionais (instalados pelo vcpkg no CI). Sem eles, o app compila e usa apenas Ogg Vorbis.
    find_package(unofficial-mp3lame CONFIG QUIET)
    if(TARGET unofficial::mp3lame::mp3lame)
        message(STATUS "MP3 (LAME) habilitado")
        target_compile_definitions(OptiPCxStudio PRIVATE OPTIPCX_HAVE_LAME=1)
        target_link_libraries(OptiPCxStudio PRIVATE unofficial::mp3lame::mp3lame)
    endif()
    find_package(FDK-AAC CONFIG QUIET)
    if(TARGET FDK-AAC::fdk-aac)
        message(STATUS "AAC (FDK-AAC) habilitado")
        target_compile_definitions(OptiPCxStudio PRIVATE OPTIPCX_HAVE_FDK=1)
        target_link_libraries(OptiPCxStudio PRIVATE FDK-AAC::fdk-aac)
    endif()

    target_link_libraries(OptiPCxStudio
        PRIVATE juce::juce_audio_utils juce::juce_audio_formats juce::juce_audio_devices juce::juce_data_structures juce::juce_gui_basics
        PUBLIC  juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
