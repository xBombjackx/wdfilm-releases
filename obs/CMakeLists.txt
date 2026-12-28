# Standalone GPL-2.0-or-later OBS Studio GPU Video Effect Filter (wdfilm-obs)
# Links ZERO proprietary wdfilm_core / wdfilm_engine / LibRaw / Dawn code.
# Can be built either standalone (`cmake -S obs -B build-obs`) or as a subdirectory of wdfilm.

cmake_minimum_required(VERSION 3.24)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS deployment target")
    endif()
    project(wdfilm_obs VERSION 2.0.0 LANGUAGES C CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

if(NOT TARGET stb_headers)
    include(FetchContent)
    FetchContent_Declare(
        stb
        GIT_REPOSITORY https://github.com/nothings/stb.git
        GIT_TAG        21866938dc8288aec83f31bb02e655a0d3847cd7
    )
    FetchContent_MakeAvailable(stb)
    add_library(stb_headers INTERFACE)
    target_include_directories(stb_headers INTERFACE "${stb_SOURCE_DIR}")
endif()

if(NOT TARGET libobs_import)
    include(FetchContent)
    set(WDFILM_OBS_STUDIO_TAG "32.0.1" CACHE STRING "OBS Studio git tag for libobs headers")
    FetchContent_Declare(
        obs_studio_src
        GIT_REPOSITORY https://github.com/obsproject/obs-studio.git
        GIT_TAG        "${WDFILM_OBS_STUDIO_TAG}"
        GIT_SHALLOW    TRUE
        SOURCE_SUBDIR  __no_cmakelists__
    )
    FetchContent_MakeAvailable(obs_studio_src)

    set(_WDFILM_OBS_SIMDE_INCLUDE_DIR "")
    if(NOT (WIN32 AND (MSVC OR MINGW)))
        FetchContent_Declare(
            simde_src
            GIT_REPOSITORY https://github.com/simd-everywhere/simde.git
            GIT_TAG        v0.8.2
            GIT_SHALLOW    TRUE
            SOURCE_SUBDIR  __no_cmakelists__
        )
        FetchContent_MakeAvailable(simde_src)
        set(_WDFILM_OBS_SIMDE_INCLUDE_DIR "${simde_src_SOURCE_DIR}")
    endif()

    set(WDFILM_OBS_GEN_DIR "${CMAKE_BINARY_DIR}/generated/libobs")
    file(MAKE_DIRECTORY "${WDFILM_OBS_GEN_DIR}")
    file(WRITE "${WDFILM_OBS_GEN_DIR}/obsconfig.h"
"#pragma once\n"
"#ifndef OBS_VERSION\n"
"#define OBS_VERSION \"${WDFILM_OBS_STUDIO_TAG}\"\n"
"#endif\n"
"#ifndef OBS_DATA_PATH\n"
"#define OBS_DATA_PATH \"../../data\"\n"
"#endif\n"
"#ifndef OBS_INSTALL_PREFIX\n"
"#define OBS_INSTALL_PREFIX \"\"\n"
"#endif\n"
"#ifndef OBS_PLUGIN_DESTINATION\n"
"#define OBS_PLUGIN_DESTINATION \"obs-plugins/64bit\"\n"
"#endif\n"
"#ifndef OBS_RELATIVE_PREFIX\n"
"#define OBS_RELATIVE_PREFIX \"../../\"\n"
"#endif\n"
    )

    add_library(libobs_headers INTERFACE)
    target_include_directories(libobs_headers INTERFACE
        "${obs_studio_src_SOURCE_DIR}/libobs"
        "${WDFILM_OBS_GEN_DIR}"
        ${_WDFILM_OBS_SIMDE_INCLUDE_DIR}
    )

    if(WIN32 AND MSVC)
        set(WDFILM_OBS_DEF "${CMAKE_CURRENT_SOURCE_DIR}/obs.def")
        set(WDFILM_OBS_IMPORT_LIB "${WDFILM_OBS_GEN_DIR}/obs.lib")

        set(_WDFILM_LIB_EXE "${CMAKE_AR}")
        if(NOT _WDFILM_LIB_EXE)
            get_filename_component(_WDFILM_MSVC_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
            find_program(_WDFILM_LIB_EXE NAMES lib.exe HINTS "${_WDFILM_MSVC_DIR}")
        endif()
        if(NOT _WDFILM_LIB_EXE)
            set(_WDFILM_LIB_EXE "lib.exe")
        endif()

        add_custom_command(
            OUTPUT "${WDFILM_OBS_IMPORT_LIB}"
            COMMAND "${_WDFILM_LIB_EXE}" /nologo "/def:${WDFILM_OBS_DEF}" "/out:${WDFILM_OBS_IMPORT_LIB}" /machine:x64
            DEPENDS "${WDFILM_OBS_DEF}"
            COMMENT "Generating libobs x64 import library (obs.lib) from obs.def"
            VERBATIM
        )
        add_custom_target(wdfilm_obs_import_lib DEPENDS "${WDFILM_OBS_IMPORT_LIB}")

        add_library(libobs_import INTERFACE)
        add_dependencies(libobs_import wdfilm_obs_import_lib)
        target_link_libraries(libobs_import INTERFACE libobs_headers "${WDFILM_OBS_IMPORT_LIB}")
    else()
        add_library(libobs_import INTERFACE)
        target_link_libraries(libobs_import INTERFACE libobs_headers)
    endif()
endif()

add_library(wdfilm_obs_lut_loader STATIC
    src/wdfilm_obs_lut_loader.cpp
)

target_include_directories(wdfilm_obs_lut_loader PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(wdfilm_obs_lut_loader PRIVATE
    stb_headers
)

if(MSVC)
    target_compile_definitions(wdfilm_obs_lut_loader PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
    target_compile_options(wdfilm_obs_lut_loader PRIVATE /W3 /permissive- /EHsc)
endif()

add_library(wdfilm_obs MODULE
    src/wdfilm_obs_plugin.cpp
)

target_link_libraries(wdfilm_obs PRIVATE
    wdfilm_obs_lut_loader
    libobs_import
)

if(APPLE)
    set(WDFILM_OBS_BUNDLE_ROOT "${CMAKE_BINARY_DIR}/wdfilm-obs.plugin")
    set(WDFILM_OBS_BIN_DIR "${WDFILM_OBS_BUNDLE_ROOT}/Contents/MacOS")
    set(WDFILM_OBS_DATA_DIR "${WDFILM_OBS_BUNDLE_ROOT}/Contents/Resources")
else()
    set(WDFILM_OBS_BUNDLE_ROOT "${CMAKE_BINARY_DIR}/wdfilm-obs")
    set(WDFILM_OBS_BIN_DIR "${WDFILM_OBS_BUNDLE_ROOT}/bin/64bit")
    set(WDFILM_OBS_DATA_DIR "${WDFILM_OBS_BUNDLE_ROOT}/data")
endif()
set(WDFILM_OBS_STOCKS_DIR "${WDFILM_OBS_DATA_DIR}/stocks")

set_target_properties(wdfilm_obs PROPERTIES
    PREFIX ""
    OUTPUT_NAME "wdfilm-obs"
    LIBRARY_OUTPUT_DIRECTORY "${WDFILM_OBS_BIN_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${WDFILM_OBS_BIN_DIR}"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${WDFILM_OBS_BIN_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${WDFILM_OBS_BIN_DIR}"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${WDFILM_OBS_BIN_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${WDFILM_OBS_BIN_DIR}"
    LIBRARY_OUTPUT_DIRECTORY_RELWITHDEBINFO "${WDFILM_OBS_BIN_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${WDFILM_OBS_BIN_DIR}"
    LIBRARY_OUTPUT_DIRECTORY_MINSIZEREL "${WDFILM_OBS_BIN_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "${WDFILM_OBS_BIN_DIR}"
)

if(APPLE)
    # OBS on macOS loads <module>.plugin/Contents/MacOS/<module> with empty extension (get_module_extension() == "")
    # and resolves libobs C symbols dynamically from the host OBS.app process.
    set_target_properties(wdfilm_obs PROPERTIES SUFFIX "")
    target_link_options(wdfilm_obs PRIVATE "-Wl,-undefined,dynamic_lookup")

    set(WDFILM_OBS_PLIST_VERSION "${PROJECT_VERSION}")
    if(NOT WDFILM_OBS_PLIST_VERSION)
        set(WDFILM_OBS_PLIST_VERSION "2.0.0")
    endif()
    set(WDFILM_OBS_MACOS_MIN_VERSION "${CMAKE_OSX_DEPLOYMENT_TARGET}")
    if(NOT WDFILM_OBS_MACOS_MIN_VERSION)
        set(WDFILM_OBS_MACOS_MIN_VERSION "12.0")
    endif()
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in"
        "${WDFILM_OBS_BUNDLE_ROOT}/Contents/Info.plist"
        @ONLY
    )
elseif(MSVC)
    target_compile_definitions(wdfilm_obs PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
    target_compile_options(wdfilm_obs PRIVATE /W3 /permissive- /EHsc)
endif()

# Stage data/wdfilm.effect and data/locale/en-US.ini into the OBS plugin bundle
set(WDFILM_OBS_STAGED_EFFECT "${WDFILM_OBS_DATA_DIR}/wdfilm.effect")
set(WDFILM_OBS_STAGED_LOCALE "${WDFILM_OBS_DATA_DIR}/locale/en-US.ini")
add_custom_command(
    OUTPUT "${WDFILM_OBS_STAGED_EFFECT}" "${WDFILM_OBS_STAGED_LOCALE}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${WDFILM_OBS_DATA_DIR}/locale"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/data/wdfilm.effect"
        "${WDFILM_OBS_STAGED_EFFECT}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/data/locale/en-US.ini"
        "${WDFILM_OBS_STAGED_LOCALE}"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/data/wdfilm.effect"
        "${CMAKE_CURRENT_SOURCE_DIR}/data/locale/en-US.ini"
    COMMENT "Staging wdfilm-obs plugin data files (wdfilm.effect, en-US.ini)"
)
add_custom_target(wdfilm_obs_data ALL DEPENDS "${WDFILM_OBS_STAGED_EFFECT}" "${WDFILM_OBS_STAGED_LOCALE}")

set(WDFILM_OBS_MANIFEST_FILE "${WDFILM_OBS_STOCKS_DIR}/manifest.tsv")
set(WDFILM_HOST_CLI_EXE "" CACHE FILEPATH "Optional host-runnable wdfilm_cli executable for cross-architecture OBS stock baking")
if(WDFILM_HOST_CLI_EXE AND EXISTS "${WDFILM_HOST_CLI_EXE}")
    file(GLOB WDFILM_PRESET_JSON_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/presets/*.json")
    add_custom_command(
        OUTPUT "${WDFILM_OBS_MANIFEST_FILE}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${WDFILM_OBS_STOCKS_DIR}"
        COMMAND "${WDFILM_HOST_CLI_EXE}" --export-obs-pack "${WDFILM_OBS_STOCKS_DIR}"
        DEPENDS "${WDFILM_HOST_CLI_EXE}" ${WDFILM_PRESET_JSON_FILES}
        COMMENT "Pre-baking 35 16-bit OBS stock LUT PNGs and manifest.tsv via host wdfilm_cli"
        VERBATIM
    )
    add_custom_target(wdfilm_obs_stocks ALL DEPENDS "${WDFILM_OBS_MANIFEST_FILE}")
elseif(TARGET wdfilm_cli)
    # Pre-bake the 35 stock LUT PNGs + manifest.tsv at build time via wdfilm_cli (pure CPU, no GPU required)
    file(GLOB WDFILM_PRESET_JSON_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/presets/*.json")
    add_custom_command(
        OUTPUT "${WDFILM_OBS_MANIFEST_FILE}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${WDFILM_OBS_STOCKS_DIR}"
        COMMAND "$<TARGET_FILE:wdfilm_cli>" --export-obs-pack "${WDFILM_OBS_STOCKS_DIR}"
        DEPENDS wdfilm_cli ${WDFILM_PRESET_JSON_FILES}
        COMMENT "Pre-baking 35 16-bit OBS stock LUT PNGs and manifest.tsv"
        VERBATIM
    )
    add_custom_target(wdfilm_obs_stocks ALL DEPENDS "${WDFILM_OBS_MANIFEST_FILE}")
else()
    # Standalone GPL-2.0 build: stage pre-baked stock LUT pack if co-located or supplied via WDFILM_OBS_PREBAKED_STOCKS_DIR
    set(WDFILM_OBS_PREBAKED_STOCKS_DIR "" CACHE PATH "Path to pre-baked OBS data/stocks folder (manifest.tsv + *.png)")
    set(_WDFILM_FOUND_STOCKS_DIR "")
    foreach(_cand
        "${WDFILM_OBS_PREBAKED_STOCKS_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/data/stocks"
        "${CMAKE_CURRENT_SOURCE_DIR}/../wdfilm-obs.plugin/Contents/Resources/stocks"
        "${CMAKE_CURRENT_SOURCE_DIR}/../build/wdfilm-obs.plugin/Contents/Resources/stocks"
        "${CMAKE_CURRENT_SOURCE_DIR}/../wdfilm-obs/data/stocks"
        "${CMAKE_CURRENT_SOURCE_DIR}/../build/wdfilm-obs/data/stocks"
    )
        if(_cand AND EXISTS "${_cand}/manifest.tsv")
            set(_WDFILM_FOUND_STOCKS_DIR "${_cand}")
            break()
        endif()
    endforeach()

    if(_WDFILM_FOUND_STOCKS_DIR)
        message(STATUS "[wdfilm-obs] Staging pre-baked stock LUT assets from ${_WDFILM_FOUND_STOCKS_DIR}")
        add_custom_command(
            OUTPUT "${WDFILM_OBS_MANIFEST_FILE}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${WDFILM_OBS_STOCKS_DIR}"
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${_WDFILM_FOUND_STOCKS_DIR}" "${WDFILM_OBS_STOCKS_DIR}"
            DEPENDS "${_WDFILM_FOUND_STOCKS_DIR}/manifest.tsv"
            COMMENT "Staging pre-baked OBS stock LUT PNGs and manifest.tsv"
            VERBATIM
        )
        add_custom_target(wdfilm_obs_stocks ALL DEPENDS "${WDFILM_OBS_MANIFEST_FILE}")
    else()
        message(STATUS "[wdfilm-obs] No pre-baked stock pack found; creating empty data/stocks directory (pass -DWDFILM_OBS_PREBAKED_STOCKS_DIR=<dir> to bundle stocks)")
        add_custom_target(wdfilm_obs_stocks ALL
            COMMAND ${CMAKE_COMMAND} -E make_directory "${WDFILM_OBS_STOCKS_DIR}"
            COMMENT "Ensuring wdfilm-obs data/stocks directory exists"
            VERBATIM
        )
    endif()
endif()

add_dependencies(wdfilm_obs wdfilm_obs_data wdfilm_obs_stocks)

if(APPLE)
    find_program(_WDFILM_OBS_CODESIGN_EXE NAMES codesign)
    if(_WDFILM_OBS_CODESIGN_EXE)
        add_custom_command(TARGET wdfilm_obs POST_BUILD
            COMMAND "${_WDFILM_OBS_CODESIGN_EXE}" --force --sign - "$<TARGET_FILE:wdfilm_obs>"
            COMMAND "${_WDFILM_OBS_CODESIGN_EXE}" --force --sign - "${WDFILM_OBS_BUNDLE_ROOT}"
            VERBATIM
        )
    endif()
endif()

if(NOT CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    if(WIN32)
        set(WDFILM_OBS_BUNDLE_BINARY "${WDFILM_OBS_BIN_DIR}/wdfilm-obs.dll" PARENT_SCOPE)
    elseif(APPLE)
        set(WDFILM_OBS_BUNDLE_BINARY "${WDFILM_OBS_BIN_DIR}/wdfilm-obs" PARENT_SCOPE)
    else()
        set(WDFILM_OBS_BUNDLE_BINARY "${WDFILM_OBS_BIN_DIR}/wdfilm-obs.so" PARENT_SCOPE)
    endif()
    set(WDFILM_OBS_EFFECT_FILE "${WDFILM_OBS_DATA_DIR}/wdfilm.effect" PARENT_SCOPE)
    set(WDFILM_OBS_STOCKS_DIR "${WDFILM_OBS_STOCKS_DIR}" PARENT_SCOPE)
endif()
