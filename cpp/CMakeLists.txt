# Trafo JA - plugin VST3, pruebas e identificacion de parametros
#
# La forma facil es ..\compilar.bat. A mano, desde esta carpeta:
#   cmake -B C:/compilacion/trafo -DJUCE_RUTA="C:/ruta/a/JUCE"
#   cmake --build C:/compilacion/trafo --config Release
# La carpeta de -B no puede tener enies ni tildes: falla una herramienta de JUCE.
cmake_minimum_required(VERSION 3.22)
project(TrafoJA VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(JUCE_RUTA "${CMAKE_CURRENT_SOURCE_DIR}/../JUCE" CACHE PATH "Carpeta de JUCE 8")
option(TRAFO_PLUGIN  "Compilar el plugin VST3" ON)
option(TRAFO_PRUEBAS "Compilar las pruebas y la identificacion" ON)

if(MSVC)
    add_compile_options(/utf-8)
    # las librerias de Microsoft van dentro del plugin: no hay que instalar nada mas
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# ------------------------------------------------------------ nucleo (solo cabeceras)
add_library(trafo_nucleo INTERFACE)
target_include_directories(trafo_nucleo INTERFACE nucleo)

if(TRAFO_PRUEBAS)
    find_package(Threads REQUIRED)
    add_executable(prueba_nucleo pruebas/prueba_nucleo.cpp)
    target_link_libraries(prueba_nucleo PRIVATE trafo_nucleo)
    add_executable(identificar identificacion/identificar.cpp)
    target_link_libraries(identificar PRIVATE trafo_nucleo Threads::Threads)
endif()

# ------------------------------------------------------------ plugin
if(TRAFO_PLUGIN)
    if(NOT EXISTS "${JUCE_RUTA}/CMakeLists.txt")
        message(FATAL_ERROR "No encuentro JUCE en '${JUCE_RUTA}'. Usa compilar.bat \"C:/ruta/a/JUCE\", "
                            "o -DTRAFO_PLUGIN=OFF para compilar solo las pruebas del nucleo.")
    endif()
    add_subdirectory("${JUCE_RUTA}" juce EXCLUDE_FROM_ALL)

    juce_add_plugin(TrafoJA
        PRODUCT_NAME              "Trafo JA"
        COMPANY_NAME              "Trafo JA"
        BUNDLE_ID                 com.trafoja.plugin
        PLUGIN_MANUFACTURER_CODE  Trja
        PLUGIN_CODE               Tja1
        FORMATS                   VST3
        IS_SYNTH                  FALSE
        NEEDS_MIDI_INPUT          FALSE
        NEEDS_MIDI_OUTPUT         FALSE
        VST3_CATEGORIES           Fx Distortion
        COPY_PLUGIN_AFTER_BUILD   FALSE)

    target_sources(TrafoJA PRIVATE
        plugin/Source/Procesador.cpp
        plugin/Source/Editor.cpp)
    target_compile_definitions(TrafoJA PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_REPORT_APP_USAGE=0)
    target_link_libraries(TrafoJA
        PRIVATE
            trafo_nucleo
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)

    if(TRAFO_PRUEBAS)
        # carga el .vst3 ya compilado, como lo haria un programa de audio
        juce_add_console_app(prueba_vst3 PRODUCT_NAME "prueba_vst3")
        target_sources(prueba_vst3 PRIVATE pruebas/prueba_vst3.cpp)
        target_compile_definitions(prueba_vst3 PRIVATE
            JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
        target_link_libraries(prueba_vst3 PRIVATE
            trafo_nucleo juce::juce_audio_processors juce::juce_dsp
            juce::juce_recommended_config_flags)
    endif()
endif()
