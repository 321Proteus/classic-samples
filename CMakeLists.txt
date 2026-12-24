cmake_minimum_required(VERSION 3.25)

# The MSVC runtime inside the binary, as most plugins ship it
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded" CACHE STRING "")

project(classic-samples VERSION 1.0.0 LANGUAGES C CXX)

option(SAMPLES_LTO "Optimize across source files (/GL and /LTCG)" OFF)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (MSVC)
    add_compile_options(/Zi /EHsc)
endif()

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.15
    GIT_SHALLOW ON
)
FetchContent_MakeAvailable(JUCE)

# Release code, but with the names of all functions next to it
function(add_sample target name)
    if (SAMPLES_LTO)
        target_link_libraries(${target} PRIVATE juce::juce_recommended_lto_flags)
    endif()
    if (MSVC)
        set(map "${CMAKE_BINARY_DIR}/${name}.map")
        # /DEBUG turns off /OPT:REF and /OPT:ICF: releases have them
        target_link_options(${target} PRIVATE
            /DEBUG /OPT:REF /OPT:ICF /INCREMENTAL:NO "/MAP:${map}")
        install(FILES "${map}" DESTINATION . COMPONENT samples)
        install(FILES $<TARGET_PDB_FILE:${target}> DESTINATION . COMPONENT samples RENAME ${name}.pdb)
    endif()
    install(PROGRAMS $<TARGET_FILE:${target}> DESTINATION . COMPONENT samples
        RENAME ${name}$<IF:$<PLATFORM_ID:Windows>,.dll,.bin>)
endfunction()

# Small cases that are easy to get wrong
add_library(traps SHARED src/traps.cpp)
add_sample(traps traps)

# A real plugin, with about a thousand polymorphic classes
juce_add_plugin(Plugin
    PRODUCT_NAME "Classic Sample"
    COMPANY_NAME "Classic"
    PLUGIN_MANUFACTURER_CODE Clsc
    PLUGIN_CODE Smp1
    FORMATS VST3
    IS_SYNTH FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_AUTO_MANIFEST FALSE)

target_sources(Plugin PRIVATE src/plugin.cpp)
target_compile_definitions(Plugin PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Plugin
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags)
if (SAMPLES_LTO)
    target_link_libraries(Plugin PUBLIC juce::juce_recommended_lto_flags)
endif()
add_sample(Plugin_VST3 plugin)
