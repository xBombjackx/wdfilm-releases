# Standalone GPL-2.0-or-later OBS Studio GPU Video Effect Filter (wdfilm-obs)
# Links ZERO proprietary wdfilm_core / wdfilm_engine / LibRaw / Dawn code.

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

set(WDFILM_OBS_BUNDLE_ROOT "${CMAKE_BINARY_DIR}/wdfilm-obs")
set(WDFILM_OBS_BIN_DIR "${WDFILM_OBS_BUNDLE_ROOT}/bin/64bit")
set(WDFILM_OBS_DATA_DIR "${WDFILM_OBS_BUNDLE_ROOT}/data")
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
)

if(MSVC)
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

# Pre-bake the 29 stock LUT PNGs + manifest.tsv at build time via wdfilm_cli (pure CPU, no GPU required)
file(GLOB WDFILM_PRESET_JSON_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/presets/*.json")
set(WDFILM_OBS_MANIFEST_FILE "${WDFILM_OBS_STOCKS_DIR}/manifest.tsv")
add_custom_command(
    OUTPUT "${WDFILM_OBS_MANIFEST_FILE}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${WDFILM_OBS_STOCKS_DIR}"
    COMMAND "$<TARGET_FILE:wdfilm_cli>" --export-obs-pack "${WDFILM_OBS_STOCKS_DIR}"
    DEPENDS wdfilm_cli ${WDFILM_PRESET_JSON_FILES}
    COMMENT "Pre-baking 29 16-bit OBS stock LUT PNGs and manifest.tsv"
    VERBATIM
)
add_custom_target(wdfilm_obs_stocks ALL DEPENDS "${WDFILM_OBS_MANIFEST_FILE}")

add_dependencies(wdfilm_obs wdfilm_obs_data wdfilm_obs_stocks)

set(WDFILM_OBS_BUNDLE_BINARY "${WDFILM_OBS_BIN_DIR}/wdfilm-obs.dll" PARENT_SCOPE)
set(WDFILM_OBS_EFFECT_FILE "${WDFILM_OBS_DATA_DIR}/wdfilm.effect" PARENT_SCOPE)
set(WDFILM_OBS_STOCKS_DIR "${WDFILM_OBS_STOCKS_DIR}" PARENT_SCOPE)
