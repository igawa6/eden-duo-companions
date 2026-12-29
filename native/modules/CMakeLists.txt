# SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.22)
project(eden-dsmod-native-modules LANGUAGES CXX)

if(ANDROID AND NOT ANDROID_STL STREQUAL "c++_static")
    message(FATAL_ERROR "Native DSMod modules must use -DANDROID_STL=c++_static")
endif()

# Farming Simulator Nintendo Switch Edition: accepted-A private desktop development slice.
# Reuse the companion DDS decoder; the game's SDF font is rasterised in its page compositor.
set(FARMING_SIMULATOR_SOURCES farming_simulator_assets.cpp farming_simulator_font.cpp
    farming_simulator_view.cpp farming_simulator_animals.cpp farming_simulator_shop_views.cpp
    p5r_romfs_assets.cpp)
set(FARMING_SIMULATOR_READER)
set(FARMING_SIMULATOR_DEFINITIONS)
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/farming_simulator_reader.cpp")
    list(APPEND FARMING_SIMULATOR_READER farming_simulator_reader.cpp)
    list(APPEND FARMING_SIMULATOR_DEFINITIONS FARMING_SIMULATOR_HAS_READER=1)
endif()
# Declared after dsmod_add_module below.

# This directory is intentionally usable as an independent CMake source tree. Android packages
# build it outside Gradle's .cxx tree, so the resulting title module is never auto-packaged into
# the generic Eden APK.
set(EDEN_SOURCE_ROOT "" CACHE PATH "Compatible Eden Duo checkout (v1.1.0 or its SDK-compatible successor)")
if(NOT IS_ABSOLUTE "${EDEN_SOURCE_ROOT}")
    message(FATAL_ERROR "Set -DEDEN_SOURCE_ROOT=/absolute/path/to/eden-duo; see native/README.md")
endif()
foreach(header IN ITEMS dsmod_module_abi.h dsmod_module_extensions.h modules/dsmod_module_sdk.h)
    if(NOT EXISTS "${EDEN_SOURCE_ROOT}/src/core/mods/${header}")
        message(FATAL_ERROR "Eden Duo SDK header missing: ${header}")
    endif()
endforeach()
set(EDEN_CPM_CACHE "${EDEN_SOURCE_ROOT}/.cache/cpm" CACHE PATH
    "Eden CPM cache containing header-only module dependencies")

option(EDEN_MPR_STANDALONE "Configure only the Metroid Prime Remastered module" OFF)
if(NOT EDEN_MPR_STANDALONE)
    find_path(EDEN_FMT_INCLUDE_DIR fmt/format.h
        HINTS "${EDEN_CPM_CACHE}/fmt/12.1.0/include"
        NO_CMAKE_FIND_ROOT_PATH REQUIRED)
    find_path(EDEN_NLOHMANN_JSON_INCLUDE_DIR nlohmann/json.hpp
        HINTS "${EDEN_CPM_CACHE}/nlohmann_json/v3.12.0/include"
        NO_CMAKE_FIND_ROOT_PATH REQUIRED)
endif()

# dsmod_add_module(<target> TITLE <title id> SOURCES <file>... EXPORTS <symbol>...
#                  [EXCLUDE_FROM_ALL] [INCLUDE_DIRECTORIES <dir>...] [COMPILE_DEFINITIONS <def>...])
# One title module: <title id>.so with hidden visibility, C++20, the ABI headers and the module
# SDK. EXPORTS is the complete dynamic symbol list; the version script generated from it hides
# everything else (local: *), so a getter defined in the source but not listed stays private.
function(dsmod_add_module target)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "EXCLUDE_FROM_ALL" "TITLE"
        "SOURCES;EXPORTS;INCLUDE_DIRECTORIES;COMPILE_DEFINITIONS")
    if(NOT ARG_TITLE OR NOT ARG_SOURCES OR NOT ARG_EXPORTS OR ARG_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "dsmod_add_module(${target}): TITLE, SOURCES and EXPORTS are required "
            "(unparsed: ${ARG_UNPARSED_ARGUMENTS})")
    endif()
    set(exclude)
    if(ARG_EXCLUDE_FROM_ALL)
        set(exclude EXCLUDE_FROM_ALL)
    endif()
    add_library(${target} SHARED ${exclude}
        ${ARG_SOURCES}
        "${EDEN_SOURCE_ROOT}/src/core/mods/modules/dsmod_module_sdk.h"
        "${EDEN_SOURCE_ROOT}/src/core/mods/dsmod_module_abi.h"
        "${EDEN_SOURCE_ROOT}/src/core/mods/dsmod_module_extensions.h")
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${EDEN_SOURCE_ROOT}/src"
        ${ARG_INCLUDE_DIRECTORIES})
    if(ARG_COMPILE_DEFINITIONS)
        target_compile_definitions(${target} PRIVATE ${ARG_COMPILE_DEFINITIONS})
    endif()
    set_target_properties(${target} PROPERTIES
        PREFIX ""
        OUTPUT_NAME "${ARG_TITLE}"
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON)
    if(UNIX AND NOT APPLE)
        set(script "{\n    global:\n")
        foreach(symbol IN LISTS ARG_EXPORTS)
            string(APPEND script "        ${symbol};\n")
        endforeach()
        string(APPEND script "    local:\n        *;\n};\n")
        set(script_file "${CMAKE_CURRENT_BINARY_DIR}/${target}.exports")
        file(GENERATE OUTPUT "${script_file}" CONTENT "${script}")
        target_link_options(${target} PRIVATE
            "-Wl,--no-undefined"
            "-Wl,--version-script=${script_file}")
        set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${script_file}")
    endif()
    if(ANDROID)
        target_link_options(${target} PRIVATE "-Wl,--exclude-libs,ALL")
    endif()
endfunction()

option(BUILD_TESTING "Build companion test executables" OFF)
include(CTest)

# Persona 3 Portable (base game build): camp menu, battle, Tartarus map, dialogue and native-menu drives.
dsmod_add_module(dsmod-p3p EXCLUDE_FROM_ALL
    TITLE 0100DCD01525A000
    SOURCES 0100DCD01525A000.cpp p3p_reader.h p3p_pins.inc p3p_font.h p3p_art.h p3p_map.h p3p_help.h p3p_talk.h p3p_drive.h p5r_font.h
        p5r_romfs_assets.cpp p5r_romfs_assets.h
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions
    INCLUDE_DIRECTORIES "${EDEN_FMT_INCLUDE_DIR}" "${EDEN_NLOHMANN_JSON_INCLUDE_DIR}"
    COMPILE_DEFINITIONS FMT_HEADER_ONLY=1)
option(EDEN_P3P_STANDALONE "Configure only the P3P development module" OFF)
if(NOT ANDROID)
    if(BUILD_TESTING)
        add_executable(p3p-module-test p3p_module_test.cpp)
        add_test(NAME dsmod-p3p COMMAND p3p-module-test)
    else()
        add_executable(p3p-module-test EXCLUDE_FROM_ALL p3p_module_test.cpp)
    endif()
    target_compile_features(p3p-module-test PRIVATE cxx_std_20)
    target_include_directories(p3p-module-test PRIVATE "${EDEN_SOURCE_ROOT}/src")
    target_link_libraries(p3p-module-test PRIVATE dsmod-p3p)
endif()
if(EDEN_P3P_STANDALONE)
    return()
endif()

# Metroid Dread romfs access + Mercury reflection reader (asset-free package: map data from the
# user's own .bmmap/.brfld). dread_rfl_types.inc is generated by tools/gen_dread_rfl_types.py.
set(DREAD_ROMFS_SOURCES dread_romfs.cpp dread_romfs.h dread_rfl.cpp dread_rfl.h dread_rfl_types.inc)
# The map generator: the package's map data (areas JSON + geometry blobs) rebuilt from romfs.
set(DREAD_MAPGEN_SOURCES dread_mapgen.cpp dread_mapgen.h dread_mapgen_util.cpp dread_mapgen_util.h
    dread_maproom.cpp dread_maproom.h)
# The generator reproduces the Python bakers' double arithmetic bit for bit: no fused multiply-add
# contraction (clang contracts a*b+c within an expression by default on arm64).
set_source_files_properties(dread_mapgen.cpp dread_mapgen_util.cpp dread_maproom.cpp
    PROPERTIES COMPILE_OPTIONS -ffp-contract=off)

# Metroid Dread. get_font_extensions is exported, so the host decodes the package font (MFNT)
# with this module's DecodeFont and the runtime's in-core ParseMfnt runs only as the fallback.
# Dread modules built before the font extension existed export get_module alone and rely on that
# fallback. Both decoders give identical FontMetrics for every MFNT font in the game.
dsmod_add_module(dsmod-dread EXCLUDE_FROM_ALL
    TITLE 010093801237C000
    SOURCES 010093801237C000.cpp ${DREAD_ROMFS_SOURCES} ${DREAD_MAPGEN_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions
        eden_dsmod_get_data_extensions
    INCLUDE_DIRECTORIES "${EDEN_FMT_INCLUDE_DIR}" "${EDEN_NLOHMANN_JSON_INCLUDE_DIR}"
    COMPILE_DEFINITIONS FMT_HEADER_ONLY=1)

# Metroid Prime Remastered 1.0.0: live status, Inventory and Log Book readers, plus a map and
# selector art decoded from the player's own PAK files. mpr_pak_paths.inc contains paths only.
dsmod_add_module(dsmod-mpr EXCLUDE_FROM_ALL
    TITLE 010012101468C000
    SOURCES 010012101468C000.cpp mpr_pak_paths.inc
        "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
# Module table, exact build gate and a start with no game files, linked against the built module.
if(BUILD_TESTING AND NOT ANDROID)
    add_executable(mpr-module-test 010012101468C000_test.cpp)
    target_compile_features(mpr-module-test PRIVATE cxx_std_20)
    target_include_directories(mpr-module-test PRIVATE "${EDEN_SOURCE_ROOT}/src")
    target_compile_options(mpr-module-test PRIVATE -UNDEBUG)
    target_link_libraries(mpr-module-test PRIVATE dsmod-mpr)
    add_test(NAME dsmod-mpr COMMAND mpr-module-test)
endif()
if(EDEN_MPR_STANDALONE)
    return()
endif()

# MK8D: ABI glue (0100152000022000.cpp), the reader (mk8d_reader + its generated code pins:
# mk8d_pins.inc for 4.0.0, mk8d_pins401.inc for 4.0.1, mk8d_pins303.inc + mk8d_pins303_ctgp.inc for 3.0.3 and CTGP-DX), the
# asset side (mk8d_assets: romfs art, map cameras, message text, font advances) and the
# id -> name rules (mk8d_ids) and the rank table's card-swap animation (mk8d_anim, used by the glue).
set(MK8D_ASSET_SOURCES
    mk8d_assets.cpp
    mk8d_assets.h
    "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp")
set(MK8D_READER_SOURCES
    mk8d_reader.cpp
    mk8d_reader.h
    mk8d_pins.inc
    mk8d_pins401.inc
    mk8d_pins303.inc
    mk8d_pins303_ctgp.inc
    mk8d_ids.cpp
    mk8d_ids.h)
set(MK8D_ANIM_SOURCES
    mk8d_anim.cpp
    mk8d_anim.h)
set(MK8D_MODULE_SOURCES
    0100152000022000.cpp
    ${MK8D_READER_SOURCES}
    ${MK8D_ANIM_SOURCES}
    ${MK8D_ASSET_SOURCES})
# The minimap projection reproduces the game's float math; keep arm64 and x86-64 identical.
set_source_files_properties(mk8d_assets.cpp PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
dsmod_add_module(dsmod-mk8d EXCLUDE_FROM_ALL
    TITLE 0100152000022000
    SOURCES ${MK8D_MODULE_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_write_extensions
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")

# Crash Team Racing Nitro-Fueled 1.0.15: race reader (ranks, positions, track, laps, the live
# minimap widget) and pictures composed from the player's romfs (Alchemy igArchive/IGZ, raw LZMA,
# BC3 via the shared BC decoder, the game's bitmap fonts).
set(CTR_ASSET_SOURCES ctr_lzma.cpp ctr_lzma.h ctr_alchemy.cpp ctr_alchemy.h ctr_art.cpp ctr_art.h
    "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp")
dsmod_add_module(dsmod-ctr EXCLUDE_FROM_ALL
    TITLE 0100F9F00C696000
    SOURCES 0100F9F00C696000.cpp ctr_reader.cpp ctr_reader.h ${CTR_ASSET_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")

# Super Mario Bros. Wonder 1.2.1: read-only reader, globals resolved from accessor code, art
# decoded from the player's romfs (zstd -> SARC -> BNTX). zstd's decompressor is compiled in
# from the emulator's CPM cache (decoder only, no asm, so Linux and Android build the same code).
enable_language(C)
file(GLOB WONDER_ZSTD_LIB LIST_DIRECTORIES true "${EDEN_CPM_CACHE}/zstd/*/lib")
list(LENGTH WONDER_ZSTD_LIB zstd_count)
if(NOT zstd_count EQUAL 1)
    message(FATAL_ERROR "Expected one zstd source in ${EDEN_CPM_CACHE}/zstd; configure the compatible Eden Duo checkout first")
endif()
list(GET WONDER_ZSTD_LIB 0 WONDER_ZSTD_LIB)
set(WONDER_ZSTD_SOURCES
    "${WONDER_ZSTD_LIB}/common/entropy_common.c"
    "${WONDER_ZSTD_LIB}/common/error_private.c"
    "${WONDER_ZSTD_LIB}/common/fse_decompress.c"
    "${WONDER_ZSTD_LIB}/common/xxhash.c"
    "${WONDER_ZSTD_LIB}/common/zstd_common.c"
    "${WONDER_ZSTD_LIB}/decompress/huf_decompress.c"
    "${WONDER_ZSTD_LIB}/decompress/zstd_ddict.c"
    "${WONDER_ZSTD_LIB}/decompress/zstd_decompress.c"
    "${WONDER_ZSTD_LIB}/decompress/zstd_decompress_block.c")
set_source_files_properties(${WONDER_ZSTD_SOURCES} PROPERTIES
    COMPILE_DEFINITIONS "ZSTD_DISABLE_ASM=1;ZSTD_MULTITHREAD=0;XXH_NAMESPACE=WONDER_")
set(WONDER_ASSET_SOURCES
    wonder_assets.cpp
    wonder_assets.h
    wonder_catalog.cpp
    wonder_catalog.h
    wonder_font.cpp
    wonder_font.h
    wonder_glyphs.cpp
    wonder_glyphs.h
    third_party/stb_truetype.h
    "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
    ${WONDER_ZSTD_SOURCES})
dsmod_add_module(dsmod-wonder EXCLUDE_FROM_ALL
    TITLE 010015100B514000
    SOURCES 010015100B514000.cpp ${WONDER_ASSET_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder" "${WONDER_ZSTD_LIB}")
if (NOT ANDROID)
    add_executable(wonder-assets-tool EXCLUDE_FROM_ALL wonder_assets_tool.cpp ${WONDER_ASSET_SOURCES})
    target_compile_features(wonder-assets-tool PRIVATE cxx_std_20)
    target_include_directories(wonder-assets-tool PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${EDEN_SOURCE_ROOT}/src"
        "${EDEN_SOURCE_ROOT}/externals/bc_decoder" "${WONDER_ZSTD_LIB}")
    add_executable(wonder-font-tool EXCLUDE_FROM_ALL wonder_font_tool.cpp ${WONDER_ASSET_SOURCES})
    target_compile_features(wonder-font-tool PRIVATE cxx_std_20)
    target_include_directories(wonder-font-tool PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${EDEN_SOURCE_ROOT}/src"
        "${EDEN_SOURCE_ROOT}/externals/bc_decoder" "${WONDER_ZSTD_LIB}")
    add_executable(wonder-catalog-tool EXCLUDE_FROM_ALL wonder_catalog_tool.cpp ${WONDER_ASSET_SOURCES})
    target_compile_features(wonder-catalog-tool PRIVATE cxx_std_20)
    target_include_directories(wonder-catalog-tool PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${EDEN_SOURCE_ROOT}/src"
        "${EDEN_SOURCE_ROOT}/externals/bc_decoder" "${WONDER_ZSTD_LIB}")
    add_executable(wonder-glyph-tool EXCLUDE_FROM_ALL wonder_glyph_tool.cpp ${WONDER_ASSET_SOURCES})
    target_compile_features(wonder-glyph-tool PRIVATE cxx_std_20)
    target_include_directories(wonder-glyph-tool PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${EDEN_SOURCE_ROOT}/src"
        "${EDEN_SOURCE_ROOT}/externals/bc_decoder" "${WONDER_ZSTD_LIB}")
endif()

# P5R: the ABI glue (01005CA01580E000.cpp) plus the Reader's area files (p5r_reader.h lists them).
set(P5R_READER_SOURCES
    01005CA01580E000.cpp
    p5r_reader.h
    p5r_reader_actions.cpp
    p5r_reader_assets.cpp
    p5r_reader_battle.cpp
    p5r_reader_bgm.cpp
    p5r_reader_core.cpp
    p5r_reader_dialogue.cpp
    p5r_reader_direct.cpp
    p5r_reader_drive.cpp
    p5r_reader_inventory.cpp
    p5r_reader_map.cpp
    p5r_reader_party.cpp
    p5r_reader_persona.cpp
    p5r_reader_social.cpp)
dsmod_add_module(dsmod-p5r EXCLUDE_FROM_ALL
    TITLE 01005CA01580E000
    SOURCES
        ${P5R_READER_SOURCES}
        01005CA01580E000.h
        p5r_bgm_reader.h
        p5r_dialogue_reader.h
        p5r_direct_write.h
        p5r_analyze_reader.h
        p5r_battle2_reader.h
        p5r_enemy_names.h
        p5r_enemy_reader.h
        p5r_map_reader.h
        p5r_map_assets.h
        p5r_font.h
        p5r_recipes.h
        p5r_social_reader.h
        p5r_persona_reader.h
        p5r_social_menu_reader.h
        p5r_inventory_reader.h
        p5r_map_overlay.h
        p5r_prewarm.h
        p5r_publish_filter.h
        p5r_romfs_assets.cpp
        p5r_romfs_assets.h
        p5r_task_walk.h
    EXPORTS
        eden_dsmod_get_module
        eden_dsmod_get_extensions
        eden_dsmod_get_font_extensions
        eden_dsmod_get_write_extensions)

# dsmod_add_test(<name> SOURCES <file>... [KEEP_ASSERTS] [INCLUDE_DIRECTORIES <dir>...]
#                [COMPILE_OPTIONS <opt>...] [COMPILE_DEFINITIONS <def>...])
# A standalone unit test: executable <name>-test, registered with CTest as <name>. KEEP_ASSERTS
# keeps assert() live in Release builds (those tests assert calls with side effects).
function(dsmod_add_test name)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "KEEP_ASSERTS" ""
        "SOURCES;INCLUDE_DIRECTORIES;COMPILE_OPTIONS;COMPILE_DEFINITIONS")
    if(NOT ARG_SOURCES OR ARG_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "dsmod_add_test(${name}): SOURCES is required "
            "(unparsed: ${ARG_UNPARSED_ARGUMENTS})")
    endif()
    add_executable(${name}-test ${ARG_SOURCES})
    target_compile_features(${name}-test PRIVATE cxx_std_20)
    target_include_directories(${name}-test PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${EDEN_SOURCE_ROOT}/src"
        ${ARG_INCLUDE_DIRECTORIES})
    if(ARG_COMPILE_DEFINITIONS)
        target_compile_definitions(${name}-test PRIVATE ${ARG_COMPILE_DEFINITIONS})
    endif()
    if(ARG_COMPILE_OPTIONS)
        target_compile_options(${name}-test PRIVATE ${ARG_COMPILE_OPTIONS})
    endif()
    if(ARG_KEEP_ASSERTS)
        if(MSVC)
            target_compile_options(${name}-test PRIVATE /UNDEBUG)
        else()
            target_compile_options(${name}-test PRIVATE -UNDEBUG)
        endif()
    endif()
    add_test(NAME ${name} COMMAND ${name}-test)
endfunction()

# Echoes of Wisdom 1.1.0: native resources and read-only companion state.
set(ECHOES_TEXTURE_SOURCES acnh_tex.cpp
    "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp")
set(ECHOES_RESOURCE_SOURCES echoes_catalog.cpp echoes_inventory_catalog.cpp echoes_story.cpp echoes_player.cpp echoes_map_assets.cpp echoes_map_labels.cpp echoes_map_markers.cpp echoes_quest_markers.cpp echoes_landmarks.cpp echoes_entrances.cpp echoes_map_annotations.cpp echoes_map_annotation_reader.cpp echoes_warp.cpp echoes_dungeon.cpp echoes_dungeon_assets.cpp echoes_dungeon_variants.cpp echoes_prologue.cpp echoes_prologue_fonts.cpp echoes_font_reader.cpp echoes_fonts.cpp
    echoes_resources.cpp ${ECHOES_TEXTURE_SOURCES})
set(ECHOES_MODULE_SOURCES echoes_module.cpp echoes_reader.cpp echoes_selector.cpp echoes_live.cpp
    echoes_drive.cpp echoes_context.cpp echoes_inventory.cpp echoes_menu.cpp echoes_menu_drive.cpp echoes_stamps.cpp echoes_stamp_bridge.cpp echoes_map.cpp
    echoes_assets.cpp echoes_map_icon_assets.cpp echoes_dungeon_icons.cpp echoes_dungeon_reader.cpp echoes_warp_menu.cpp echoes_warp_drive.cpp echoes_warp_choice.cpp ${ECHOES_RESOURCE_SOURCES})
dsmod_add_module(dsmod-echoes EXCLUDE_FROM_ALL TITLE 01008CF01BAAC000
    SOURCES ${ECHOES_MODULE_SOURCES}
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder"
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions
        eden_dsmod_get_font_extensions eden_dsmod_get_data_extensions)
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-echoes-reader KEEP_ASSERTS
        SOURCES echoes_reader_test.cpp echoes_reader.cpp)
    dsmod_add_test(dsmod-echoes-selector KEEP_ASSERTS
        SOURCES echoes_selector_test.cpp echoes_selector.cpp)
    dsmod_add_test(dsmod-echoes-automatons KEEP_ASSERTS
        SOURCES echoes_automatons_test.cpp)
    dsmod_add_test(dsmod-echoes-live KEEP_ASSERTS
        SOURCES echoes_live_test.cpp echoes_live.cpp echoes_reader.cpp echoes_selector.cpp)
    dsmod_add_test(dsmod-echoes-module KEEP_ASSERTS
        SOURCES echoes_module_test.cpp ${ECHOES_MODULE_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    dsmod_add_test(dsmod-echoes-catalog KEEP_ASSERTS
        SOURCES echoes_catalog_test.cpp echoes_catalog.cpp)
    set_tests_properties(dsmod-echoes-catalog PROPERTIES SKIP_RETURN_CODE 77)
    dsmod_add_test(dsmod-echoes-drive KEEP_ASSERTS
        SOURCES echoes_drive_test.cpp echoes_drive.cpp)
    dsmod_add_test(dsmod-echoes-inventory KEEP_ASSERTS
        SOURCES echoes_inventory_test.cpp echoes_inventory.cpp)
    dsmod_add_test(dsmod-echoes-asset-cache KEEP_ASSERTS
        SOURCES echoes_asset_cache_test.cpp)
    dsmod_add_test(dsmod-echoes-code-guard KEEP_ASSERTS
        SOURCES echoes_code_guard_test.cpp)
    dsmod_add_test(dsmod-echoes-context KEEP_ASSERTS
        SOURCES echoes_context_test.cpp echoes_context.cpp echoes_reader.cpp)
    dsmod_add_test(dsmod-echoes-menu KEEP_ASSERTS
        SOURCES echoes_menu_test.cpp echoes_menu.cpp echoes_context.cpp)
    set_tests_properties(dsmod-echoes-menu PROPERTIES SKIP_RETURN_CODE 77)
    dsmod_add_test(dsmod-echoes-menu-drive KEEP_ASSERTS
        SOURCES echoes_menu_drive_test.cpp echoes_menu_drive.cpp)
    dsmod_add_test(dsmod-echoes-stamps KEEP_ASSERTS
        SOURCES echoes_stamps_test.cpp echoes_stamps.cpp)
    dsmod_add_test(dsmod-echoes-stamp-bridge KEEP_ASSERTS
        SOURCES echoes_stamp_bridge_test.cpp echoes_stamps.cpp echoes_stamp_bridge.cpp)
    dsmod_add_test(dsmod-echoes-map-annotations KEEP_ASSERTS
        SOURCES echoes_map_annotations_test.cpp echoes_map_annotations.cpp echoes_map_annotation_reader.cpp echoes_catalog.cpp)
    set_tests_properties(dsmod-echoes-map-annotations PROPERTIES SKIP_RETURN_CODE 77)
    dsmod_add_test(dsmod-echoes-map-annotation-reader KEEP_ASSERTS
        SOURCES echoes_map_annotation_reader_test.cpp echoes_map_annotations.cpp echoes_map_annotation_reader.cpp echoes_catalog.cpp)
    set_tests_properties(dsmod-echoes-map-annotation-reader PROPERTIES SKIP_RETURN_CODE 77)
    dsmod_add_test(dsmod-echoes-map-labels KEEP_ASSERTS
        SOURCES echoes_map_labels_test.cpp echoes_map_labels.cpp echoes_catalog.cpp)
    set_tests_properties(dsmod-echoes-map-labels PROPERTIES SKIP_RETURN_CODE 77)
    dsmod_add_test(dsmod-echoes-map-markers KEEP_ASSERTS
        SOURCES echoes_map_markers_test.cpp echoes_map_markers.cpp)
    dsmod_add_test(dsmod-echoes-quest-markers KEEP_ASSERTS
        SOURCES echoes_quest_markers_test.cpp echoes_quest_markers.cpp echoes_map_markers.cpp echoes_catalog.cpp)
    dsmod_add_test(dsmod-echoes-entrances KEEP_ASSERTS
        SOURCES echoes_entrances_test.cpp echoes_entrances.cpp)
    dsmod_add_test(dsmod-echoes-landmarks KEEP_ASSERTS
        SOURCES echoes_landmarks_test.cpp echoes_landmarks.cpp echoes_map_annotation_reader.cpp echoes_catalog.cpp)
    set_tests_properties(dsmod-echoes-map-markers dsmod-echoes-quest-markers dsmod-echoes-landmarks
        dsmod-echoes-entrances
        PROPERTIES SKIP_RETURN_CODE 77)
    dsmod_add_test(dsmod-echoes-dungeon-view KEEP_ASSERTS
        SOURCES echoes_dungeon_view_test.cpp)
    dsmod_add_test(dsmod-echoes-dungeon KEEP_ASSERTS
        SOURCES echoes_dungeon_test.cpp echoes_dungeon.cpp)
    dsmod_add_test(dsmod-echoes-dungeon-variants KEEP_ASSERTS
        SOURCES echoes_dungeon_variants_test.cpp echoes_dungeon_variants.cpp)
    dsmod_add_test(dsmod-echoes-dungeon-icons KEEP_ASSERTS
        SOURCES echoes_dungeon_icons_test.cpp)
    dsmod_add_test(dsmod-echoes-dungeon-reader KEEP_ASSERTS
        SOURCES echoes_dungeon_reader_test.cpp echoes_dungeon_reader.cpp)
    set_tests_properties(dsmod-echoes-dungeon dsmod-echoes-dungeon-reader dsmod-echoes-dungeon-variants PROPERTIES SKIP_RETURN_CODE 77)
    dsmod_add_test(dsmod-echoes-warp-choice KEEP_ASSERTS
        SOURCES echoes_warp_choice_test.cpp)
    dsmod_add_test(dsmod-echoes-warp-menu KEEP_ASSERTS
        SOURCES echoes_warp_menu_test.cpp echoes_warp.cpp echoes_map_annotations.cpp echoes_map_annotation_reader.cpp echoes_catalog.cpp)
    dsmod_add_test(dsmod-echoes-warp-drive KEEP_ASSERTS
        SOURCES echoes_warp_drive_test.cpp echoes_warp_drive.cpp echoes_warp.cpp echoes_map_annotations.cpp echoes_map_annotation_reader.cpp echoes_catalog.cpp)
    dsmod_add_test(dsmod-echoes-warp KEEP_ASSERTS
        SOURCES echoes_warp_test.cpp echoes_warp.cpp echoes_map_annotations.cpp echoes_map_annotation_reader.cpp echoes_catalog.cpp)
    set_tests_properties(dsmod-echoes-warp PROPERTIES SKIP_RETURN_CODE 77)
    dsmod_add_test(dsmod-echoes-prologue KEEP_ASSERTS
        SOURCES echoes_prologue_test.cpp echoes_prologue.cpp echoes_map_annotations.cpp echoes_map_annotation_reader.cpp echoes_catalog.cpp)
    set_tests_properties(dsmod-echoes-prologue PROPERTIES SKIP_RETURN_CODE 77)
    dsmod_add_test(dsmod-echoes-map KEEP_ASSERTS
        SOURCES echoes_map_test.cpp echoes_map.cpp echoes_reader.cpp)
    dsmod_add_test(dsmod-echoes-story KEEP_ASSERTS
        SOURCES echoes_story_test.cpp echoes_story.cpp)
    dsmod_add_test(dsmod-echoes-player KEEP_ASSERTS
        SOURCES echoes_player_test.cpp echoes_player.cpp echoes_map.cpp echoes_reader.cpp)
    set_tests_properties(dsmod-echoes-player PROPERTIES SKIP_RETURN_CODE 77)
    dsmod_add_test(dsmod-echoes-inventory-catalog KEEP_ASSERTS
        SOURCES echoes_inventory_catalog_test.cpp echoes_inventory_catalog.cpp echoes_catalog.cpp)
    set_tests_properties(dsmod-echoes-inventory-catalog PROPERTIES SKIP_RETURN_CODE 77)
    dsmod_add_test(dsmod-echoes-font-reader KEEP_ASSERTS
        SOURCES echoes_font_reader_test.cpp echoes_font_reader.cpp)
    dsmod_add_test(dsmod-echoes-fonts KEEP_ASSERTS
        SOURCES echoes_fonts_test.cpp echoes_fonts.cpp echoes_font_reader.cpp acnh_tex.cpp
            "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    dsmod_add_test(dsmod-echoes-prologue-fonts KEEP_ASSERTS
        SOURCES echoes_prologue_fonts_test.cpp echoes_prologue_fonts.cpp echoes_fonts.cpp
            echoes_font_reader.cpp acnh_tex.cpp
            "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    dsmod_add_test(dsmod-echoes-resources KEEP_ASSERTS
        SOURCES echoes_resources_test.cpp echoes_reader.cpp ${ECHOES_RESOURCE_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    # Standalone texture tests use the host CPU ASTC decoder with a synchronous
    # build-only worker, as lp-unity-tool does. Production uses host decode_astc.
    set(echoes_shim_dir "${CMAKE_CURRENT_BINARY_DIR}/echoes_astc_shim")
    file(WRITE "${echoes_shim_dir}/video_core/textures/workers.h" [=[
// Generated by native/modules/CMakeLists.txt; test-only synchronous texture worker.
#pragma once
#include <utility>
namespace Common {
class ThreadWorker {
public:
    template <typename F> void QueueWork(F&& work) { std::forward<F>(work)(); }
    void WaitForRequests() {}
};
}
namespace Tegra::Texture {
inline Common::ThreadWorker& GetThreadWorkers() {
    static Common::ThreadWorker workers;
    return workers;
}
}
]=])
    file(GLOB echoes_boost_includes LIST_DIRECTORIES true
        "${EDEN_CPM_CACHE}/boost/*/libs/*/include")
    dsmod_add_test(dsmod-echoes-assets KEEP_ASSERTS
        SOURCES echoes_assets_test.cpp echoes_assets.cpp ${ECHOES_TEXTURE_SOURCES}
            "${EDEN_SOURCE_ROOT}/src/video_core/textures/astc.cpp"
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder"
            ${echoes_boost_includes}
        COMPILE_DEFINITIONS ECHOES_TEST_NATIVE_ASTC=1)
    dsmod_add_test(dsmod-echoes-map-assets KEEP_ASSERTS
        SOURCES echoes_map_assets_test.cpp echoes_map_assets.cpp echoes_assets.cpp ${ECHOES_TEXTURE_SOURCES}
            "${EDEN_SOURCE_ROOT}/src/video_core/textures/astc.cpp"
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder"
            ${echoes_boost_includes}
        COMPILE_DEFINITIONS ECHOES_TEST_NATIVE_ASTC=1)
    dsmod_add_test(dsmod-echoes-map-icon-assets KEEP_ASSERTS
        SOURCES echoes_map_icon_assets_test.cpp echoes_map_icon_assets.cpp ${ECHOES_TEXTURE_SOURCES}
            "${EDEN_SOURCE_ROOT}/src/video_core/textures/astc.cpp"
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder" ${echoes_boost_includes}
        COMPILE_DEFINITIONS ECHOES_TEST_NATIVE_ASTC=1)
    target_include_directories(dsmod-echoes-map-icon-assets-test BEFORE PRIVATE "${echoes_shim_dir}")
    target_include_directories(dsmod-echoes-map-assets-test BEFORE PRIVATE "${echoes_shim_dir}")
    set(ECHOES_TEST_ROMFS "" CACHE PATH "Optional local Echoes native RomFS test fixture")
    set_tests_properties(dsmod-echoes-map-assets PROPERTIES SKIP_RETURN_CODE 77)
    if(ECHOES_TEST_ROMFS)
        set_tests_properties(dsmod-echoes-map-assets PROPERTIES
            ENVIRONMENT "ECHOES_ROMFS=${ECHOES_TEST_ROMFS}")
    endif()
    dsmod_add_test(dsmod-echoes-dungeon-assets KEEP_ASSERTS
        SOURCES echoes_dungeon_assets_test.cpp echoes_dungeon_assets.cpp echoes_dungeon.cpp ${ECHOES_TEXTURE_SOURCES}
            "${EDEN_SOURCE_ROOT}/src/video_core/textures/astc.cpp"
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder"
            ${echoes_boost_includes}
        COMPILE_DEFINITIONS ECHOES_TEST_NATIVE_ASTC=1)
    target_include_directories(dsmod-echoes-dungeon-assets-test BEFORE PRIVATE "${echoes_shim_dir}")
    set_tests_properties(dsmod-echoes-dungeon-assets PROPERTIES SKIP_RETURN_CODE 77)
    target_include_directories(dsmod-echoes-assets-test BEFORE PRIVATE "${echoes_shim_dir}")
endif()
set_source_files_properties(echoes_fonts.cpp PROPERTIES COMPILE_OPTIONS -ffp-contract=off)

if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-wonder-catalog KEEP_ASSERTS
        SOURCES wonder_catalog_test.cpp ${WONDER_ASSET_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_NLOHMANN_JSON_INCLUDE_DIR}"
            "${EDEN_SOURCE_ROOT}/externals/bc_decoder" "${WONDER_ZSTD_LIB}")
    dsmod_add_test(dsmod-p5r-reader
        SOURCES 01005CA01580E000_test.cpp ${P5R_READER_SOURCES} p5r_romfs_assets.cpp)
    # Needs the player's romfs (P5R_ROMFS); exits 77 (skipped) without one.
    set_tests_properties(dsmod-p5r-reader PROPERTIES SKIP_RETURN_CODE 77)
    dsmod_add_test(dsmod-p5r-assets
        SOURCES p5r_romfs_assets_test.cpp p5r_romfs_assets.cpp p5r_romfs_assets.h
            p5r_romfs_local.h
        COMPILE_OPTIONS -Wall -Wextra)
    dsmod_add_test(dsmod-p5r-dwrite
        SOURCES p5r_direct_write_test.cpp p5r_direct_write.h
        COMPILE_OPTIONS -Wall -Wextra)
    dsmod_add_test(dsmod-p5r-recipes
        SOURCES p5r_recipes_test.cpp p5r_recipes.h p5r_romfs_assets.cpp
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/stb"
        COMPILE_OPTIONS -O2)
    dsmod_add_test(dsmod-p5r-font SOURCES p5r_font_test.cpp p5r_font.h)
    dsmod_add_test(dsmod-p5r-map-overlay SOURCES p5r_map_overlay_test.cpp p5r_map_overlay.h)
    dsmod_add_test(dsmod-p5r-dialogue
        SOURCES p5r_dialogue_reader_test.cpp
        COMPILE_OPTIONS -Wall -Wextra)
    dsmod_add_test(dsmod-dread KEEP_ASSERTS
        SOURCES 010093801237C000_test.cpp 010093801237C000.cpp 010093801237C000_testing.h
            "${EDEN_SOURCE_ROOT}/src/core/mods/dsmod_module_abi.h" ${DREAD_ROMFS_SOURCES} ${DREAD_MAPGEN_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_FMT_INCLUDE_DIR}" "${EDEN_NLOHMANN_JSON_INCLUDE_DIR}"
        COMPILE_DEFINITIONS DSMOD_DREAD_TESTING=1 FMT_HEADER_ONLY=1)
    dsmod_add_test(dsmod-dread-rfl
        SOURCES dread_rfl_test.cpp ${DREAD_ROMFS_SOURCES}
        COMPILE_OPTIONS -Wall -Wextra)
    dsmod_add_test(dsmod-dread-mapgen
        SOURCES dread_mapgen_test.cpp ${DREAD_ROMFS_SOURCES} ${DREAD_MAPGEN_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_NLOHMANN_JSON_INCLUDE_DIR}"
        COMPILE_OPTIONS -Wall -Wextra)
    dsmod_add_test(dsmod-mk8d-reader KEEP_ASSERTS
        SOURCES 0100152000022000_test.cpp ${MK8D_MODULE_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    # CTR_ROMFS=<dir with archives/*.pak> enables the romfs checks; without it only LZMA runs.
    dsmod_add_test(dsmod-ctr-assets KEEP_ASSERTS
        SOURCES 0100F9F00C696000_test.cpp ${CTR_ASSET_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    dsmod_add_test(dsmod-ctr-reader KEEP_ASSERTS
        SOURCES ctr_reader_test.cpp ctr_reader.cpp ${CTR_ASSET_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    # the console-check diagnostics build (CTR_DSMOD_DIAGNOSTICS) must keep compiling
    dsmod_add_test(dsmod-ctr-reader-diag KEEP_ASSERTS
        SOURCES ctr_reader_test.cpp ctr_reader.cpp ${CTR_ASSET_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder"
        COMPILE_DEFINITIONS CTR_DSMOD_DIAGNOSTICS=1)
    dsmod_add_test(dsmod-mk8d-anim KEEP_ASSERTS
        SOURCES mk8d_anim_test.cpp ${MK8D_ANIM_SOURCES})
    # Synthetic checks always; the real-data checks run when MK8D_ROMFS names your own 4.0.0
    # romfs dump (environment, or this cache variable for ctest) and, for the CTGP-DX course
    # files, when MK8D_CTGP_ROMFS (environment) names the plugin's romfs. MK8D_CONTACT_DIR (same
    # two routes as MK8D_ROMFS) writes contact-sheet PNGs for local visual review; they are never
    # packaged.
    dsmod_add_test(dsmod-mk8d-assets KEEP_ASSERTS
        SOURCES mk8d_assets_test.cpp ${MK8D_ASSET_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    set(MK8D_ROMFS "" CACHE PATH "Local MK8D 4.0.0 romfs dump for dsmod-mk8d-assets (optional)")
    set(MK8D_CONTACT_DIR "" CACHE PATH "Where dsmod-mk8d-assets writes contact sheets (optional)")
    set(mk8d_test_env)
    if(MK8D_ROMFS)
        list(APPEND mk8d_test_env "MK8D_ROMFS=${MK8D_ROMFS}")
    endif()
    if(MK8D_CONTACT_DIR)
        list(APPEND mk8d_test_env "MK8D_CONTACT_DIR=${MK8D_CONTACT_DIR}")
    endif()
    if(mk8d_test_env)
        set_tests_properties(dsmod-mk8d-assets PROPERTIES ENVIRONMENT "${mk8d_test_env}")
    endif()
endif()

# Separate installable companions; these targets are excluded from the APK build.
file(GLOB ACNH_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/acnh_*.cpp")
list(FILTER ACNH_SOURCES EXCLUDE REGEX "_test\\.cpp$")
set(ACNH_THIRD_PARTY_SOURCES
    third_party/stb_truetype.h
    "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
    ${WONDER_ZSTD_SOURCES})
set(ACNH_INCLUDE_DIRECTORIES
    "${EDEN_SOURCE_ROOT}/externals/bc_decoder" "${EDEN_SOURCE_ROOT}/externals/stb" "${WONDER_ZSTD_LIB}")
# The art recipes reproduce the research composer's float32 arithmetic exactly (tests compare
# pixels): no fused multiply-add contraction on AArch64.
set_source_files_properties(acnh_draw.cpp acnh_lyt.cpp acnh_ui_bg.cpp acnh_ui_pages.cpp
    PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
option(EDEN_ACNH_BUILD_DIAGNOSTICS "Include ACNH local diagnostics and profiling" OFF)
dsmod_add_module(dsmod-acnh EXCLUDE_FROM_ALL
    TITLE 01006F8002326000
    SOURCES 01006F8002326000.cpp ${ACNH_SOURCES} ${ACNH_THIRD_PARTY_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions
        eden_dsmod_get_data_extensions eden_dsmod_get_write_extensions
    INCLUDE_DIRECTORIES ${ACNH_INCLUDE_DIRECTORIES}
    COMPILE_DEFINITIONS EDEN_ACNH_DIAGNOSTICS=$<BOOL:${EDEN_ACNH_BUILD_DIAGNOSTICS}>)
# Keep private checkout locations out of released binaries and reproducible diagnostics.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(dsmod-acnh PRIVATE "-ffile-prefix-map=${EDEN_SOURCE_ROOT}=."
        "-ffile-prefix-map=${CMAKE_CURRENT_LIST_DIR}=native/modules")
endif()


set(FE3H_ASSET_SOURCES
    fe3h_romfs.cpp
    fe3h_romfs.h
    fe3h_g1t.cpp
    fe3h_g1t.h
    fe3h_assets.cpp
    fe3h_assets.h
    fe3h_font.cpp
    fe3h_font.h
    fe3h_labels.cpp
    fe3h_labels.h
    fe3h_labels_data.inc
    fe3h_language.cpp
    fe3h_language.h
    fe3h_text.cpp
    fe3h_text.h
    fe3h_ui2d.cpp
    fe3h_ui2d.h
    dread_mapgen_util.cpp
    dread_mapgen_util.h
    "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp")
set(FE3H_READER_SOURCES
    fe3h_reader.cpp
    fe3h_reader.h
    fe3h_reader_internal.h
    fe3h_reader_academy.cpp
    fe3h_reader_battle.cpp
    fe3h_reader_calendar.cpp
    fe3h_reader_details.cpp
    fe3h_reader_header.cpp
    fe3h_reader_monastery.cpp
    fe3h_reader_quests.cpp
    fe3h_reader_resolve.cpp
    fe3h_reader_rules.cpp
    fe3h_pins.inc)
set(FE3H_MODULE_SOURCES
    010055D009F78000.cpp
    ${FE3H_READER_SOURCES}
    ${FE3H_ASSET_SOURCES})
dsmod_add_module(dsmod-fe3h EXCLUDE_FROM_ALL
    TITLE 010055D009F78000
    SOURCES ${FE3H_MODULE_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")

# Fire Emblem: Three Houses: tests of the CJK font, the language finding and the labels (no game data).
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-fe3h-font KEEP_ASSERTS SOURCES fe3h_font_test.cpp fe3h_font.cpp)
    dsmod_add_test(dsmod-fe3h-language KEEP_ASSERTS SOURCES fe3h_language_test.cpp fe3h_language.cpp)
    dsmod_add_test(dsmod-fe3h-labels KEEP_ASSERTS
        SOURCES fe3h_labels_test.cpp fe3h_labels.cpp fe3h_language.cpp)
    dsmod_add_test(dsmod-fe3h-romfs KEEP_ASSERTS
        SOURCES fe3h_romfs_test.cpp fe3h_romfs.cpp dread_mapgen_util.cpp)
endif()


set(ISAAC_ASSET_SOURCES
    isaac_text.cpp
    isaac_text.h
    isaac_assets.cpp
    isaac_assets.h
    isaac_assets_xml.h
    isaac_romfs.cpp
    isaac_romfs.h
    isaac_pcx.cpp
    isaac_pcx.h
    isaac_anm2.cpp
    isaac_anm2.h
    isaac_font.cpp
    isaac_font.h
    isaac_map.cpp
    isaac_map.h)
set(ISAAC_MODULE_SOURCES
    010021C000B6A000.cpp
    isaac_reader.cpp
    isaac_reader.h
    isaac_pins.inc
    isaac_afterbirth.inc
    isaac_mapreg.h
    ${ISAAC_ASSET_SOURCES})
dsmod_add_module(dsmod-isaac EXCLUDE_FROM_ALL
    TITLE 010021C000B6A000
    SOURCES ${ISAAC_MODULE_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions)

# Isaac regressions: compiled animation coordinates and memory-reader pickup selection.
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-isaac-anm2 KEEP_ASSERTS
        SOURCES isaac_anm2_test.cpp isaac_anm2.cpp isaac_map.cpp isaac_pcx.cpp)
    dsmod_add_test(dsmod-isaac-reader KEEP_ASSERTS
        SOURCES isaac_reader_test.cpp isaac_reader.cpp ${ISAAC_ASSET_SOURCES})
    # Integration fixtures from your own game files (defaults: the configure environment).
    # Without them the test fails, unless ISAAC_FIXTURES_OPTIONAL reports it as Skipped.
    set(ISAAC_ABP_IMAGE "$ENV{ISAAC_ABP_IMAGE}" CACHE FILEPATH "AfterbirthPlus.nro (Isaac test fixture)")
    set(ISAAC_REP_IMAGE "$ENV{ISAAC_REP_IMAGE}" CACHE FILEPATH "Repentance.nro (Isaac test fixture)")
    set(ISAAC_ROMFS "$ENV{ISAAC_ROMFS}" CACHE PATH "Merged Isaac program romfs (Isaac test fixture)")
    set(ISAAC_FILE "$ENV{ISAAC_FILE}" CACHE PATH "Isaac package dir with eid_*.dat (Isaac test fixture)")
    option(ISAAC_FIXTURES_OPTIONAL "Report missing Isaac reader fixtures as Skipped, not failed" OFF)
    set(isaac_fixture_env)
    foreach(var ISAAC_ABP_IMAGE ISAAC_REP_IMAGE ISAAC_ROMFS ISAAC_FILE)
        if(${var})
            list(APPEND isaac_fixture_env "${var}=${${var}}")
        endif()
    endforeach()
    if(ISAAC_FIXTURES_OPTIONAL)
        list(APPEND isaac_fixture_env "ISAAC_ALLOW_MISSING_FIXTURES=1")
    endif()
    set_tests_properties(dsmod-isaac-reader PROPERTIES SKIP_RETURN_CODE 77)
    if(isaac_fixture_env)
        set_tests_properties(dsmod-isaac-reader PROPERTIES ENVIRONMENT "${isaac_fixture_env}")
    endif()
endif()

# Dragon Quest III HD-2D Remake 1.1.0.0: read-only field party reader with code-pinned routes;
# art and font decoded at runtime from the player's own Nicola-Switch.pak (pinned members,
# hash-checked, Oodle via the vendored ooz in third_party/ooz, GPLv3+), BC7 and stb_truetype.
set(DQ3_OOZ_SOURCES
    third_party/ooz/kraken.cpp
    third_party/ooz/lzna.cpp
    third_party/ooz/bitknit.cpp
    third_party/ooz/oozlib.cpp
    third_party/ooz/ooz.h
    third_party/ooz/ooz_simd.h
    third_party/ooz/stdafx.h)

dsmod_add_module(dsmod-za EXCLUDE_FROM_ALL
    TITLE 0100F43008C44000
    SOURCES 0100F43008C44000.cpp za_live.cpp za_save.cpp za_assets.cpp za_font.cpp
        ${DQ3_OOZ_SOURCES} "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder"
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_save_extensions eden_dsmod_get_font_extensions)
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-za-save KEEP_ASSERTS SOURCES 0100F43008C44000_test.cpp za_save.cpp)
    dsmod_add_test(dsmod-za-live KEEP_ASSERTS SOURCES za_live_test.cpp za_save.cpp)
    dsmod_add_test(dsmod-za-mailbox KEEP_ASSERTS SOURCES za_guest_mailbox_test.cpp)
    dsmod_add_test(dsmod-za-build KEEP_ASSERTS SOURCES za_build_test.cpp)
    dsmod_add_test(dsmod-za-language KEEP_ASSERTS
        SOURCES za_language_test.cpp za_assets.cpp za_save.cpp ${DQ3_OOZ_SOURCES}
            "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    set_tests_properties(dsmod-za-live dsmod-za-language PROPERTIES SKIP_RETURN_CODE 77)
    if(WIN32)
        dsmod_add_test(dsmod-za-module-host KEEP_ASSERTS SOURCES za_module_host_test.cpp)
        set_tests_properties(dsmod-za-module-host PROPERTIES SKIP_RETURN_CODE 77)
    endif()
endif()
# ooz type-puns through pointer casts; its upstream code is kept as is (warnings off). Its LZ
# copies read 8-byte words that overlap the bytes they write (delta literals at a small negative
# last offset); GCC's vectorizer at -O3 reorders those and decodes wrongly (found by the
# decoded-hash check on the B8G8R8A8 sprite atlases), so vectorization is off for these files.
# GCC's -fno-tree-vectorize turns off both the loop and the SLP vectorizer; in Clang (Android NDK)
# it only aliases -fno-vectorize, so Clang also gets -fno-slp-vectorize.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(DQ3_OOZ_NOVEC "-fno-vectorize;-fno-slp-vectorize")
else()
    set(DQ3_OOZ_NOVEC "-fno-tree-vectorize")
endif()
set_source_files_properties(third_party/ooz/kraken.cpp third_party/ooz/lzna.cpp
    third_party/ooz/bitknit.cpp third_party/ooz/oozlib.cpp
    PROPERTIES COMPILE_OPTIONS "-fno-strict-aliasing;${DQ3_OOZ_NOVEC};-w")
set(DQ3_CORE_SOURCES
    dq3_pak.cpp
    dq3_pak.h
    dq3_art.cpp
    dq3_art.h
    dq3_font.cpp
    dq3_font.h
    dq3_reader.cpp
    dq3_reader.h
    dq3_sprites.cpp
    dq3_sprites.h
    dq3_sprite_pins.inc
    dq3_battle.cpp
    dq3_battle.h
    dq3_battle_art.cpp
    dq3_battle_art.h
    dq3_battle_pins.inc
    dq3_element_art.cpp
    dq3_element_art.h
    dq3_element_pins.inc
    dq3_battle_view.cpp
    dq3_battle_view.h
    dq3_cooked.h
    dq3_tables.cpp
    dq3_tables.h
    dq3_map.cpp
    dq3_map.h
    dq3_map_pins.inc
    dq3_map_swap.h
    dq3_info.cpp
    dq3_info.h
    dq3_info_pins.inc
    dq3_info_view.cpp
    dq3_info_view.h
    dq3_system.cpp
    dq3_system.h
    dq3_system_pins.inc
    dq3_heal.h
    dq3_keys.h
    dq3_layout.h
    dq3_page_layout.h
    third_party/stb_truetype.h
    "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
    ${DQ3_OOZ_SOURCES})
dsmod_add_module(dsmod-dq3 EXCLUDE_FROM_ALL
    TITLE 01003E601E324000
    SOURCES 01003E601E324000.cpp ${DQ3_CORE_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
if(BUILD_TESTING AND NOT ANDROID)
    # Synthetic checks always; DQ3_PAK (environment) = your own merged Nicola-Switch.pak adds the
    # real-archive checks (every pinned member, textures, font atlas, composed art).
    # DQ3_TEST_API: the test-only entry points (ReadBags, GameTextMetrics, ...), left out of the module.
    dsmod_add_test(dsmod-dq3 KEEP_ASSERTS
        SOURCES 01003E601E324000_test.cpp ${DQ3_CORE_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder"
        COMPILE_DEFINITIONS DQ3_TEST_API=1)
endif()

# Octopath Traveler 0 first slice: normal Formation and lifecycle; native assets from owned romfs.
set(OT0_PAK_SOURCES ot0_pak.cpp ${DQ3_OOZ_SOURCES}
    "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp")
set(OT0_CORE_SOURCES ${OT0_PAK_SOURCES} ot0_heal.cpp ot0_companion_helper.cpp ot0_image.cpp ot0_reader.cpp ot0_results.cpp ot0_field_stats.cpp ot0_battle.cpp ot0_battle_selection.cpp ot0_hud.cpp ot0_minimap.cpp ot0_resources.cpp ot0_enemy_stats.cpp ot0_battle_stats.cpp ot0_battle_metadata.cpp ot0_battle_status.cpp ot0_equipment.cpp ot0_gear.cpp ot0_data.cpp ot0_screen.cpp ot0_map_assets.cpp ot0_enemy_assets.cpp ot0_appearance.cpp ot0_exploration.cpp)
dsmod_add_module(dsmod-ot0 EXCLUDE_FROM_ALL
    TITLE 01005270232F2000
    SOURCES 01005270232F2000.cpp ${OT0_CORE_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_write_extensions
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-ot0-heal KEEP_ASSERTS SOURCES ../tests/ot0_heal_test.cpp ot0_heal.cpp)
    dsmod_add_test(dsmod-ot0-results KEEP_ASSERTS SOURCES ../tests/ot0_results_test.cpp ot0_results.cpp)
    dsmod_add_test(dsmod-ot0-field-stats KEEP_ASSERTS SOURCES ../tests/ot0_field_stats_test.cpp ot0_field_stats.cpp)
    dsmod_add_test(dsmod-ot0-pak KEEP_ASSERTS SOURCES ot0_pak_test.cpp ${OT0_PAK_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    dsmod_add_test(dsmod-ot0-image KEEP_ASSERTS SOURCES ot0_image_test.cpp ot0_image.cpp ${OT0_PAK_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    dsmod_add_test(dsmod-ot0-enemy KEEP_ASSERTS
        SOURCES ot0_enemy_test.cpp ot0_enemy_assets.cpp ot0_data.cpp ${OT0_PAK_SOURCES}
        INCLUDE_DIRECTORIES ${EDEN_SOURCE_ROOT}/externals/bc_decoder)
    dsmod_add_test(dsmod-ot0-companion-helper KEEP_ASSERTS
        SOURCES ../tests/ot0_companion_helper_test.cpp ot0_companion_helper.cpp)
    dsmod_add_test(dsmod-ot0-map-lease KEEP_ASSERTS
        SOURCES ../tests/ot0_map_lease_test.cpp ot0_companion_helper.cpp)
    dsmod_add_test(dsmod-ot0-battle KEEP_ASSERTS
        SOURCES ../tests/ot0_battle_test.cpp ot0_battle.cpp)
    dsmod_add_test(dsmod-ot0-selection KEEP_ASSERTS
        SOURCES ../tests/ot0_battle_selection_test.cpp ot0_battle_selection.cpp ot0_resources.cpp)
    dsmod_add_test(dsmod-ot0-hud KEEP_ASSERTS
        SOURCES ../tests/ot0_hud_test.cpp ot0_hud.cpp)
    dsmod_add_test(dsmod-ot0-minimap KEEP_ASSERTS
        SOURCES ot0_minimap_test.cpp ot0_minimap.cpp ot0_exploration.cpp)
    dsmod_add_test(dsmod-ot0-resources KEEP_ASSERTS
        SOURCES ../tests/ot0_resources_test.cpp ot0_resources.cpp)
    dsmod_add_test(dsmod-ot0-enemy-stats KEEP_ASSERTS
        SOURCES ../tests/ot0_enemy_stats_test.cpp ot0_enemy_stats.cpp)
    dsmod_add_test(dsmod-ot0-battle-stats KEEP_ASSERTS
        SOURCES ../tests/ot0_battle_stats_test.cpp ot0_battle_stats.cpp)
    dsmod_add_test(dsmod-ot0-battle-metadata KEEP_ASSERTS
        SOURCES ../tests/ot0_battle_metadata_test.cpp ot0_battle_metadata.cpp ot0_data.cpp)
    dsmod_add_test(dsmod-ot0-battle-status KEEP_ASSERTS
        SOURCES ../tests/ot0_battle_status_test.cpp ot0_battle_status.cpp ot0_battle_metadata.cpp ot0_data.cpp ot0_exploration.cpp)
    dsmod_add_test(dsmod-ot0-equipment KEEP_ASSERTS
        SOURCES ../tests/ot0_equipment_test.cpp ot0_equipment.cpp ot0_reader.cpp)
    dsmod_add_test(dsmod-ot0-reader KEEP_ASSERTS
        SOURCES ../tests/ot0_reader_test.cpp ot0_reader.cpp ot0_data.cpp)
    dsmod_add_test(dsmod-ot0-appearance KEEP_ASSERTS
        SOURCES ot0_appearance_test.cpp ot0_appearance.cpp ${OT0_PAK_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    dsmod_add_test(dsmod-ot0-exploration KEEP_ASSERTS
        SOURCES ot0_exploration_test.cpp ot0_exploration.cpp)
    dsmod_add_test(dsmod-ot0-map KEEP_ASSERTS
        SOURCES ot0_map_test.cpp ot0_map_assets.cpp ot0_data.cpp ${OT0_PAK_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    dsmod_add_test(dsmod-ot0-screen KEEP_ASSERTS
        SOURCES ot0_screen_test.cpp ${OT0_CORE_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    dsmod_add_test(dsmod-ot0 KEEP_ASSERTS
        SOURCES 01005270232F2000_test.cpp 01005270232F2000.cpp ${OT0_CORE_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
endif()

# Pokémon Brilliant Diamond/Shining Pearl 1.3.0 + Luminescent Platinum 2.2F: live party/battle reader
# (lp_live), battle-menu drive and art/text/data decoded from the player's romfs through the
# Unity asset reader (lp_unity, from lp.cmake).
include("${CMAKE_CURRENT_LIST_DIR}/lp.cmake")

# Fire Emblem Engage 2.0.0 (0100A6301214E000): read-only IL2CPP live reader (scene flags,
# MapSituation, UnitPool force rosters, MapImage grid/terrain + the game-computed danger bitmap)
# and content-keyed war-map images (fee_map), plus the game's own message tables and face
# thumbnails decoded from the player's romfs (fee_text, fee_assets through lp_unity).
set(FEE_MODULE_SOURCES
    0100A6301214E000.cpp
    fee_reader.cpp
    fee_reader.h
    fee_pins.inc
    fee_map.cpp
    fee_map.h
    fee_text.cpp
    fee_text.h
    fee_assets.cpp
    fee_assets.h
    fee_font.cpp
    fee_font.h
    fee_sprites.cpp
    fee_sprites.h
    fee_hud.cpp
    fee_hud.h
    fee_hub.cpp
    fee_hub.h
    fee_guest.h
    ${LP_UNITY_SOURCES})
dsmod_add_module(dsmod-fee EXCLUDE_FROM_ALL
    TITLE 0100A6301214E000
    SOURCES ${FEE_MODULE_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions
    INCLUDE_DIRECTORIES ${LP_UNITY_INCLUDE_DIRECTORIES})

if(BUILD_TESTING AND NOT ANDROID)
    # Synthetic MSBT/table joins plus the reader's pure helpers; needs no game data.
    dsmod_add_test(dsmod-fee-reader KEEP_ASSERTS
        SOURCES fee_reader_test.cpp fee_reader.cpp fee_reader.h fee_pins.inc fee_map.cpp fee_map.h
            fee_text.cpp fee_text.h fee_assets.cpp fee_assets.h fee_font.cpp fee_font.h fee_sprites.cpp fee_sprites.h ${LP_UNITY_SOURCES}
        INCLUDE_DIRECTORIES ${LP_UNITY_INCLUDE_DIRECTORIES}
        COMPILE_OPTIONS -Wall -Wextra)
    # Pure key-grammar/dispatch checks for fee_sprites (P0-3 native art), no game data needed.
    dsmod_add_test(dsmod-fee-sprites KEEP_ASSERTS
        SOURCES fee_sprites_test.cpp fee_sprites.cpp fee_sprites.h ${LP_UNITY_SOURCES}
        INCLUDE_DIRECTORIES ${LP_UNITY_INCLUDE_DIRECTORIES}
        COMPILE_OPTIONS -Wall -Wextra)
    # D2 war-map compositor: synthetic Ch.10-like frame, Hash/Geometry contract + Render pixel
    # spot checks; dumps a few PNGs for a visual compare against the D2 raw crops.
    dsmod_add_test(dsmod-fee-map KEEP_ASSERTS
        SOURCES fee_map_test.cpp fee_map.cpp fee_map.h
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/stb"
        COMPILE_OPTIONS -Wall -Wextra)
    # Somniel/world-map/roster reader (fee_hub.cpp): synthetic HubSequence/GmapSequence +
    # UnitPool force-0 roster, scene-mode gating and the roster_pick action.
    dsmod_add_test(dsmod-fee-hub KEEP_ASSERTS
        SOURCES fee_hub_test.cpp fee_hub.cpp fee_hub.h fee_text.cpp fee_text.h fee_pins.inc ${LP_UNITY_SOURCES}
        INCLUDE_DIRECTORIES ${LP_UNITY_INCLUDE_DIRECTORIES}
        COMPILE_OPTIONS -Wall -Wextra)
    # Native HUD hide (fee_hud.cpp): fake mailbox + simulated guest stub, hide/restore plans.
    dsmod_add_test(dsmod-fee-hud KEEP_ASSERTS
        SOURCES fee_hud_test.cpp fee_hud.cpp fee_hud.h
        COMPILE_OPTIONS -Wall -Wextra)
endif()
set(LP_MODULE_SOURCES
    0100000011D90000.cpp
    lp_live.cpp
    lp_live.h
    lp_pk8.h
    lp_assets.cpp
    lp_assets.h
    lp_dex.h
    lp_dex_text.h
    lp_poketch.cpp
    lp_poketch.h
    lp_raster.h
    lp_strings.h
    lp_strings_data.h
    lp_switch.h
    ${LP_UNITY_SOURCES})
dsmod_add_module(dsmod-lp EXCLUDE_FROM_ALL
    TITLE 0100000011D90000
    SOURCES ${LP_MODULE_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions
        eden_dsmod_get_write_extensions
    INCLUDE_DIRECTORIES ${LP_UNITY_INCLUDE_DIRECTORIES})
# The importer and module ABI bind a package to one title. Keep the implementation shared,
# but build a separate Pearl library with its own address profile and title identity.
dsmod_add_module(dsmod-lp-pearl EXCLUDE_FROM_ALL
    TITLE 010018E011D92000
    SOURCES ${LP_MODULE_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions
        eden_dsmod_get_write_extensions
    INCLUDE_DIRECTORIES ${LP_UNITY_INCLUDE_DIRECTORIES}
    COMPILE_DEFINITIONS LP_PEARL=1)
option(LP_DEBUG_KEYS "Pokémon companions: also publish the values only the harness and console read" OFF)
foreach(lp_target IN ITEMS dsmod-lp dsmod-lp-pearl)
    if(LP_DEBUG_KEYS)
        target_compile_definitions(${lp_target} PRIVATE LP_DEBUG_KEYS=1)
    endif()
    # lp_unity's dev-tool entry points (sprite/texture/font/object listings, raw texture decode,
    # cache control, ...) serve lp-unity-tool and the tests only: the shipped library drops all
    # code nothing references.
    if(NOT MSVC)
        target_compile_options(${lp_target} PRIVATE -ffunction-sections -fdata-sections)
        target_link_options(${lp_target} PRIVATE "-Wl,--gc-sections")
    endif()
endforeach()
if(BUILD_TESTING AND NOT ANDROID)
    # Generic per-tick visibility hold filter (dsmod_hold.h): no game memory, no romfs. Lumi's
    # battle "continue" trigger is its first caller (owner issue 2026-10-23 #1).
    dsmod_add_test(dsmod-hold KEEP_ASSERTS
        SOURCES dsmod_hold_test.cpp dsmod_hold.h)
    dsmod_add_test(dsmod-lp-poketch-display KEEP_ASSERTS
        SOURCES lp_poketch_display_test.cpp lp_poketch_display.h lp_poketch.cpp lp_raster.h
            ${LP_UNITY_SOURCES}
        INCLUDE_DIRECTORIES ${LP_UNITY_INCLUDE_DIRECTORIES})
    dsmod_add_test(dsmod-lp-reader KEEP_ASSERTS
        SOURCES 0100000011D90000_test.cpp lp_dex.h lp_live.cpp lp_live.h lp_pk8.h lp_strings.h lp_strings_data.h lp_switch.h)
    dsmod_add_test(dsmod-lp-pearl-reader KEEP_ASSERTS
        SOURCES 0100000011D90000_test.cpp lp_dex.h lp_live.cpp lp_live.h lp_pk8.h lp_strings.h lp_strings_data.h lp_switch.h
        COMPILE_DEFINITIONS LP_PEARL=1)
    # The whole module through its C ABI with an empty host (no game memory, no romfs).
    dsmod_add_test(dsmod-lp-module KEEP_ASSERTS
        SOURCES lp_module_test.cpp ${LP_MODULE_SOURCES}
        INCLUDE_DIRECTORIES ${LP_UNITY_INCLUDE_DIRECTORIES})
    dsmod_add_test(dsmod-lp-pearl-module KEEP_ASSERTS
        SOURCES lp_module_test.cpp ${LP_MODULE_SOURCES}
        INCLUDE_DIRECTORIES ${LP_UNITY_INCLUDE_DIRECTORIES}
        COMPILE_DEFINITIONS LP_PEARL=1)
endif()

# Chained Echoes: Unity asset reader (no module target yet).
include("${CMAKE_CURRENT_LIST_DIR}/chained_echoes.cmake")

# My Time at Sandrock: Stage-8 slice (TimeModule/Bag live reader + font/sprite art via ce_unity).
include("${CMAKE_CURRENT_LIST_DIR}/my_time_at_sandrock.cmake")
# Monster Sanctuary (Ver 2.1.0.32): read-only live readers (state, party, battle, map).
include("${CMAKE_CURRENT_LIST_DIR}/monster_sanctuary.cmake")

# Yoru Tomosu 1.0.0: read-only native history/unlocks and effective-ROMFS composition.
dsmod_add_module(dsmod-yoru EXCLUDE_FROM_ALL TITLE 0100C2901153C000
    SOURCES yoru_module.cpp yoru_reader.cpp yoru_assets.cpp yoru_view.cpp acnh_tex.cpp
        "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
# Hardening (2026-10-17): never let an absolute path under the build host's home directory
# survive into DWARF (comp_dir, per-lambda source paths) -- this is what leaked the owner's local
# username into a shipped .so. Belt-and-suspenders with packaging/yoru-tomosu/rebuild.sh's own
# llvm-strip step and tools/build_dualscreen_package.py's packaging-time hygiene check.
target_compile_options(dsmod-yoru PRIVATE "-fdebug-prefix-map=$ENV{HOME}=~")
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-yoru-reader KEEP_ASSERTS
        SOURCES yoru_reader_test.cpp yoru_reader.cpp
        COMPILE_OPTIONS -Wall -Wextra)
endif()


# Diablo III: Eternal Collection (2.7.7.92380): reader, CPK/texture/font decoders, composed views.
# Reuses the Dread module's RFC 1951 inflate (dread_mapgen_util.cpp) for the CPK zlib chunks.
set(D3_MODULE_SOURCES
    01001B300B9BE000.cpp
    d3_build.cpp d3_build.h
    d3_reader.cpp d3_reader.h
    d3_cpk.cpp d3_cpk.h
    d3_tex.cpp d3_tex.h
    d3_font.cpp d3_font.h
    d3_img.h
    d3_assets.cpp d3_assets.h
    d3_view.cpp d3_view.h
    d3_activities.cpp d3_activities.h
    d3_hg_mem.cpp d3_hg_mem.h d3_hg_text.cpp d3_hg_text.h d3_hg_draw.h d3_hg_tabs.cpp d3_hg_tabs.h
    d3_page_hero.cpp d3_page_hero.h d3_page_gear.cpp d3_page_gear.h d3_gear_drive.cpp d3_gear_drive.h
    d3_skills.cpp d3_skills.h d3_options.cpp d3_options.h
    dread_mapgen_util.cpp dread_mapgen_util.h
    "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp")
dsmod_add_module(dsmod-d3 EXCLUDE_FROM_ALL
    TITLE 01001B300B9BE000
    SOURCES ${D3_MODULE_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
target_compile_options(dsmod-d3 PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
set_source_files_properties("${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp" PROPERTIES COMPILE_OPTIONS -w) # upstream file
if(NOT ANDROID)
    add_executable(dsmod-d3-tool EXCLUDE_FROM_ALL d3_view_tool.cpp d3_build.cpp d3_cpk.cpp d3_tex.cpp
        d3_font.cpp d3_assets.cpp d3_view.cpp d3_activities.cpp d3_skills.cpp d3_hg_text.cpp
        d3_hg_mem.cpp dread_mapgen_util.cpp
        "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp")
    target_compile_features(dsmod-d3-tool PRIVATE cxx_std_20)
    target_include_directories(dsmod-d3-tool PRIVATE "${EDEN_SOURCE_ROOT}/src"
        "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
endif()


# Farming Simulator Nintendo Switch Edition (title 0100D04004176000).
dsmod_add_module(dsmod-farming-simulator EXCLUDE_FROM_ALL TITLE 0100D04004176000
    SOURCES 0100D04004176000.cpp ${FARMING_SIMULATOR_SOURCES} ${FARMING_SIMULATOR_READER}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_write_extensions
    COMPILE_DEFINITIONS ${FARMING_SIMULATOR_DEFINITIONS})
if(NOT ANDROID)
    add_executable(farming-simulator-presentation-check EXCLUDE_FROM_ALL
        farming_simulator_test.cpp ${FARMING_SIMULATOR_SOURCES})
    if(BUILD_TESTING)
        dsmod_add_test(dsmod-farming-simulator-reader KEEP_ASSERTS
            SOURCES farming_simulator_reader_test.cpp)
        dsmod_add_test(dsmod-farming-simulator-time-control KEEP_ASSERTS
            SOURCES farming_simulator_time_control_test.cpp)
        dsmod_add_test(dsmod-farming-simulator-density KEEP_ASSERTS
            SOURCES farming_simulator_density_test.cpp)
        dsmod_add_test(dsmod-farming-simulator-game-calls KEEP_ASSERTS
            SOURCES farming_simulator_game_calls_test.cpp)
    endif()
    target_compile_features(farming-simulator-presentation-check PRIVATE cxx_std_20)
    target_include_directories(farming-simulator-presentation-check PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}" "${EDEN_SOURCE_ROOT}/src")
endif()

# VA-11 Hall-A (title 010086500D3C8000): the VAllhalla bartending panel, contributed by Mati.
include("${CMAKE_CURRENT_LIST_DIR}/va11_hall_a.cmake")

# The Legend of Zelda: Breath of the Wild 1.6.0 (title 01007EF00011E000). One translation unit;
# the botw_*.h headers are the readers, pages and action bridge. The guest helper that the load
# plan installs is native/helper/botw/ (rebuilt by tools/botw/build_helper_plan.py).
dsmod_add_module(dsmod-breath-of-the-wild EXCLUDE_FROM_ALL TITLE 01007EF00011E000
    SOURCES 01007EF00011E000.cpp
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions)
target_compile_options(dsmod-breath-of-the-wild PRIVATE -Wall -Wextra -Werror)
if(NOT ANDROID AND BUILD_TESTING)
    # Every botw_*_test.cpp is a standalone executable. A few bridge tests use the real steady
    # clock for 100-250 ms freshness windows and can fail on a heavily loaded host; rerun them alone.
    file(GLOB BOTW_TESTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/botw_*_test.cpp")
    foreach(test_source IN LISTS BOTW_TESTS)
        get_filename_component(test_name "${test_source}" NAME_WE)
        string(REGEX REPLACE "_test$" "" test_name "${test_name}")
        string(REPLACE "_" "-" test_name "${test_name}")
        dsmod_add_test(dsmod-${test_name} KEEP_ASSERTS SOURCES "${test_source}"
            COMPILE_OPTIONS -Wall -Wextra -Werror)
    endforeach()
endif()

# Super Mario Odyssey (title 0100000000010000), game build 1.4.1. One translation unit
# (0100000000010000.cpp) plus the smo_*.{h,cpp} readers and pages: smo_reader (coins/health via a
# verified StageScene -> GameDataHolder -> gameData chain), smo_save (a read-only BYML v3 parser
# for File1.bin, wired through eden_dsmod_get_save_extensions), smo_romfs_tables (kingdom/task/
# capture tables built from the player's own romfs), smo_map/smo_world (native per-kingdom maps,
# live player position and touched checkpoints), smo_capture (Stats capture portraits and names),
# smo_progress (task/achievement readiness), smo_warp (direct checkpoint travel) and smo_hud/
# smo_ui (HUD visibility and page layout). smo_font.cpp merges six native BFFNTs into one glyph
# atlas (PACKAGE_FORMAT.md section 3.1 allows only one font/font_atlas pair per manifest), reusing
# the project's existing BC4/RGBA8 BNTX decoder (bc_decoder, already linked by other modules that
# decode Switch textures, e.g. dsmod-acnh/dsmod-mk8d above).
dsmod_add_module(dsmod-smo EXCLUDE_FROM_ALL
    TITLE 0100000000010000
    SOURCES 0100000000010000.cpp 0100000000010000.h smo_reader.cpp smo_font.cpp smo_font.h
        smo_save.cpp smo_save.h smo_map.cpp smo_map.h smo_capture.cpp smo_capture.h smo_progress.cpp smo_world.cpp smo_ui.cpp smo_hud.cpp smo_warp.cpp fe3h_ui2d.cpp
        smo_romfs_tables.cpp smo_romfs_tables.h
        "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions
        eden_dsmod_get_save_extensions eden_dsmod_get_write_extensions
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
set_source_files_properties("${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp" PROPERTIES COMPILE_OPTIONS -w) # upstream file
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-smo-reader KEEP_ASSERTS
        SOURCES 0100000000010000_test.cpp smo_reader.cpp)
    dsmod_add_test(dsmod-smo-font KEEP_ASSERTS
        SOURCES smo_font_test.cpp smo_font.cpp "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    set_source_files_properties("${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp" PROPERTIES COMPILE_OPTIONS -w)
    dsmod_add_test(dsmod-smo-save KEEP_ASSERTS
        SOURCES smo_save_test.cpp smo_save.cpp smo_romfs_tables.cpp fe3h_ui2d.cpp smo_map.cpp
            "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    dsmod_add_test(dsmod-smo-romfs-tables KEEP_ASSERTS
        SOURCES smo_romfs_tables_test.cpp smo_romfs_tables.cpp smo_save.cpp smo_world.cpp fe3h_ui2d.cpp smo_map.cpp
            "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    dsmod_add_test(dsmod-smo-capture KEEP_ASSERTS
        SOURCES smo_capture_test.cpp smo_capture.cpp fe3h_ui2d.cpp
            "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    dsmod_add_test(dsmod-smo-hud KEEP_ASSERTS SOURCES smo_hud_test.cpp smo_hud.cpp)
    dsmod_add_test(dsmod-smo-warp KEEP_ASSERTS SOURCES smo_warp_test.cpp smo_warp.cpp)
    dsmod_add_test(dsmod-smo-world-assets KEEP_ASSERTS
        SOURCES smo_world_assets_test.cpp smo_world.cpp smo_map.cpp smo_save.cpp smo_ui.cpp fe3h_ui2d.cpp smo_romfs_tables.cpp
            "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    dsmod_add_test(dsmod-smo-progress KEEP_ASSERTS SOURCES smo_progress_test.cpp smo_progress.cpp)
    dsmod_add_test(dsmod-smo-world KEEP_ASSERTS
        SOURCES smo_world_test.cpp smo_world.cpp smo_romfs_tables.cpp smo_save.cpp smo_map.cpp fe3h_ui2d.cpp
            "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    dsmod_add_test(dsmod-smo-map KEEP_ASSERTS
        SOURCES smo_map_test.cpp smo_map.cpp smo_save.cpp fe3h_ui2d.cpp
            "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
endif()

if(BUILD_TESTING AND NOT ANDROID)
  add_executable(dsmod-echoes-quick-slots-test echoes_quick_slots_test.cpp)
  add_test(NAME dsmod-echoes-quick-slots COMMAND dsmod-echoes-quick-slots-test)
endif()

if(BUILD_TESTING AND NOT ANDROID)
  add_executable(dsmod-echoes-save-slot-table-test echoes_save_slot_table_test.cpp)
  add_test(NAME dsmod-echoes-save-slot-table COMMAND dsmod-echoes-save-slot-table-test)
endif()

# Pokemon Sword (title 0100ABF008968000), 1.3.2 (+Isle of Armor/Crown Tundra AOC, optional).
# ABI glue, a build-id gate for the known build (and a "please update" path for other catalogued
# Sword builds), and a reader layer whose domains (party/trainer/bag/dex/location/dens/battle)
# each sit behind sw_addresses.h's one lead table. Trainer and party are wired for real (verified
# live, 2 boots, 2026-10-24 -- see sw_addresses.h/sw_reader.h); bag/dex/location/dens/battle have
# no verified anchor yet and report "unavailable". sw_pk8.h (PK8 decrypt+validate) and
# sw_type_chart.h (18x18 effectiveness) need no live game and are unit-tested directly; the
# "-reader-live" test below exercises the full Reader::Sample() pipeline against a synthetic
# heap built from the real decrypted-party fixture bytes. Create() parses the host's config JSON
# (nlohmann, like every other module here that reads one) for "_build_match" -- the module's own
# ABI glue needs the include dir too, not just its test.
# Japanese (2026-11-01): sw_modfont.cpp rasterises the game's own BFOTF (stb_truetype) and rebuilds
# the package BFFNT (acnh_tex.cpp BNTX + bc_decoder) for a live switch back to a Latin language.
file(GLOB SW_LZ4_DIR LIST_DIRECTORIES true "${EDEN_CPM_CACHE}/lz4/*/lib")
list(LENGTH SW_LZ4_DIR SW_LZ4_COUNT)
if(NOT SW_LZ4_COUNT EQUAL 1)
    message(FATAL_ERROR "Expected one LZ4 source in the compatible runtime CPM cache")
endif()
list(GET SW_LZ4_DIR 0 SW_LZ4_DIR)
add_library(sw-archive-lz4 STATIC "${SW_LZ4_DIR}/lz4.c")
set_target_properties(sw-archive-lz4 PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(sw-archive-lz4 PUBLIC "${SW_LZ4_DIR}")

set(SW_FONT_SOURCES sw_ui_images.cpp sw_modfont.cpp acnh_tex.cpp "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp")
# Game variants (sw_variant.h, generated from tools/pokemon-sword/sw_variants.py): one source tree,
# one module per title id, like Brilliant Diamond / Shining Pearl above. The importer and the module
# ABI bind a package to one title, so a twin is its own library: the same sources, its title as the
# library name, and SW_VARIANT_<KEY>=1 selecting its record (the module static_asserts that the
# record's title id is this TITLE).
#   sw_add_variant_module(<target> <title id> [<compile definition>...])
function(sw_add_variant_module target title)
    dsmod_add_module(${target} EXCLUDE_FROM_ALL
        TITLE ${title}
        SOURCES 0100ABF008968000.cpp ${SW_FONT_SOURCES}
        EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions
        INCLUDE_DIRECTORIES "${EDEN_NLOHMANN_JSON_INCLUDE_DIR}" "${EDEN_SOURCE_ROOT}/externals/bc_decoder"
        COMPILE_DEFINITIONS SW_MODULE_TITLE_ID=0x${title}ULL ${ARGN})
    target_link_libraries(${target} PRIVATE sw-archive-lz4)
    # No absolute build-host path in the DWARF of even the unstripped local build (review P2; the
    # packaged .so is stripped and checked by tools/build_dualscreen_package.py as well).
    target_compile_options(${target} PRIVATE "-fdebug-prefix-map=$ENV{HOME}=~")
endfunction()
sw_add_variant_module(dsmod-pokemon-sword 0100ABF008968000)
# Pokemon Shield: the same sources with the Shield record (package packages/PokemonShield).
sw_add_variant_module(dsmod-pokemon-shield 01008DB008C2C000 SW_VARIANT_SHIELD=1)
if(BUILD_TESTING AND NOT ANDROID)
    # 0100ABF008968000.cpp is compiled into this test too (Dread's own test does the same, see
    # dsmod-dread-test above) so TestBuildMatchPublishedEverySample can drive the real
    # eden_dsmod_get_module()->create()/sample()/destroy() entry points, not a reimplementation.
    dsmod_add_test(dsmod-pokemon-sword-reader KEEP_ASSERTS
        SOURCES 0100ABF008968000_test.cpp 0100ABF008968000.cpp ${SW_FONT_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_NLOHMANN_JSON_INCLUDE_DIR}" "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    dsmod_add_test(dsmod-pokemon-sword-reader-live KEEP_ASSERTS
        SOURCES 0100ABF008968000_reader_test.cpp)
    # The same two binaries' checks against real bytes: a private save's blocks (SW_FIXTURES_DIR)
    # and the player's romfs (SW_ROMFS_DIR), neither in this repository; skipped without them.
    add_test(NAME dsmod-pokemon-sword-reader-private COMMAND dsmod-pokemon-sword-reader-test --private-data)
    add_test(NAME dsmod-pokemon-sword-reader-live-private COMMAND dsmod-pokemon-sword-reader-live-test --private-data)
    set_tests_properties(dsmod-pokemon-sword-reader-private dsmod-pokemon-sword-reader-live-private
        PROPERTIES SKIP_RETURN_CODE 77)
    dsmod_add_test(dsmod-pokemon-sword-portrait KEEP_ASSERTS
        SOURCES sw_trainer_portrait_test.cpp)
    dsmod_add_test(dsmod-pokemon-sword-portrait-control KEEP_ASSERTS
        SOURCES sw_portrait_control_test.cpp)
    dsmod_add_test(dsmod-pokemon-sword-map-selection KEEP_ASSERTS
        SOURCES sw_map_selection_test.cpp)
    # Route list (Town Map Wild Pokemon row + grid): baked encounter table lookup, weather mapping,
    # species sets vs the research dump, post-game levels, unlabelled zones selectable.
    dsmod_add_test(dsmod-pokemon-sword-route KEEP_ASSERTS
        SOURCES sw_route_test.cpp)
    # Companion language: MessagePath per language, string table completeness (every key in every
    # language, format codes, font coverage), French module text and a French name decode.
    dsmod_add_test(dsmod-pokemon-sword-lang KEEP_ASSERTS
        SOURCES sw_lang_test.cpp)
    # Japanese font (sw_modfont): BFOTF decode on a synthetic container, a rasterised atlas from a
    # synthetic font-free path, the BFFNT rebuild's metrics, and (with SW_ROMFS_DIR set to an
    # extracted romfs) every ja / ja-kana string's glyphs in the real FOT-RodinNTLGPro-DB face.
    # tools/pokemon-sword/ja_font_metrics.json (offline text fit): not a test, never packaged.
    add_executable(sw-font-metrics-tool EXCLUDE_FROM_ALL sw_modfont_tool.cpp ${SW_FONT_SOURCES})
    target_compile_features(sw-font-metrics-tool PRIVATE cxx_std_20)
    target_include_directories(sw-font-metrics-tool PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${EDEN_SOURCE_ROOT}/src"
        "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    dsmod_add_test(dsmod-pokemon-sword-font KEEP_ASSERTS
        SOURCES sw_modfont_test.cpp ${SW_FONT_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    # Native battle menu cursor chain (top -> bottom sync), fake guest memory.
    dsmod_add_test(dsmod-pokemon-sword-battle-cursor KEEP_ASSERTS
        SOURCES sw_battle_cursor_test.cpp)
    # Guest helper (direct battle commands): mailbox protocol with a fake mailbox/clock, tap-time
    # preconditions, and the shipped load-plan's stub encoding against sw_helper_mailbox.h.
    dsmod_add_test(dsmod-pokemon-sword-helper KEEP_ASSERTS
        SOURCES sw_helper_mailbox_test.cpp
        INCLUDE_DIRECTORIES "${EDEN_NLOHMANN_JSON_INCLUDE_DIR}")
    # Variant record: the generated record against sw_variants.py's values, the build gate through
    # it, and every main offset the module compares against at its verified Sword 1.3.2 value.
    dsmod_add_test(dsmod-pokemon-sword-variant KEEP_ASSERTS
        SOURCES sw_variant_test.cpp)
    # Pattern resolvers (tools/pokemon-sword/sw_sigscan.py): synthetic AArch64 images for every site
    # kind, the variant config's consistency and the generated header being current; with
    # SWORD_NSO set to the player's 1.3.2 exefs/main, every signature must find its verified
    # offset there (skipped without it).
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND)
        add_test(NAME dsmod-pokemon-sword-sigscan
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/pokemon-sword/test_sigscan.py")
        add_test(NAME dsmod-pokemon-sword-sigscan-main
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/pokemon-sword/test_sigscan.py" --main)
        set_tests_properties(dsmod-pokemon-sword-sigscan-main PROPERTIES SKIP_RETURN_CODE 77)
        # F13: no text copied from the game in the manifest, the module sources or the built
        # module (tools/pokemon-sword/check_no_game_text.py); needs SW_ROMFS_DIR (skipped without).
        add_test(NAME dsmod-pokemon-sword-no-game-text
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/pokemon-sword/check_no_game_text.py"
                    --module "$<TARGET_FILE:dsmod-pokemon-sword>")
        set_tests_properties(dsmod-pokemon-sword-no-game-text PROPERTIES SKIP_RETURN_CODE 77)
    endif()
    # Shield twins (SW_VARIANT_SHIELD=1): the variant record and its offsets, the Shield route
    # tables (encount_t) against the research decoder's dump of the Shield romfs, the signature
    # scan on the Shield 1.3.2 main (SHIELD_NSO) and no game text in the Shield module and manifest
    # (SHIELD_ROMFS_DIR = the Shield romfs). Skipped like their Sword twins without those inputs.
    dsmod_add_test(dsmod-pokemon-shield-variant KEEP_ASSERTS
        SOURCES sw_variant_test.cpp
        COMPILE_DEFINITIONS SW_VARIANT_SHIELD=1)
    dsmod_add_test(dsmod-pokemon-shield-route KEEP_ASSERTS
        SOURCES sw_route_test.cpp
        COMPILE_DEFINITIONS SW_VARIANT_SHIELD=1)
    # The shared readers / phase machine, the native battle cursor and the guest-helper protocol on
    # the Shield record (its own main offsets), so a fix is proven on both variants.
    dsmod_add_test(dsmod-pokemon-shield-reader-live KEEP_ASSERTS
        SOURCES 0100ABF008968000_reader_test.cpp
        COMPILE_DEFINITIONS SW_VARIANT_SHIELD=1)
    dsmod_add_test(dsmod-pokemon-shield-battle-cursor KEEP_ASSERTS
        SOURCES sw_battle_cursor_test.cpp
        COMPILE_DEFINITIONS SW_VARIANT_SHIELD=1)
    dsmod_add_test(dsmod-pokemon-shield-helper KEEP_ASSERTS
        SOURCES sw_helper_mailbox_test.cpp
        INCLUDE_DIRECTORIES "${EDEN_NLOHMANN_JSON_INCLUDE_DIR}"
        COMPILE_DEFINITIONS SW_VARIANT_SHIELD=1)
    if(Python3_FOUND)
        add_test(NAME dsmod-pokemon-shield-sigscan-main
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/pokemon-sword/test_sigscan.py" --main --variant shield)
        set_tests_properties(dsmod-pokemon-shield-sigscan-main PROPERTIES SKIP_RETURN_CODE 77)
        add_test(NAME dsmod-pokemon-shield-no-game-text
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/pokemon-sword/check_no_game_text.py"
                    --variant shield --romfs-env SHIELD_ROMFS_DIR
                    --module "$<TARGET_FILE:dsmod-pokemon-shield>")
        set_tests_properties(dsmod-pokemon-shield-no-game-text PROPERTIES SKIP_RETURN_CODE 77)
    endif()
endif()

# Encounter readers are shared by the reader tests and each variant's route tests.
if(BUILD_TESTING AND NOT ANDROID)
    foreach(target dsmod-pokemon-sword-reader-test dsmod-pokemon-sword-reader-live-test
                   dsmod-pokemon-shield-reader-live-test dsmod-pokemon-sword-route-test dsmod-pokemon-shield-route-test
                   dsmod-pokemon-sword-font-test sw-font-metrics-tool)
        target_link_libraries(${target} PRIVATE sw-archive-lz4)
    endforeach()
    foreach(variant sword shield)
        add_test(NAME dsmod-pokemon-${variant}-route-romfs
                 COMMAND dsmod-pokemon-${variant}-route-test --romfs)
        set_tests_properties(dsmod-pokemon-${variant}-route-romfs PROPERTIES SKIP_RETURN_CODE 77)
    endforeach()
endif()

if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-pokemon-sword-ui-images KEEP_ASSERTS
        SOURCES sw_ui_images_test.cpp sw_ui_images.cpp acnh_tex.cpp
                "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    target_link_libraries(dsmod-pokemon-sword-ui-images-test PRIVATE sw-archive-lz4)
    add_test(NAME dsmod-pokemon-sword-ui-images-romfs COMMAND dsmod-pokemon-sword-ui-images-test --romfs)
    set_tests_properties(dsmod-pokemon-sword-ui-images-romfs PROPERTIES SKIP_RETURN_CODE 77)
endif()

if(BUILD_TESTING AND NOT ANDROID AND Python3_Interpreter_FOUND)
    add_test(NAME dsmod-pokemon-sword-ui-geometry
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/pokemon-sword/gen_ui_geometry.py" --check)
endif()

# Cult of the Lamb 1.5.27 and 1.5.28 (same main build): status pages and follower commands, with
# art, font and text from the player's romfs through the Chained Echoes Unity reader. The commands
# run in the guest helper in native/helper/cotl (packages/CultOfTheLamb/dualscreen/guest).
set(COTL_SOURCES cotl_guest.cpp cotl_snapshot.cpp cotl_publish.cpp cotl_i2.cpp cotl_terms.cpp
    cotl_problems.cpp cotl_quests.cpp cotl_icons.cpp cotl_dungeon_map.cpp cotl_equipment.cpp
    cotl_font.cpp cotl_spine_atlas.cpp cotl_actions.cpp cotl_follower_portrait.cpp
    ${CE_UNITY_SOURCES})
dsmod_add_module(dsmod-cotl EXCLUDE_FROM_ALL TITLE 01002E7016C46000
    SOURCES 01002E7016C46000.cpp ${COTL_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions
    INCLUDE_DIRECTORIES ${CE_UNITY_INCLUDE_DIRECTORIES})
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-cotl-module KEEP_ASSERTS
        SOURCES cotl_test_main.cpp cotl_guest_test.cpp cotl_module_test.cpp cotl_snapshot_test.cpp
            cotl_publish_test.cpp cotl_i2_test.cpp cotl_terms_test.cpp cotl_problems_test.cpp
            cotl_quests_test.cpp cotl_icons_test.cpp cotl_dungeon_map_test.cpp cotl_font_test.cpp
            cotl_spine_atlas_test.cpp cotl_actions_test.cpp cotl_follower_portrait_test.cpp
            01002E7016C46000.cpp ${COTL_SOURCES}
        INCLUDE_DIRECTORIES ${CE_UNITY_INCLUDE_DIRECTORIES})
endif()

# Kirby's Return to Dream Land Deluxe: pictures, fonts and models decoded from the player's romfs, whose
# archives are zstd or LZ4 frames, so LZ4's frame decoder is compiled in next to the zstd decoder.
file(GLOB KIRBY_LZ4_LIB LIST_DIRECTORIES true "${EDEN_CPM_CACHE}/lz4/*/lib")
list(LENGTH KIRBY_LZ4_LIB lz4_count)
if(NOT lz4_count EQUAL 1)
    message(FATAL_ERROR "Expected one lz4 source in ${EDEN_CPM_CACHE}/lz4; configure the compatible Eden Duo checkout first")
endif()
list(GET KIRBY_LZ4_LIB 0 KIRBY_LZ4_LIB)
set(KIRBY_LZ4_SOURCES
    "${KIRBY_LZ4_LIB}/lz4.c"
    "${KIRBY_LZ4_LIB}/lz4hc.c"
    "${KIRBY_LZ4_LIB}/lz4frame.c"
    "${KIRBY_LZ4_LIB}/xxhash.c")
set_source_files_properties(${KIRBY_LZ4_SOURCES} PROPERTIES COMPILE_DEFINITIONS "XXH_NAMESPACE=KIRBY_LZ4_")
set(KIRBY_MODULE_SOURCES
    01006B601380E000.cpp
    kirby_art.cpp
    kirby_art.h
    kirby_assets.cpp
    kirby_assets.h
    kirby_bfres.h
    kirby_chara.cpp
    kirby_chara.h
    kirby_colour.cpp
    kirby_colour.h
    kirby_draw.cpp
    kirby_draw.h
    kirby_files.cpp
    kirby_files.h
    kirby_font.cpp
    kirby_font.h
    kirby_fx.cpp
    kirby_fx.h
    kirby_gates.cpp
    kirby_gates.h
    kirby_layout.cpp
    kirby_layout.h
    kirby_mago.cpp
    kirby_mago.h
    kirby_modes.cpp
    kirby_modes.h
    kirby_paint.h
    kirby_planet.cpp
    kirby_planet.h
    kirby_soul.cpp
    kirby_soul.h
    third_party/stb_truetype.h
    "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
    ${WONDER_ZSTD_SOURCES}
    ${KIRBY_LZ4_SOURCES})
# EDEN_KIRBY_BUILD_DEV compiles in the research tools (memory scans driven by gen_manifest.py --dev and user:*.txt
# probe files); the release module leaves them out.
option(EDEN_KIRBY_BUILD_DEV "Include the Kirby research tools" OFF)
dsmod_add_module(dsmod-kirby EXCLUDE_FROM_ALL
    TITLE 01006B601380E000
    SOURCES ${KIRBY_MODULE_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder" "${WONDER_ZSTD_LIB}" "${KIRBY_LZ4_LIB}"
    COMPILE_DEFINITIONS KIRBY_DEV=$<BOOL:${EDEN_KIRBY_BUILD_DEV}>)
if(BUILD_TESTING AND NOT ANDROID)
    # the colour presets' names: the mask characters' from Name/Omen.msbt (synthetic files, no game data)
    dsmod_add_test(dsmod-kirby-names KEEP_ASSERTS
        SOURCES kirby_names_test.cpp kirby_colour.cpp kirby_assets.cpp
            "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp" ${WONDER_ZSTD_SOURCES} ${KIRBY_LZ4_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder" "${WONDER_ZSTD_LIB}" "${KIRBY_LZ4_LIB}")
endif()
if(BUILD_TESTING AND NOT ANDROID)
    # the module table, the build gate and the actions it accepts, without a game; the -dev build (KIRBY_DEV, the
    # research tools) must keep compiling and accept the research actions the release build refuses
    dsmod_add_test(dsmod-kirby-module KEEP_ASSERTS
        SOURCES kirby_module_test.cpp ${KIRBY_MODULE_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder" "${WONDER_ZSTD_LIB}" "${KIRBY_LZ4_LIB}"
        COMPILE_DEFINITIONS KIRBY_DEV=0)
    dsmod_add_test(dsmod-kirby-module-dev KEEP_ASSERTS
        SOURCES kirby_module_test.cpp ${KIRBY_MODULE_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder" "${WONDER_ZSTD_LIB}" "${KIRBY_LZ4_LIB}"
        COMPILE_DEFINITIONS KIRBY_DEV=1)
endif()
if(BUILD_TESTING AND NOT ANDROID AND Python3_Interpreter_FOUND)
    # the committed manifest and effect plans are what tools/kirby/gen_manifest.py makes
    add_test(NAME dsmod-kirby-manifest
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/kirby/gen_manifest.py" --check)
endif()

# RE4 uses the same BC decoder as the other companions, on both module platforms.
set(RE4_ASSET_SOURCES re4_geometry.cpp re4_font.cpp re4_ui_assets.cpp re4_inventory_assets.cpp re4_map_sprites.cpp re4_map_assets.cpp re4_assets.cpp re4_names.cpp "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp")
# Keep the reference raster/compositor arithmetic separate on both host and ARM64.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    set_source_files_properties(re4_inventory_assets.cpp re4_ui_assets.cpp re4_map_assets.cpp re4_map_sprites.cpp re4_assets.cpp
        PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
endif()
if(ANDROID)
    set(RE4_ZLIB z)
else()
    find_package(ZLIB REQUIRED)
    set(RE4_ZLIB ZLIB::ZLIB)
endif()
# Resident Evil 4 Switch 1.0.2: readers + leased native HUD helper, runtime 25 / ABI 1.
dsmod_add_module(dsmod-resident-evil-4 EXCLUDE_FROM_ALL TITLE 010099A00BC1E000
    SOURCES 010099A00BC1E000.cpp re4_reader.h re4_hud_host.h re4_slots.h re4_map_bounds.h
            re4_case_art.h re4_keys_metadata.h re4_equip.h ${RE4_ASSET_SOURCES}
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder"
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions)
target_link_libraries(dsmod-resident-evil-4 PRIVATE ${RE4_ZLIB})
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-resident-evil-4 KEEP_ASSERTS
        SOURCES 010099A00BC1E000_test.cpp 010099A00BC1E000.cpp re4_reader.h re4_hud_host.h
                re4_slots.h re4_map_bounds.h re4_case_art.h re4_keys_metadata.h re4_equip.h ${RE4_ASSET_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    target_link_libraries(dsmod-resident-evil-4-test PRIVATE ${RE4_ZLIB})
endif()
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-re4-hud-guest KEEP_ASSERTS SOURCES re4_hud_tick_test.cpp)
    add_executable(dsmod-re4-equip-guest-test re4_equip_tick_test.cpp)
    add_test(NAME dsmod-re4-equip-guest COMMAND dsmod-re4-equip-guest-test)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME dsmod-resident-evil-4-package
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/resident-evil-4/package_test.py")
endif()

if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-re4-assets KEEP_ASSERTS
        SOURCES re4_assets_test.cpp 010099A00BC1E000.cpp ${RE4_ASSET_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    target_link_libraries(dsmod-re4-assets-test PRIVATE ${RE4_ZLIB})
    add_test(NAME dsmod-re4-assets-fixture COMMAND dsmod-re4-assets-test --fixture)
    set_tests_properties(dsmod-re4-assets-fixture PROPERTIES SKIP_RETURN_CODE 77)
endif()
if(BUILD_TESTING AND NOT ANDROID)
    add_test(NAME dsmod-re4-assets-golden COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_LIST_DIR}/../../tools/resident-evil-4/asset_golden_test.py"
        "$<TARGET_FILE:dsmod-re4-assets-test>")
    set_tests_properties(dsmod-re4-assets-golden PROPERTIES SKIP_RETURN_CODE 77)
endif()

if(BUILD_TESTING AND NOT ANDROID)
    add_test(NAME dsmod-re4-map-assets-golden COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_LIST_DIR}/../../tools/resident-evil-4/map_asset_golden_test.py"
        "$<TARGET_FILE:dsmod-re4-assets-test>")
    set_tests_properties(dsmod-re4-map-assets-golden PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME dsmod-re4-inventory-ui-golden COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_LIST_DIR}/../../tools/resident-evil-4/inventory_ui_golden_test.py"
        "$<TARGET_FILE:dsmod-re4-assets-test>")
    set_tests_properties(dsmod-re4-inventory-ui-golden PROPERTIES SKIP_RETURN_CODE 77)
endif()

if(BUILD_TESTING AND NOT ANDROID)
    add_test(NAME dsmod-re4-font-golden COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_LIST_DIR}/../../tools/resident-evil-4/font_golden_test.py"
        "$<TARGET_FILE:dsmod-re4-assets-test>")
    set_tests_properties(dsmod-re4-font-golden PROPERTIES SKIP_RETURN_CODE 77)
endif()

if(BUILD_TESTING AND NOT ANDROID)
    add_test(NAME dsmod-re4-clean-build COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_LIST_DIR}/../../tools/resident-evil-4/clean_build_test.py"
        --sdk "${EDEN_SOURCE_ROOT}" --cache "${EDEN_CPM_CACHE}"
        --fmt "${EDEN_FMT_INCLUDE_DIR}" --json "${EDEN_NLOHMANN_JSON_INCLUDE_DIR}")
    add_test(NAME dsmod-re4-geometry-golden COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_LIST_DIR}/../../tools/resident-evil-4/geometry_golden_test.py"
        "$<TARGET_FILE:dsmod-re4-assets-test>")
    set_tests_properties(dsmod-re4-geometry-golden PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME dsmod-re4-names-golden COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_LIST_DIR}/../../tools/resident-evil-4/names_golden_test.py"
        "$<TARGET_FILE:dsmod-re4-assets-test>")
    set_tests_properties(dsmod-re4-names-golden PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME dsmod-re4-repo-hygiene COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_LIST_DIR}/../../tools/resident-evil-4/repo_hygiene_test.py")
endif()

# The Legend of Zelda: Skyward Sword HD 1.0.1: runtime decoders for the game's Wii-era art (U8,
# GX TPL, RFNT, LZ11 stage archives + KCL area maps). The game values are declarative points.
dsmod_add_module(dsmod-sshd EXCLUDE_FROM_ALL TITLE 01002DA013484000
    SOURCES 01002DA013484000.cpp sshd_art.cpp sshd_dpad.cpp sshd_hudhide.cpp
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions)
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-sshd-art KEEP_ASSERTS SOURCES sshd_art_test.cpp sshd_art.cpp sshd_dpad.cpp)
    dsmod_add_test(dsmod-sshd-dungeon-map KEEP_ASSERTS SOURCES sshd_dungeon_map_test.cpp
        01002DA013484000.cpp sshd_art.cpp sshd_dpad.cpp sshd_hudhide.cpp)
    dsmod_add_test(dsmod-sshd-beacon KEEP_ASSERTS SOURCES sshd_beacon_test.cpp
        01002DA013484000.cpp sshd_art.cpp sshd_dpad.cpp sshd_hudhide.cpp)
    dsmod_add_test(dsmod-sshd-crystal KEEP_ASSERTS SOURCES sshd_crystal_test.cpp
        01002DA013484000.cpp sshd_art.cpp sshd_dpad.cpp sshd_hudhide.cpp)
    dsmod_add_test(dsmod-sshd-pouch KEEP_ASSERTS SOURCES sshd_pouch_test.cpp
        01002DA013484000.cpp sshd_art.cpp sshd_dpad.cpp sshd_hudhide.cpp)
    dsmod_add_test(dsmod-sshd-spin KEEP_ASSERTS SOURCES sshd_spin_test.cpp
        01002DA013484000.cpp sshd_art.cpp sshd_dpad.cpp sshd_hudhide.cpp)
    dsmod_add_test(dsmod-sshd-ltoggle KEEP_ASSERTS SOURCES sshd_ltoggle_test.cpp
        01002DA013484000.cpp sshd_art.cpp sshd_dpad.cpp sshd_hudhide.cpp)
    dsmod_add_test(dsmod-sshd-dpad KEEP_ASSERTS SOURCES sshd_dpad_test.cpp
        01002DA013484000.cpp sshd_art.cpp sshd_dpad.cpp sshd_hudhide.cpp)
    dsmod_add_test(dsmod-sshd-markers KEEP_ASSERTS SOURCES sshd_markers_test.cpp
        01002DA013484000.cpp sshd_art.cpp sshd_dpad.cpp sshd_hudhide.cpp)
    dsmod_add_test(dsmod-sshd-hudhide KEEP_ASSERTS SOURCES sshd_hudhide_test.cpp
        01002DA013484000.cpp sshd_art.cpp sshd_dpad.cpp sshd_hudhide.cpp)
    dsmod_add_test(dsmod-sshd-dungeon KEEP_ASSERTS SOURCES sshd_dungeon_test.cpp
        01002DA013484000.cpp sshd_art.cpp sshd_dpad.cpp sshd_hudhide.cpp)
    dsmod_add_test(dsmod-sshd-story KEEP_ASSERTS SOURCES sshd_story_test.cpp)
    dsmod_add_test(dsmod-sshd-cone KEEP_ASSERTS SOURCES sshd_cone_test.cpp)
    dsmod_add_test(dsmod-sshd-stroke KEEP_ASSERTS SOURCES sshd_stroke_test.cpp)
    dsmod_add_test(dsmod-sshd-trail KEEP_ASSERTS SOURCES sshd_trail_test.cpp
        01002DA013484000.cpp sshd_art.cpp sshd_dpad.cpp sshd_hudhide.cpp)
    dsmod_add_test(dsmod-sshd-menugate KEEP_ASSERTS SOURCES sshd_menugate_test.cpp
        01002DA013484000.cpp sshd_art.cpp sshd_dpad.cpp sshd_hudhide.cpp)
    dsmod_add_test(dsmod-sshd-swipe KEEP_ASSERTS SOURCES sshd_swipe_test.cpp
        01002DA013484000.cpp sshd_art.cpp sshd_dpad.cpp sshd_hudhide.cpp)
endif()

# FINAL FANTASY RESONANCE 1.0.1 (update): party, items, quests, live map and battle panel; battle commands
# by touch through button presses; fast travel, item use, equipment, quest tracking and menu sounds through the package's guest helper
# (native/helper/ffr_guest_helper.S, tools/ffr/build_helper_plan.py). Art, fonts and English text are decoded at runtime from the
# player's own FFRS-Switch.utoc/.ucas and FFRS-Switch.pak (Oodle via the vendored ooz).
set(FFR_CORE_SOURCES
    ffr_assets.cpp
    ffr_assets.h
    ffr_draw.cpp
    ffr_draw.h
    ffr_pages.cpp
    ffr_pages.h
    ffr_reader.cpp
    ffr_reader.h
    third_party/stb_truetype.h
    "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
    ${DQ3_OOZ_SOURCES})
dsmod_add_module(dsmod-ffr EXCLUDE_FROM_ALL
    TITLE 0100606026F12000
    SOURCES 0100606026F12000.cpp ${FFR_CORE_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-ffr KEEP_ASSERTS
        SOURCES 0100606026F12000_test.cpp ffr_session_test.cpp ${FFR_CORE_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME dsmod-ffr-manifest COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/ffr_manifest_test.py" $<TARGET_FILE:dsmod-ffr-test>)
endif()

# OCTOPATH TRAVELER 1.0.5 (v327680): journey, party, tales, world map, battle and a treasure finder, read through the game's own Unreal
# reflection data. Items and gear by touch go through a helper in the package's patches (native/helper/ot1_guest_helper.S).
# Art, fonts, tables and English text are decoded at runtime from the player's own Kingship-Switch paks. Test: no game files needed.
set(OT1_CORE_SOURCES
    ot1_area.cpp
    ot1_area.h
    ot1_map.cpp
    ot1_map.h
    ot1_tales.cpp
    ot1_tales.h
    ot1_touch.cpp
    ot1_touch.h
    ot1_data.cpp
    ot1_data.h
    ot1_files.cpp
    ot1_files.h
    ot1_pages.cpp
    ot1_pages.h
    ot1_reader.cpp
    ot1_reader.h
    ffr_draw.cpp
    ffr_draw.h
    third_party/stb_truetype.h
    "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp")
dsmod_add_module(dsmod-octopath-traveler EXCLUDE_FROM_ALL
    TITLE 010057D006492000
    SOURCES 010057D006492000.cpp ${OT1_CORE_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-octopath-traveler KEEP_ASSERTS
        SOURCES 010057D006492000_test.cpp 010057D006492000.cpp ${OT1_CORE_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
endif()

# The Legend of Zelda: Tears of the Kingdom 1.4.3 (v720896): read-only status, map, items. Reads the GameData
# manager and the player actor; art, font and text come from an art pack the player builds from their own game
# (tools/totk/make_art.py), nothing is decoded in the module. Test: no game files needed.
dsmod_add_module(dsmod-totk EXCLUDE_FROM_ALL
    TITLE 0100F2C0115B6000
    SOURCES 0100F2C0115B6000.cpp totk_gamedata.h
    EXPORTS eden_dsmod_get_module)
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-totk KEEP_ASSERTS SOURCES 0100F2C0115B6000_test.cpp 0100F2C0115B6000.cpp)
endif()

# The Legend of Zelda: Tears of the Kingdom 1.2.0 and 1.4.3 (title 0100F2C0115B6000): Purah Pad edition (Sickops).
# Icons, map tiles, game font and localized text are decoded at runtime from the player's own RomFS.
# Same title as dsmod-totk, so the library goes to its own folder (totk-purahpad/0100F2C0115B6000.so)
# and both targets can be built in one tree.
dsmod_add_module(dsmod-totk-purahpad EXCLUDE_FROM_ALL
    TITLE 0100F2C0115B6000
    SOURCES totk_purahpad.cpp totk_assets.cpp totk_assets.h
        totk_bonus_data.h totk_boss_data.h totk_bridge.h totk_combat_data.h
        totk_data.h totk_extra_data.h totk_i18n.h totk_icon_aliases.h
        totk_korok_hashes.h totk_msbt.h totk_quest_coords.h
        totk_recipes.h totk_recipes_catalog.h totk_warp_unlock.h
        ${WONDER_ZSTD_SOURCES}
        "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder" "${WONDER_ZSTD_LIB}" "${WONDER_ZSTD_LIB}/common")
set_target_properties(dsmod-totk-purahpad PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/totk-purahpad")
if(ANDROID)
    target_link_libraries(dsmod-totk-purahpad PRIVATE log)
endif()
if(BUILD_TESTING AND NOT ANDROID)
    add_executable(dsmod-totk-purahpad-test totk_purahpad_test.cpp)
    target_compile_features(dsmod-totk-purahpad-test PRIVATE cxx_std_20)
    target_include_directories(dsmod-totk-purahpad-test PRIVATE "${EDEN_SOURCE_ROOT}/src")
    target_link_libraries(dsmod-totk-purahpad-test PRIVATE dsmod-totk-purahpad)
    add_test(NAME dsmod-totk-purahpad COMMAND dsmod-totk-purahpad-test)
endif()

# Digimon Story Time Stranger 1.2.2 (build 135C83CDEA06AEC2): the Time Stranger Field Guide. Game pictures,
# the game's menu font, game text and the guide's game data (prices, item descriptions, chests, wild Digimon,
# side-quest rewards) are read at runtime from the player's own app_0 / app_text01 archives; the package ships
# identifiers only (tools/digimon-time-stranger). Test: synthetic tables, no game files needed. The same test
# program is the harness tools/digimon-time-stranger/check_gamedata.py runs against your own game files.
dsmod_add_module(dsmod-dsts EXCLUDE_FROM_ALL
    TITLE 010062E01FE0C000
    SOURCES 010062E01FE0C000.cpp 010062E01FE0C000_font.inc 010062E01FE0C000_data.inc
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions)
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-dsts KEEP_ASSERTS SOURCES 010062E01FE0C000_test.cpp 010062E01FE0C000.cpp)
endif()

# Pokemon Mystery Dungeon: Rescue Team DX 1.0.1 (builds 9DDA1EFEEF70DE46, CA19D0695861144B and 3AB632DEE82D5944): Explorer's Journal.
# Pictures, the game's font, text and the guide's game data (camps, dungeons, items, Wonder Mail) are read at
# runtime from the player's own romfs and asset bundles; the package ships identifiers, offsets and hashes only
# (tools/rescue-team-dx). Test: synthetic tables, no game files needed.
dsmod_add_module(dsmod-rtdx EXCLUDE_FROM_ALL
    TITLE 01003D200BAA2000
    SOURCES 01003D200BAA2000.cpp rtdx_art.cpp rtdx_db.cpp rtdx_ui.cpp
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions)
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-rtdx KEEP_ASSERTS SOURCES 01003D200BAA2000_test.cpp 01003D200BAA2000.cpp rtdx_art.cpp rtdx_ui.cpp)
endif()
if(BUILD_TESTING AND NOT ANDROID AND Python3_Interpreter_FOUND)
    add_test(NAME dsmod-rtdx-package
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/rescue-team-dx/check_package.py")
    set_tests_properties(dsmod-rtdx-package PROPERTIES SKIP_RETURN_CODE 77)
endif()

# Pokemon Legends: Arceus 1.1.1: map and guarded native throw selector; reuse the companion BNTX decoder.
set(PLA_SOURCES 01001F5010DFA000.cpp pla_font.cpp pla_packed_ui.cpp ${DQ3_OOZ_SOURCES} acnh_tex.cpp
    "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp")
dsmod_add_module(dsmod-pokemon-legends-arceus EXCLUDE_FROM_ALL TITLE 01001F5010DFA000
    SOURCES ${PLA_SOURCES}
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder"
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions)
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-pokemon-legends-arceus-helper KEEP_ASSERTS SOURCES pla_select_test.cpp)
    dsmod_add_test(dsmod-pokemon-legends-arceus-battle KEEP_ASSERTS SOURCES pla_battle_page_test.cpp)
    dsmod_add_test(dsmod-pokemon-legends-arceus KEEP_ASSERTS
        SOURCES pla_test.cpp ${PLA_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    add_test(NAME dsmod-pokemon-legends-arceus-romfs COMMAND dsmod-pokemon-legends-arceus-test --romfs)
    set_tests_properties(dsmod-pokemon-legends-arceus-romfs PROPERTIES SKIP_RETURN_CODE 77)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME dsmod-pokemon-legends-arceus-party-private
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/pokemon-legends-arceus/private_party_test.py" $<TARGET_FILE:dsmod-pokemon-legends-arceus-test>)
    set_tests_properties(dsmod-pokemon-legends-arceus-party-private PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME dsmod-pokemon-legends-arceus-metadata-private
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/pokemon-legends-arceus/private_pokemon_metadata_test.py")
    set_tests_properties(dsmod-pokemon-legends-arceus-metadata-private PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME dsmod-pokemon-legends-arceus-pokedex-private
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/pokemon-legends-arceus/private_pokedex_test.py")
    set_tests_properties(dsmod-pokemon-legends-arceus-pokedex-private PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME dsmod-pokemon-legends-arceus-pokedex-text-private
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/pokemon-legends-arceus/private_pokedex_text_test.py")
    set_tests_properties(dsmod-pokemon-legends-arceus-pokedex-text-private PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME dsmod-pokemon-legends-arceus-asset-cache
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/pokemon-legends-arceus/private_asset_cache_test.py")
    add_test(NAME dsmod-pokemon-legends-arceus-missions-private
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/pokemon-legends-arceus/private_missions_test.py" $<TARGET_FILE:dsmod-pokemon-legends-arceus-test>)
    set_tests_properties(dsmod-pokemon-legends-arceus-missions-private PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME dsmod-pokemon-legends-arceus-mission-page-private
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/pokemon-legends-arceus/private_mission_page_test.py")
    set_tests_properties(dsmod-pokemon-legends-arceus-mission-page-private PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME dsmod-pokemon-legends-arceus-recipes-private
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/pokemon-legends-arceus/private_recipes_test.py")
    set_tests_properties(dsmod-pokemon-legends-arceus-recipes-private PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME dsmod-pokemon-legends-arceus-blocks-private
        COMMAND dsmod-pokemon-legends-arceus-test --live-blocks)
    set_tests_properties(dsmod-pokemon-legends-arceus-blocks-private PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME dsmod-pokemon-legends-arceus-package
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/pokemon-legends-arceus/package_test.py")
endif()

if(BUILD_TESTING AND NOT ANDROID)
    add_test(NAME dsmod-pokemon-legends-arceus-helper-plan
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/pokemon-legends-arceus/helper_plan_test.py")
    add_test(NAME dsmod-pokemon-legends-arceus-plan-private
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/pokemon-legends-arceus/helper_plan_test.py" --nso)
    set_tests_properties(dsmod-pokemon-legends-arceus-plan-private PROPERTIES SKIP_RETURN_CODE 77)
endif()

# Xenoblade Chronicles X: Definitive Edition 1.0.2: party, Skell, map and battle pages, HUD hide, character switch and Board/Exit Skell.
# Runtime assets come only from the player's arh2/xbc1/LAHD/LAFT archive.
dsmod_add_module(dsmod-xcx EXCLUDE_FROM_ALL
    TITLE 0100453019AA8000
    SOURCES 0100453019AA8000.cpp xcx_reader.cpp xcx_profile.cpp xcx_assets.cpp xcx_view.cpp xcx_view_battle.cpp xcx_view_map.cpp xcx_avatar.cpp xcx_map.cpp xcx_maptiles.cpp xcx_mapbuilder.cpp xcx_segments.cpp
        xcx_model.cpp xcx_weapons.cpp xcx_still.cpp xcx_still_cache.cpp
        dread_mapgen_util.cpp ${WONDER_ZSTD_SOURCES}
        "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_write_extensions
    INCLUDE_DIRECTORIES "${WONDER_ZSTD_LIB}" "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
# The Settings page's "Companion Ver." is the package's own version (manifest.json "version").
set(XCX_MANIFEST "${CMAKE_CURRENT_LIST_DIR}/../../packages/XenobladeChroniclesXDefinitiveEdition/dualscreen/manifest.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${XCX_MANIFEST}")
file(READ "${XCX_MANIFEST}" XCX_MANIFEST_TEXT)
string(JSON XCX_COMPANION_VERSION GET "${XCX_MANIFEST_TEXT}" version)
target_compile_definitions(dsmod-xcx PRIVATE XCX_COMPANION_VERSION="${XCX_COMPANION_VERSION}")
# The offline preview's environment switches (XCX_BATTLE_FLAG, XCX_STILL, ...) exist only in the test tree.
if(BUILD_TESTING)
    target_compile_definitions(dsmod-xcx PRIVATE XCX_TEST_SWITCHES=1)
endif()
if(NOT ANDROID)
    add_executable(xcx-preview EXCLUDE_FROM_ALL ../../tools/xcx/preview.cpp xcx_reader.cpp xcx_profile.cpp)
    target_compile_features(xcx-preview PRIVATE cxx_std_20)
    target_include_directories(xcx-preview PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${EDEN_SOURCE_ROOT}/src" "${EDEN_NLOHMANN_JSON_INCLUDE_DIR}")
    target_link_libraries(xcx-preview PRIVATE ${CMAKE_DL_LIBS})
endif()
# Map page: which picture belongs to the player's area and the world -> map01 transform. The world
# map shows the continents the save has activity on and draws the others dark; XCX_MAP_FULL_ART=ON
# shows every continent.
option(XCX_MAP_FULL_ART "XCX: show all of the Mira world map (spoils unvisited continents)" OFF)
if(XCX_MAP_FULL_ART)
    target_compile_definitions(dsmod-xcx PRIVATE XCX_MAP_FULL_ART=1)
endif()
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-xcx-map KEEP_ASSERTS SOURCES xcx_map_test.cpp xcx_map.cpp)
    dsmod_add_test(dsmod-xcx-maptiles KEEP_ASSERTS SOURCES xcx_maptiles_test.cpp xcx_maptiles.cpp xcx_map.cpp xcx_reader.cpp xcx_profile.cpp)
    # Segments: synthetic checks always; with XCX_COMMON_BDAT (+ XCX_FLAGS_FRESH / XCX_FLAGS_PROGRESS)
    # the real lattices and flag areas are read too (header of xcx_segments_test.cpp).
    dsmod_add_test(dsmod-xcx-segments KEEP_ASSERTS
        SOURCES xcx_segments_test.cpp xcx_segments.cpp xcx_map.cpp)
endif()

# Board / Exit Skell guest helper: module-side mailbox client and Skell button controller against a
# fake mailbox, a fake guest and a fake clock; and the shipped format-2 plan against the assembly
# (tools/xcx/verify_helper_plan.py; with XCX_MAIN_IMG + XCX_NSO it also checks every byte and
# relocation target against the player's main image).
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-xcx-helper KEEP_ASSERTS SOURCES xcx_helper_mailbox_test.cpp)
    dsmod_add_test(dsmod-xcx-face KEEP_ASSERTS SOURCES xcx_face_test.cpp)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME dsmod-xcx-helper-plan
            COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_LIST_DIR}/../../tools/xcx/verify_helper_plan.py"
                    --plan-only)
        set_tests_properties(dsmod-xcx-helper-plan PROPERTIES SKIP_RETURN_CODE 77)
        # The relocated machine code run in Unicorn against fake game memory (every protocol path,
        # register/stack contract of the reproduced entry instruction). Skipped without unicorn.
        add_test(NAME dsmod-xcx-helper-emulation
            COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_LIST_DIR}/../../tools/xcx/emulate_helper.py")
        set_tests_properties(dsmod-xcx-helper-emulation PROPERTIES SKIP_RETURN_CODE 77)
    endif()
endif()

# Motion and haptics pass: the pure motion helpers (HP roll, picture fade, page-bind points) on a
# fake clock, and the manifest's motion/haptics contract (pages, page_binds, flags, limits).
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-xcx-motion KEEP_ASSERTS SOURCES xcx_motion_test.cpp)
    # Battle page content rules (live vs pending, chip, cards) on synthetic snapshots.
    dsmod_add_test(dsmod-xcx-battle KEEP_ASSERTS SOURCES xcx_battle_test.cpp)
    # Non-gameplay states (title / loading / live) and their 300 ms hold.
    dsmod_add_test(dsmod-xcx-lifecycle KEEP_ASSERTS SOURCES xcx_lifecycle_test.cpp)
    # Top-HUD hide on a fake game: the player's saved Mini-map value survives observer changes, read
    # failures and teardown while a commit is in flight.
    dsmod_add_test(dsmod-xcx-hud KEEP_ASSERTS SOURCES xcx_hud_test.cpp)
    # Party profile (PARTY-PROFILE-1): record/stat decoders always; with XCX_COMMON_BDAT +
    # XCX_COMMON_MS_BDAT the names resolve from the player's files, with XCX_SAVE_PAYLOAD (a decoded
    # gamedata payload) the fixture members' records decode to the native Status lists.
    dsmod_add_test(dsmod-xcx-profile KEEP_ASSERTS SOURCES xcx_profile_test.cpp xcx_profile.cpp)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME dsmod-xcx-manifest-motion
            COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_LIST_DIR}/../../tools/xcx/test_manifest_motion.py")
        add_test(NAME dsmod-xcx-manifest-map
            COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_LIST_DIR}/../../tools/xcx/test_manifest_map.py")
        # Battle tab: 5-slot tab bar on every page, the Battle page's rects, Battle Commands = +.
        add_test(NAME dsmod-xcx-manifest-battle
            COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_LIST_DIR}/../../tools/xcx/test_manifest_battle.py")
        # Non-gameplay states: wrong-build refusal on every page, Title/Loading tab gating, Settings rows.
        add_test(NAME dsmod-xcx-manifest-profile
            COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_LIST_DIR}/../../tools/xcx/test_manifest_profile.py")
        add_test(NAME dsmod-xcx-manifest-states
            COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_LIST_DIR}/../../tools/xcx/test_manifest_states.py")
    endif()
endif()

# Skell still: synthetic checks always; with XCX_ROMFS (the player's merged RomFS) the real
# fixture frames render, are measured against stored metrics, and the cache/cancel/refusal
# paths run on real data. See the header of xcx_still_test.cpp for the optional inputs.
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-xcx-still KEEP_ASSERTS
        SOURCES xcx_still_test.cpp xcx_still_cache.cpp xcx_still.cpp xcx_model.cpp xcx_weapons.cpp xcx_assets.cpp
            dread_mapgen_util.cpp ${WONDER_ZSTD_SOURCES}
            "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
        INCLUDE_DIRECTORIES "${WONDER_ZSTD_LIB}" "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    find_package(Threads)
    if(Threads_FOUND)
        target_link_libraries(dsmod-xcx-still-test PRIVATE Threads::Threads)
    endif()
endif()

# Avatar name and portrait: synthetic checks always; with XCX_ROMFS the BDAT hair/palette lookups
# and the Zanemato / Terra portraits run on the player's archive.
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-xcx-avatar KEEP_ASSERTS
        SOURCES xcx_avatar_test.cpp xcx_avatar.cpp xcx_reader.cpp xcx_profile.cpp xcx_assets.cpp
            dread_mapgen_util.cpp ${WONDER_ZSTD_SOURCES}
            "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
        INCLUDE_DIRECTORIES "${WONDER_ZSTD_LIB}" "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
endif()

# The model/still decoders as a library for the offline tools (xcx-model-probe, xcx-still-tool).
# The same sources are linked into dsmod-xcx, which renders the Skell still at run time from the
# player's own archive; nothing decoded is ever packaged.
add_library(xcx-model-data STATIC EXCLUDE_FROM_ALL xcx_model.cpp xcx_weapons.cpp xcx_still.cpp xcx_assets.cpp
    dread_mapgen_util.cpp ${WONDER_ZSTD_SOURCES}
    "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp")
target_compile_features(xcx-model-data PRIVATE cxx_std_20)
target_include_directories(xcx-model-data PUBLIC "${CMAKE_CURRENT_LIST_DIR}" "${EDEN_SOURCE_ROOT}/src"
    PRIVATE "${WONDER_ZSTD_LIB}" "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
if(NOT ANDROID)
    add_executable(xcx-model-probe EXCLUDE_FROM_ALL ../../tools/xcx/model_probe.cpp)
    target_compile_features(xcx-model-probe PRIVATE cxx_std_20)
    target_include_directories(xcx-model-probe PRIVATE "${EDEN_NLOHMANN_JSON_INCLUDE_DIR}")
    target_link_libraries(xcx-model-probe PRIVATE xcx-model-data)
    add_executable(xcx-still-tool EXCLUDE_FROM_ALL ../../tools/xcx/still_tool.cpp)
    target_compile_features(xcx-still-tool PRIVATE cxx_std_20)
    target_link_libraries(xcx-still-tool PRIVATE xcx-model-data)
endif()

# Mario & Luigi: Brothership 1.0.1 (main build BF0607AC795B593A): every picture, font and text decoded at runtime from
# the player's own IoStore and pak files (Oodle through the vendored ooz above, BC textures, stb_truetype).
# mlb_hook.s is not built here: tools/mlb/gen_load_plan.py assembles it into the package's load plan.
file(READ "${CMAKE_CURRENT_LIST_DIR}/../../packages/MarioAndLuigiBrothership/package.json" MLB_PACKAGE)
string(JSON MLB_VERSION GET "${MLB_PACKAGE}" version)
set(MLB_MODULE_SOURCES
    mlb_art.cpp mlb_art.h mlb_assets.cpp mlb_assets.h mlb_assets_battle.cpp mlb_assets_challenges.cpp
    mlb_assets_chart.cpp mlb_assets_field.cpp mlb_assets_items.cpp mlb_assets_missions.cpp
    mlb_assets_plugs.cpp mlb_assets_settings.cpp mlb_battle_art.cpp mlb_battle_art.h mlb_battle_layout.h
    mlb_battle_page.cpp mlb_battle_page.h mlb_challenge_art.cpp mlb_challenge_art.h mlb_challenge_page.cpp
    mlb_challenge_page.h mlb_chart.cpp mlb_chart.h mlb_field_art.cpp mlb_field_art.h mlb_field_page.cpp
    mlb_field_page.h mlb_fps.cpp mlb_fps.h mlb_game.cpp mlb_game.h mlb_game_battle.cpp mlb_game_challenges.cpp
    mlb_game_damage.cpp mlb_game_field.cpp mlb_game_gear.cpp mlb_game_items.cpp mlb_game_missions.cpp
    mlb_game_ocean.cpp mlb_game_plugs.cpp mlb_game_settings.cpp mlb_gear_page.cpp mlb_gear_page.h
    mlb_iostore.cpp mlb_iostore.h mlb_item_art.cpp mlb_item_art.h mlb_item_page.cpp mlb_item_page.h
    mlb_locres.cpp mlb_locres.h mlb_map_pins.cpp mlb_map_pins.h mlb_mission_art.cpp mlb_mission_art.h
    mlb_mission_page.cpp mlb_mission_page.h mlb_ocean_page.cpp mlb_ocean_page.h mlb_pak.cpp mlb_pak.h
    mlb_pin.cpp mlb_pin.h mlb_plug_art.cpp mlb_plug_art.h mlb_plug_page.cpp mlb_plug_page.h mlb_research.cpp
    mlb_research.h mlb_save_settings.cpp mlb_save_settings.h mlb_settings_page.cpp mlb_settings_page.h
    mlb_ship_art.cpp mlb_ship_art.h mlb_stats.cpp mlb_stats.h mlb_tables.cpp mlb_tables.h mlb_texture.cpp
    mlb_texture.h mlb_title.cpp mlb_title.h mlb_ue.cpp mlb_ue.h)
# EDEN_MLB_BUILD_DEV compiles in the research tools (the ue_* actions bound by gen_manifest.py --dev and
# user:ue_query.txt); the release module leaves them out.
option(EDEN_MLB_BUILD_DEV "Include the Mario & Luigi: Brothership research tools" OFF)
dsmod_add_module(dsmod-mlb EXCLUDE_FROM_ALL
    TITLE 01006D0017F7A000
    SOURCES 01006D0017F7A000.cpp ${MLB_MODULE_SOURCES} ${DQ3_OOZ_SOURCES}
        "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder" "${CMAKE_CURRENT_LIST_DIR}/third_party"
    COMPILE_DEFINITIONS MLB_VERSION="${MLB_VERSION}" MLB_DEV=$<BOOL:${EDEN_MLB_BUILD_DEV}>)
if(BUILD_TESTING AND NOT ANDROID)
    # the module table, the build gate and the actions it accepts, without a game; the -dev build (MLB_DEV, the
    # research tools) must keep compiling and accept the research actions the release build refuses
    dsmod_add_test(dsmod-mlb-module KEEP_ASSERTS
        SOURCES mlb_module_test.cpp 01006D0017F7A000.cpp ${MLB_MODULE_SOURCES} ${DQ3_OOZ_SOURCES}
            "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder" "${CMAKE_CURRENT_LIST_DIR}/third_party"
        COMPILE_DEFINITIONS MLB_VERSION="${MLB_VERSION}" MLB_DEV=0)
    dsmod_add_test(dsmod-mlb-module-dev KEEP_ASSERTS
        SOURCES mlb_module_test.cpp 01006D0017F7A000.cpp ${MLB_MODULE_SOURCES} ${DQ3_OOZ_SOURCES}
            "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder" "${CMAKE_CURRENT_LIST_DIR}/third_party"
        COMPILE_DEFINITIONS MLB_VERSION="${MLB_VERSION}" MLB_DEV=1)
endif()
if(BUILD_TESTING AND NOT ANDROID)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        # the committed manifest and load plan are what tools/mlb/gen_manifest.py and gen_load_plan.py make; the load
        # plan's check assembles mlb_hook.s with the Android NDK's clang (EDEN_MLB_NDK or $NDK) and is skipped without it
        add_test(NAME dsmod-mlb-manifest
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/mlb/gen_manifest.py" --check)
        set(EDEN_MLB_NDK "$ENV{NDK}" CACHE PATH "Android NDK root for the Brothership load plan check")
        add_test(NAME dsmod-mlb-load-plan
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/mlb/gen_load_plan.py" --check)
        set_tests_properties(dsmod-mlb-load-plan PROPERTIES SKIP_RETURN_CODE 77)
        if(EDEN_MLB_NDK)
            set_tests_properties(dsmod-mlb-load-plan PROPERTIES ENVIRONMENT "NDK=${EDEN_MLB_NDK}")
        endif()
    endif()
endif()
# Xenoblade Chronicles 3 Ver. 2.2.0: region map pictures and areas decoded from the player's romfs
# (bf3.arh/ard, xbc1 zstd, LAHD/LAGP Mibl), the game font (LAFT) and menu icons, and the player,
# objective, region and party found in
# memory (xc3_locate.h). EDEN_XC3_BUILD_PROBE compiles in the development memory
# probe (xc3_probe.h); the release module leaves it out.
option(EDEN_XC3_BUILD_PROBE "Include the XC3 development memory probe" OFF)
set(XC3_ASSET_SOURCES xc3_assets.cpp xc3_assets.h
    "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp" ${WONDER_ZSTD_SOURCES})
set(XC3_INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder"
    "${EDEN_SOURCE_ROOT}/externals/stb" "${WONDER_ZSTD_LIB}" "${EDEN_FMT_INCLUDE_DIR}")
set(XC3_PROBE_SOURCES)
if (EDEN_XC3_BUILD_PROBE)
    set(XC3_PROBE_SOURCES xc3_probe.cpp xc3_probe.h)
endif()
dsmod_add_module(dsmod-xc3 EXCLUDE_FROM_ALL
    TITLE 010074F013262000
    SOURCES 010074F013262000.cpp xc3_chars.cpp xc3_chars.h xc3_fog.cpp xc3_fog.h xc3_items.h xc3_layout.h xc3_locate.cpp
            xc3_locate.h xc3_progress.cpp xc3_progress.h ${XC3_PROBE_SOURCES}
            ${XC3_ASSET_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_data_extensions
            eden_dsmod_get_font_extensions
    INCLUDE_DIRECTORIES ${XC3_INCLUDE_DIRECTORIES}
    COMPILE_DEFINITIONS FMT_HEADER_ONLY=1 XC3_PROBE=$<BOOL:${EDEN_XC3_BUILD_PROBE}>)
if (NOT ANDROID)
    add_executable(xc3-map-tool EXCLUDE_FROM_ALL xc3_map_tool.cpp xc3_progress.cpp xc3_fog.cpp
        ${XC3_ASSET_SOURCES})
    target_compile_features(xc3-map-tool PRIVATE cxx_std_20)
    target_include_directories(xc3-map-tool PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${EDEN_SOURCE_ROOT}/src"
        ${XC3_INCLUDE_DIRECTORIES})
    target_compile_definitions(xc3-map-tool PRIVATE FMT_HEADER_ONLY=1)
endif()
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-xc3-items KEEP_ASSERTS SOURCES xc3_items_test.cpp)
    dsmod_add_test(dsmod-xc3-helper-mailbox KEEP_ASSERTS SOURCES xc3_helper_mailbox_test.cpp)
    dsmod_add_test(dsmod-xc3-fog KEEP_ASSERTS SOURCES xc3_fog_test.cpp xc3_fog.cpp)
    dsmod_add_test(dsmod-xc3-chars KEEP_ASSERTS SOURCES xc3_chars_test.cpp xc3_chars.cpp)
endif()

# FINAL FANTASY VI (Pixel Remaster) update v458752 (build E77331AA7883B588): party, gil, play time, counters and battle read from
# the game's UserDataManager (Unity IL2CPP); the one option that changes the game, "Hide battle menu on top" (0.7.0), goes through the
# package's guest helper, native/helper/ff6_guest_helper.S. The helper is not built here: tools/ff6/build_helper_plan.py assembles
# it (clang, aarch64-none-elf) from the player's own main and writes packages/FinalFantasyVI/dualscreen/guest/<build>/load-plan.json,
# the same way tools/monster-sanctuary/build_helper_plan.py does for ms_guest_helper.S. No game assets are read or shipped.
# Tests: dsmod-ff6, the build gate (all 32 bytes of the build ID) and two samples on fake guest memory, no game loaded and
# a synthetic one-member save; dsmod-ff6-manifest (tools/ff6/test_manifest.py), the committed manifest is the generator's,
# one build ID in the manifest, module and README, the waiting page's "Needs update v458752", and the font metrics.
dsmod_add_module(dsmod-ff6 EXCLUDE_FROM_ALL
    TITLE 0100AA001415E000
    SOURCES 0100AA001415E000.cpp
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_texture_extensions)
target_compile_options(dsmod-ff6 PRIVATE -Wall -Wextra -Werror)
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-ff6 KEEP_ASSERTS SOURCES 0100AA001415E000_test.cpp COMPILE_OPTIONS -Wall -Wextra -Werror)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME dsmod-ff6-manifest
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/ff6/test_manifest.py")
    endif()
endif()

# Minecraft Dungeons (game 1.17.0.0, main build 13F573E3017996E4 only; Unreal Engine 4). The module finds the engine's name table and
# object array, reads the HUD values, the map and the chest and secret counts through UE reflection, and decodes the HUD pictures,
# the map pictures and the UI font from the player's own paks at runtime. Its only write is the "Hide in-game dock" option (three
# fields of the game's own HUD widgets, put back afterwards), all of it in mcd_hide.cpp.
set(MCD_SOURCES 01006C100EC08000.cpp mcd_ue.cpp mcd_art.cpp mcd_pak.cpp mcd_tex.cpp mcd_font.cpp mcd_hide.cpp mcd_map.cpp mcd_mapview.cpp mcd_loading_art.cpp)
dsmod_add_module(dsmod-mcd EXCLUDE_FROM_ALL
    TITLE 01006C100EC08000
    SOURCES ${MCD_SOURCES} third_party/stb_truetype.h
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions eden_dsmod_get_data_extensions)
set_source_files_properties(${MCD_SOURCES} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")
# Tests: dsmod-mcd (the module against a synthetic memory image of the game), dsmod-mcd-art (the pak, texture and font readers on
# synthetic and hostile input; set MCD_DUMP to a dump folder for the optional real-data section), dsmod-mcd-manifest (the committed
# manifest passes tools/minecraft-dungeons/validate_manifest.py; pass --parser by hand for the full check).
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-mcd KEEP_ASSERTS
        SOURCES 01006C100EC08000_test.cpp ${MCD_SOURCES}
        COMPILE_DEFINITIONS "MCD_SRC_DIR=\"${CMAKE_CURRENT_LIST_DIR}\"")
    dsmod_add_test(dsmod-mcd-art KEEP_ASSERTS
        SOURCES 01006C100EC08000_art_test.cpp mcd_art.cpp mcd_pak.cpp mcd_tex.cpp mcd_font.cpp)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME dsmod-mcd-manifest
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/minecraft-dungeons/validate_manifest.py")
    endif()
endif()

# Hades II (base 5219053E5EB156BE + update v655360 A862861FA2EEEDEA): Lua 5.2 VM memory reader + SJSON + PKG/BNTX + Font.
file(GLOB HADES2_LZ4_DIR LIST_DIRECTORIES true "${EDEN_CPM_CACHE}/lz4/*/lib")
list(LENGTH HADES2_LZ4_DIR hades2_lz4_count)
if(NOT hades2_lz4_count EQUAL 1)
    message(FATAL_ERROR "Expected one lz4 source in ${EDEN_CPM_CACHE}/lz4; configure the compatible Eden Duo checkout first")
endif()
dsmod_add_module(dsmod-hades2 EXCLUDE_FROM_ALL TITLE 0100A00019DE0000
    SOURCES 0100A00019DE0000.cpp hades2_lua.cpp hades2_lua.h hades2_reader.cpp hades2_reader.h
        hades2_i18n.h hades2_sjson.cpp hades2_sjson.h hades2_art.cpp hades2_art.h hades2_pkg.cpp hades2_pkg.h
        third_party/stb_truetype.h
        "${HADES2_LZ4_DIR}/lz4.c"
        "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
    INCLUDE_DIRECTORIES "${HADES2_LZ4_DIR}" "${EDEN_SOURCE_ROOT}/externals/bc_decoder"
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions)
target_compile_options(dsmod-hades2 PRIVATE -Wall -Wextra -Werror)
if(ANDROID)
    target_link_libraries(dsmod-hades2 PRIVATE log)
endif()
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-hades2-sjson KEEP_ASSERTS SOURCES hades2_sjson_test.cpp hades2_sjson.cpp hades2_sjson.h)
    dsmod_add_test(dsmod-hades2-reader KEEP_ASSERTS
        SOURCES hades2_reader_test.cpp hades2_reader.cpp hades2_reader.h hades2_i18n.h
            hades2_lua.cpp hades2_lua.h hades2_sjson.cpp hades2_sjson.h)
endif()

# Hades (base C7C02B758C0E1840 + update 1.0.38233 D41357A3DA356B09): Lua 5.2 VM reader, SJSON texts,
# GUI.pkg XNBw art. Self-contained: hades1_lua/sjson/pkg/art started as copies of the Hades II
# companion's files and are kept apart from them.
file(GLOB HADES1_LZ4_DIR LIST_DIRECTORIES true "${EDEN_CPM_CACHE}/lz4/*/lib")
list(LENGTH HADES1_LZ4_DIR hades1_lz4_count)
if(NOT hades1_lz4_count EQUAL 1)
    message(FATAL_ERROR "Expected one lz4 source in ${EDEN_CPM_CACHE}/lz4; configure the compatible Eden Duo checkout first")
endif()
dsmod_add_module(dsmod-hades EXCLUDE_FROM_ALL TITLE 0100535012974000
    SOURCES 0100535012974000.cpp hades1_reader.cpp hades1_reader.h hades1_ui.inc
        hades1_lua.cpp hades1_lua.h hades1_sjson.cpp hades1_sjson.h
        hades1_art.cpp hades1_art.h hades1_pkg.cpp hades1_pkg.h third_party/stb_truetype.h
        "${HADES1_LZ4_DIR}/lz4.c"
        "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
    INCLUDE_DIRECTORIES "${HADES1_LZ4_DIR}" "${EDEN_SOURCE_ROOT}/externals/bc_decoder"
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions)
target_compile_options(dsmod-hades PRIVATE -Wall -Wextra -Werror)
if(ANDROID)
    target_link_libraries(dsmod-hades PRIVATE log)
endif()
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-hades-reader KEEP_ASSERTS
        SOURCES hades1_reader_test.cpp hades1_reader.cpp hades1_reader.h hades1_ui.inc
            hades1_lua.cpp hades1_lua.h hades1_sjson.cpp hades1_sjson.h)
endif()

# FANTASY LIFE i: The Girl Who Steals Time (game 2.2.0 only, all 32 bytes of the build ID compared; Unreal Engine 4.27). The
# module finds FNamePool/GUObjectArray (known roots for 2.2.0, else a scan of main), reads the player, party, quests and Lives
# through UE reflection, and decodes the minimap, logo, text and font from the player's own paks at runtime. Its only writes
# are the two hide options (RenderOpacity of the game's HUD card widgets, put back afterwards). The UE reflection and ADRP
# decoders started as copies of the Mario & Luigi ones (fli_ue, fli_pin).
dsmod_add_module(dsmod-fli EXCLUDE_FROM_ALL
    TITLE 0100755017EE0000
    SOURCES 0100755017EE0000.cpp fli_game.cpp fli_game.h fli_pin.cpp fli_pin.h fli_ue.cpp fli_ue.h
            fli_iostore.cpp fli_iostore.h fli_texture.cpp fli_texture.h fli_map.cpp fli_map.h fli_art.cpp fli_art.h fli_text.cpp fli_text.h fli_font.cpp fli_font.h fli_rt.cpp fli_rt.h
            ${DQ3_OOZ_SOURCES} "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder"
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions eden_dsmod_get_texture_extensions)
# -Wall -Wextra -Werror on the module's own files (ooz and bc_decoder are third-party sources and keep their own flags)
set(FLI_SOURCES 0100755017EE0000.cpp fli_game.cpp fli_pin.cpp fli_ue.cpp fli_iostore.cpp fli_texture.cpp fli_map.cpp fli_art.cpp
    fli_text.cpp fli_font.cpp fli_rt.cpp)
set_source_files_properties(${FLI_SOURCES} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror")
# Tests: dsmod-fli, the IoStore container, the zen name map / text rows and the Texture2D reader on synthetic byte buffers
# (no game, no ooz: the test stands in for the Oodle decoder); dsmod-fli-manifest (tools/fantasy-life-i/test_manifest.py), the
# committed manifest is the generator's, one build ID (game 2.2.0), one version, and the waiting page's "Needs game 2.2.0".
set_source_files_properties(0100755017EE0000_test.cpp PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror")
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-fli KEEP_ASSERTS
        SOURCES 0100755017EE0000_test.cpp fli_iostore.cpp fli_text.cpp fli_texture.cpp
                "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder")
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME dsmod-fli-manifest
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/fantasy-life-i/test_manifest.py")
    endif()
endif()

# --- Kirby and the Forgotten Land (dsmod-kfl) ---
# Reads the live save tree, the current map path and the stage's live missions from the scene's
# Basil VM heaps; names, mission texts, pictures and the font come from the player's romfs through
# the Return to Dream Land decoders (kirby_assets, kirby_font). Game 1.1.0 only (build A6CE40DC3AEDB1BE...).
set(KFL_MODULE_SOURCES
    01004D300C5AE000.cpp
    kfl_anim.cpp
    kfl_anim.h
    kfl_data.cpp
    kfl_data.h
    kfl_enums.h
    kfl_live.cpp
    kfl_live.h
    kfl_place.cpp
    kfl_place.h
    kfl_progress.cpp
    kfl_progress.h
    kfl_reader.cpp
    kfl_reader.h
    kfl_scan.h
    kfl_scene.cpp
    kfl_scene.h
    kfl_view.cpp
    kfl_view.h
    kirby_assets.cpp
    kirby_assets.h
    kirby_font.cpp
    kirby_font.h
    third_party/stb_truetype.h
    "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp"
    ${WONDER_ZSTD_SOURCES}
    ${KIRBY_LZ4_SOURCES})
dsmod_add_module(dsmod-kfl EXCLUDE_FROM_ALL
    TITLE 01004D300C5AE000
    SOURCES ${KFL_MODULE_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder" "${WONDER_ZSTD_LIB}" "${KIRBY_LZ4_LIB}")
target_compile_options(dsmod-kfl PRIVATE -Wall -Wextra -Werror)
if(BUILD_TESTING AND NOT ANDROID)
    # synthetic memory, saves and romfs files; no game data
    dsmod_add_test(dsmod-kfl-reader KEEP_ASSERTS SOURCES kfl_reader_test.cpp kfl_reader.cpp)
    dsmod_add_test(dsmod-kfl-progress KEEP_ASSERTS SOURCES kfl_progress_test.cpp kfl_progress.cpp)
    dsmod_add_test(dsmod-kfl-place KEEP_ASSERTS SOURCES kfl_place_test.cpp kfl_place.cpp)
    dsmod_add_test(dsmod-kfl-scene KEEP_ASSERTS SOURCES kfl_scene_test.cpp kfl_scene.cpp)
    dsmod_add_test(dsmod-kfl-anim KEEP_ASSERTS SOURCES kfl_anim_test.cpp kfl_anim.cpp)
    dsmod_add_test(dsmod-kfl-live KEEP_ASSERTS SOURCES kfl_live_test.cpp kfl_live.cpp)
    dsmod_add_test(dsmod-kfl-data KEEP_ASSERTS
        SOURCES kfl_data_test.cpp kfl_data.cpp kirby_assets.cpp
            "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp" ${WONDER_ZSTD_SOURCES} ${KIRBY_LZ4_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder" "${WONDER_ZSTD_LIB}" "${KIRBY_LZ4_LIB}")
    dsmod_add_test(dsmod-kfl-view KEEP_ASSERTS
        SOURCES kfl_view_test.cpp kfl_view.cpp kfl_data.cpp kirby_assets.cpp
            "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp" ${WONDER_ZSTD_SOURCES} ${KIRBY_LZ4_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder" "${WONDER_ZSTD_LIB}" "${KIRBY_LZ4_LIB}")
endif()
if(BUILD_TESTING AND NOT ANDROID AND Python3_Interpreter_FOUND)
    # the committed manifest is what tools/kirby-forgotten-land/gen_manifest.py makes
    add_test(NAME dsmod-kfl-manifest
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/kirby-forgotten-land/gen_manifest.py"
            --check)
endif()
# --- end dsmod-kfl ---

# DRAGON BALL Sparking! ZERO update 2.0.76 (main 68EDAFD68C7BC1A1AF50B82AAC838018): HUD, move buttons, Zen-Oh's Orders and
# Episode objectives, battle stats. Every picture is drawn by the module from the player's own game: fonts and English text
# from pakchunk0-Switch.pak (UE pak v11, AES via tiny-AES, Oodle via the vendored ooz), 34 UI textures from IoStore (BC7 /
# ASTC via the host decoder), and the companion's own drawing steps (sz_art_recipes_gen.h, generated by tools/sparking-zero).
# The pak key is found at run time in the game's own code; none is stored. SupportsBuild and Create compare all 32 bytes of
# the build ID. Tests: dsmod-sz (build gate, recipe table).
set(SZ_THIRD_PARTY_SOURCES sz_stb.cpp third_party/tiny_aes/aes.c ${DQ3_OOZ_SOURCES}
    "${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp")
enable_language(C)
set_source_files_properties(third_party/tiny_aes/aes.c PROPERTIES COMPILE_OPTIONS "-w")
set_source_files_properties(sz_stb.cpp PROPERTIES COMPILE_OPTIONS "-w")
set_source_files_properties("${EDEN_SOURCE_ROOT}/externals/bc_decoder/bc_decoder.cpp" PROPERTIES COMPILE_OPTIONS "-w")
dsmod_add_module(dsmod-sz EXCLUDE_FROM_ALL
    TITLE 010035F022078000
    SOURCES 010035F022078000.cpp ${SZ_THIRD_PARTY_SOURCES}
    INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder"
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions)
set_source_files_properties(010035F022078000.cpp PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror")
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-sz KEEP_ASSERTS SOURCES 010035F022078000_test.cpp ${SZ_THIRD_PARTY_SOURCES}
        INCLUDE_DIRECTORIES "${EDEN_SOURCE_ROOT}/externals/bc_decoder"
        COMPILE_OPTIONS -Wall -Wextra -Werror)
endif()

# Sonic Racing CrossWorlds update 2.00 (main D2B8094093CE27AE8C624765C054360F): race standings with the racers' portraits,
# the course map traced from where the racers drive, position, lap and time, and key art on the menu pages. The race is read
# through the engine's own reflection (GUObjectArray and FNamePool at fixed places in main for this build; fields by name).
# Pictures come from the player's own paks (UE pak v11, AES-256 via tiny-AES, Oodle via the vendored ooz, BC7 via bcdec);
# text uses the console's shared font through stb_truetype. The pak key is read from the running game; none is stored.
# (tiny-AES is the same copy dsmod-sz vendors; built without warnings, as set above)
dsmod_add_module(dsmod-crossworlds EXCLUDE_FROM_ALL
    TITLE 01006E001823C000
    SOURCES 01006E001823C000.cpp cw_assets.h third_party/tiny_aes/aes.c ${DQ3_OOZ_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions)
# the module's own code with every warning an error, as the other modules; ooz and tiny-AES build as they are
set_source_files_properties(01006E001823C000.cpp PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror")

# --- Dragon Quest Builders (dsmod-dqb1) ---
# Stats, worn gear, carried and stored items and position from the player's data, reached by a fixed pointer in main. Item
# names are copied from the game's own text table in memory; none are shipped. Reads only. Game 1.0.0 and 1.0.1, which are
# the same program (build 93A84D948C179001...).
set(DQB1_MODULE_SOURCES
    010008900705C000.cpp
    dqb1_items.inc
    dqb1_map.cpp
    dqb1_map.h
    dqb1_names.cpp
    dqb1_names.h
    dqb1_reader.cpp
    dqb1_reader.h)
dsmod_add_module(dsmod-dqb1 EXCLUDE_FROM_ALL
    TITLE 010008900705C000
    SOURCES ${DQB1_MODULE_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions)
target_compile_options(dsmod-dqb1 PRIVATE -Wall -Wextra -Werror)
if(BUILD_TESTING AND NOT ANDROID)
    # the whole module on a made-up game in memory; no game data
    dsmod_add_test(dsmod-dqb1-reader KEEP_ASSERTS SOURCES dqb1_reader_test.cpp ${DQB1_MODULE_SOURCES})
endif()
if(BUILD_TESTING AND NOT ANDROID AND Python3_Interpreter_FOUND)
    # the committed tables and manifest are what tools/dragon-quest-builders makes
    add_test(NAME dsmod-dqb1-items
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/dragon-quest-builders/gen_items.py" --check)
    add_test(NAME dsmod-dqb1-manifest
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/dragon-quest-builders/gen_manifest.py" --check)
endif()
# --- end dsmod-dqb1 ---

# --- Dragon Quest Builders 2 (dsmod-dqb2) ---
# Stats, worn gear, items, island map and time of day from the player's data, found through main's writable data and accepted
# only when every field behind it is in range. The map is drawn by the module from the game's own explored squares. Item
# names are copied from the game's own text table in memory; none are shipped. Reads only. Game 1.7.3 (build
# 4F3D7E03666AF9B8...).
set(DQB2_MODULE_SOURCES
    010042000A986000.cpp
    dqb2_items.inc
    dqb2_map.cpp
    dqb2_map.h
    dqb2_names.cpp
    dqb2_names.h
    dqb2_reader.cpp
    dqb2_reader.h)
dsmod_add_module(dsmod-dqb2 EXCLUDE_FROM_ALL
    TITLE 010042000A986000
    SOURCES ${DQB2_MODULE_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions)
target_compile_options(dsmod-dqb2 PRIVATE -Wall -Wextra -Werror)
if(BUILD_TESTING AND NOT ANDROID)
    # the whole module on a made-up game in memory; no game data
    dsmod_add_test(dsmod-dqb2-reader KEEP_ASSERTS SOURCES dqb2_reader_test.cpp ${DQB2_MODULE_SOURCES})
endif()
if(BUILD_TESTING AND NOT ANDROID AND Python3_Interpreter_FOUND)
    # the committed manifest is what tools/dragon-quest-builders-2/gen_manifest.py makes
    add_test(NAME dsmod-dqb2-manifest
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/dragon-quest-builders-2/gen_manifest.py" --check)
endif()
# --- end dsmod-dqb2 ---

# --- Disney Dreamlight Valley (dsmod-ddv) ---
# The valley map with the player's live marker and area name, the tracked quest, the quests in progress and
# the villagers out in the valley. Where the player stands, the quests (save data and the HUD's quest tracker)
# and the villagers are read from memory (build 9A239D3DB569756D, game 1.25.3). The map pictures are read from
# the player's own romfs (the map menu's UnityFS bundle, through ce_unity, ASTC through the host's
# decode_astc); the area names, quest and villager names and quest step text from the game's own English text
# table (a zip, inflated with the Dread module's inflate) and item lists, on a low-priority thread. Villagers'
# name pins are drawn by the module (Exo 2 glyphs, ddv_pin_font.inc). No game data is shipped. Reads only.
set(DDV_MODULE_SOURCES
    0100D39012C1A000.cpp
    ddv_art.cpp
    ddv_art.h
    ddv_pin.cpp
    ddv_pin.h
    ddv_pin_font.inc
    ddv_reader.cpp
    ddv_reader.h
    ddv_text.cpp
    ddv_text.h
    ddv_world.cpp
    ddv_world.h)
set(DDV_CORE_SOURCES ddv_art.cpp ddv_pin.cpp ddv_reader.cpp ddv_text.cpp ddv_world.cpp dread_mapgen_util.cpp)
set_source_files_properties(0100D39012C1A000.cpp ddv_art.cpp ddv_pin.cpp ddv_reader.cpp ddv_text.cpp ddv_world.cpp
    ddv_reader_test.cpp ddv_art_test.cpp ddv_pin_test.cpp ddv_text_test.cpp ddv_world_test.cpp
    PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror")
dsmod_add_module(dsmod-ddv EXCLUDE_FROM_ALL
    TITLE 0100D39012C1A000
    SOURCES ${DDV_MODULE_SOURCES} dread_mapgen_util.cpp ${CE_UNITY_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions
    INCLUDE_DIRECTORIES ${CE_UNITY_INCLUDE_DIRECTORIES})
target_compile_options(dsmod-ddv PRIVATE "-fdebug-prefix-map=$ENV{HOME}=~")
if(BUILD_TESTING AND NOT ANDROID)
    # the reader on a made-up game in memory, made-up text tables and map pieces; no game data
    dsmod_add_test(dsmod-ddv-reader KEEP_ASSERTS
        SOURCES ddv_reader_test.cpp ${DDV_CORE_SOURCES} ${CE_UNITY_SOURCES}
        INCLUDE_DIRECTORIES ${CE_UNITY_INCLUDE_DIRECTORIES})
    # quest and villager text from made-up item lists and text tables in made-up zips (ddv_test_files.h)
    dsmod_add_test(dsmod-ddv-text KEEP_ASSERTS
        SOURCES ddv_text_test.cpp ${DDV_CORE_SOURCES} ${CE_UNITY_SOURCES}
        INCLUDE_DIRECTORIES ${CE_UNITY_INCLUDE_DIRECTORIES})
    # quests, the tracked quest, villagers and what is published for them, from a made-up game in memory
    dsmod_add_test(dsmod-ddv-world KEEP_ASSERTS
        SOURCES ddv_world_test.cpp ${DDV_CORE_SOURCES} ${CE_UNITY_SOURCES}
        INCLUDE_DIRECTORIES ${CE_UNITY_INCLUDE_DIRECTORIES})
    # villagers' name pins, drawn on made-up names
    dsmod_add_test(dsmod-ddv-pin KEEP_ASSERTS
        SOURCES ddv_pin_test.cpp ${DDV_CORE_SOURCES} ${CE_UNITY_SOURCES}
        INCLUDE_DIRECTORIES ${CE_UNITY_INCLUDE_DIRECTORIES})
    # the nine map pieces, the area grid, the area names, the quest and villager text and every villager's
    # pin from a real romfs, with Eden's own CPU ASTC decoder; skipped (exit 77) unless DDV_TEST_ROMFS is set
    # (same pattern as dsmod-mtas-sprite-resolve)
    set(ddv_astc_shim_dir "${CMAKE_CURRENT_BINARY_DIR}/ddv_astc_shim")
    file(WRITE "${ddv_astc_shim_dir}/video_core/textures/workers.h" [=[
// Generated by native/modules/CMakeLists.txt (dsmod-ddv); test-only synchronous texture worker.
#pragma once
#include <utility>
namespace Common {
class ThreadWorker {
public:
    template <typename F> void QueueWork(F&& work) { std::forward<F>(work)(); }
    void WaitForRequests() {}
};
}
namespace Tegra::Texture {
inline Common::ThreadWorker& GetThreadWorkers() {
    static Common::ThreadWorker workers;
    return workers;
}
}
]=])
    file(GLOB ddv_boost_includes LIST_DIRECTORIES true "${EDEN_CPM_CACHE}/boost/*/libs/*/include")
    dsmod_add_test(dsmod-ddv-art KEEP_ASSERTS
        SOURCES ddv_art_test.cpp ${DDV_CORE_SOURCES} ${CE_UNITY_SOURCES}
            "${EDEN_SOURCE_ROOT}/src/video_core/textures/astc.cpp"
        INCLUDE_DIRECTORIES ${CE_UNITY_INCLUDE_DIRECTORIES} "${EDEN_SOURCE_ROOT}/src" ${ddv_boost_includes})
    target_include_directories(dsmod-ddv-art-test BEFORE PRIVATE "${ddv_astc_shim_dir}")
    set_tests_properties(dsmod-ddv-art PROPERTIES SKIP_RETURN_CODE 77)
    set(DDV_TEST_ROMFS "" CACHE PATH "Optional local Disney Dreamlight Valley 1.25.3 romfs extraction root")
    if(DDV_TEST_ROMFS)
        set_tests_properties(dsmod-ddv-art PROPERTIES ENVIRONMENT "DDV_ROMFS=${DDV_TEST_ROMFS}")
    endif()
    # ddv::Text reads on its own thread
    find_package(Threads)
    if(Threads_FOUND)
        foreach(ddv_test dsmod-ddv-reader dsmod-ddv-text dsmod-ddv-world dsmod-ddv-pin dsmod-ddv-art)
            target_link_libraries(${ddv_test}-test PRIVATE Threads::Threads)
        endforeach()
    endif()
endif()
if(BUILD_TESTING AND NOT ANDROID AND Python3_Interpreter_FOUND)
    # the committed manifest is what tools/disney-dreamlight-valley/gen_manifest.py makes
    add_test(NAME dsmod-ddv-manifest
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/disney-dreamlight-valley/gen_manifest.py" --check)
endif()
# --- end dsmod-ddv ---

# --- The Witcher 3: Wild Hunt (dsmod-w3) ---
# A bottom-screen map that follows Geralt: each hub's own map, its pins and the game's own pin pictures.
# Where Geralt is and which world is loaded are read from memory (build B151A224A429F9A7, update 4.04b).
# The map tiles, the pin lists, the map settings and the world map screen's icon atlas are read from
# the player's own romfs (bundles: zstd and Oodle Kraken through the vendored ooz; texture.cache: ASTC
# through the host's decode_astc) and Blood and Wine's from its add-on. No game data is shipped. Reads only.
set(W3_MODULE_SOURCES
    0100E67012924000.cpp
    w3_art.cpp
    w3_art.h
    w3_files.cpp
    w3_files.h
    w3_map.cpp
    w3_map.h
    w3_module.cpp
    w3_module.h
    w3_plan.cpp
    w3_plan.h
    w3_reader.cpp
    w3_reader.h)
set_source_files_properties(0100E67012924000.cpp w3_art.cpp w3_files.cpp w3_map.cpp w3_module.cpp w3_plan.cpp
    w3_reader.cpp w3_files_test.cpp w3_map_test.cpp w3_reader_test.cpp w3_art_test.cpp w3_plan_test.cpp
    w3_module_test.cpp
    PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror")
dsmod_add_module(dsmod-w3 EXCLUDE_FROM_ALL
    TITLE 0100E67012924000
    SOURCES ${W3_MODULE_SOURCES} ${DQ3_OOZ_SOURCES} ${WONDER_ZSTD_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions
    INCLUDE_DIRECTORIES "${WONDER_ZSTD_LIB}")
target_compile_options(dsmod-w3 PRIVATE "-fdebug-prefix-map=$ENV{HOME}=~")
if(BUILD_TESTING AND NOT ANDROID)
    # each part on made-up files and a made-up game in memory; no game data
    set(W3_TEST_SOURCES w3_files.cpp w3_map.cpp w3_art.cpp w3_plan.cpp w3_reader.cpp w3_module.cpp
        ${DQ3_OOZ_SOURCES} ${WONDER_ZSTD_SOURCES})
    foreach(part files map reader art plan module)
        dsmod_add_test(dsmod-w3-${part} KEEP_ASSERTS
            SOURCES w3_${part}_test.cpp ${W3_TEST_SOURCES}
            INCLUDE_DIRECTORIES "${WONDER_ZSTD_LIB}")
    endforeach()
endif()
if(BUILD_TESTING AND NOT ANDROID AND Python3_Interpreter_FOUND)
    # the committed manifest is what tools/the-witcher-3/gen_manifest.py makes
    add_test(NAME dsmod-w3-manifest
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/the-witcher-3/gen_manifest.py" --check)
endif()
# --- end dsmod-w3 ---

# --- DRAGON QUEST XI S: Echoes of an Elusive Age - Definitive Edition (dsmod-dq11) ---
# The game's own area map for wherever the hero is, with an arrow where he stands and the way he faces.
# Which area and where the hero is are read from memory (build 1719AABFA5EAE42B, update 1.0.3). The map pictures
# are read from the player's own pakchunk0/1-Switch.pak through read_romfs: each member is pinned by offset, size
# and CRC-32 (dq11_maps.inc, numbers only), its LZ5 2.0 blocks decoded by dq11_lz5.c (Huffman streams through
# zstd's HUF decoder) and its DXT1 pixels by dq11_tex.cpp. The windows, icons (BC7 via bcdec) and font (stb_truetype)
# are the game's own too, read the same way (dq11_ui.inc). No game data is shipped. Reads only.
set(DQ11_MODULE_SOURCES
    01006C300E9F0000.cpp
    dq11_battle.cpp
    dq11_battle.h
    dq11_battle.inc
    dq11_bestiary.cpp
    dq11_bestiary.h
    dq11_bestiary.inc
    dq11_browse.cpp
    dq11_browse.h
    dq11_browse.inc
    dq11_font.cpp
    dq11_goal.cpp
    dq11_goal.h
    dq11_goal.inc
    dq11_helper.cpp
    dq11_helper.h
    dq11_ink.cpp
    dq11_ink.h
    dq11_items.cpp
    dq11_items.h
    dq11_items.inc
    dq11_live.cpp
    dq11_live.h
    dq11_lz5.c
    dq11_lz5.h
    dq11_maps.h
    dq11_maps.inc
    dq11_pak.cpp
    dq11_pak.h
    dq11_party.cpp
    dq11_party.h
    dq11_party.inc
    dq11_pickups.cpp
    dq11_pickups.h
    dq11_pickups.inc
    dq11_quests.cpp
    dq11_quests.h
    dq11_quests.inc
    dq11_recipes.cpp
    dq11_recipes.h
    dq11_tex.cpp
    dq11_tex.h
    dq11_ui.cpp
    dq11_ui.h
    dq11_sizes.inc
    dq11_sprite.cpp
    dq11_sprite.h
    dq11_sprites.inc
    dq11_ui.inc
    dq11_world.cpp
    dq11_world.h)
set_source_files_properties(01006C300E9F0000.cpp dq11_battle.cpp dq11_bestiary.cpp dq11_browse.cpp dq11_font.cpp dq11_goal.cpp dq11_helper.cpp dq11_ink.cpp dq11_items.cpp dq11_live.cpp dq11_lz5.c dq11_pak.cpp dq11_party.cpp dq11_pickups.cpp dq11_quests.cpp dq11_recipes.cpp dq11_sprite.cpp dq11_tex.cpp dq11_ui.cpp dq11_world.cpp
    dq11_battle_test.cpp dq11_bestiary_test.cpp dq11_browse_test.cpp dq11_goal_test.cpp dq11_helper_test.cpp dq11_items_test.cpp dq11_live_test.cpp dq11_lz5_test.cpp dq11_tex_test.cpp dq11_pak_test.cpp dq11_party_test.cpp dq11_pickups_test.cpp dq11_quests_test.cpp dq11_recipes_test.cpp dq11_sprite_test.cpp dq11_ui_test.cpp dq11_world_test.cpp
    PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror")
dsmod_add_module(dsmod-dq11 EXCLUDE_FROM_ALL
    TITLE 01006C300E9F0000
    SOURCES ${DQ11_MODULE_SOURCES} ${WONDER_ZSTD_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions
    INCLUDE_DIRECTORIES "${WONDER_ZSTD_LIB}" "${WONDER_ZSTD_LIB}/common")
target_compile_options(dsmod-dq11 PRIVATE "-fdebug-prefix-map=$ENV{HOME}=~")
if(BUILD_TESTING AND NOT ANDROID)
    # each part on made-up files and a made-up game in memory; no game data
    set(DQ11_TEST_SOURCES dq11_battle.cpp dq11_bestiary.cpp dq11_browse.cpp dq11_font.cpp dq11_goal.cpp dq11_helper.cpp dq11_ink.cpp dq11_items.cpp dq11_live.cpp dq11_lz5.c dq11_pak.cpp dq11_party.cpp dq11_pickups.cpp dq11_quests.cpp dq11_recipes.cpp dq11_sprite.cpp dq11_tex.cpp dq11_ui.cpp dq11_world.cpp ${WONDER_ZSTD_SOURCES})
    foreach(part battle bestiary browse goal helper items live lz5 tex pak party pickups quests recipes sprite ui world)
        dsmod_add_test(dsmod-dq11-${part} KEEP_ASSERTS
            SOURCES dq11_${part}_test.cpp ${DQ11_TEST_SOURCES}
            INCLUDE_DIRECTORIES "${WONDER_ZSTD_LIB}" "${WONDER_ZSTD_LIB}/common")
    endforeach()
endif()
# --- end dsmod-dq11 ---

# --- Donkey Kong Country: Tropical Freeze (dsmod-dkctf) ---
# Supports Base v0 (0E7A480A50A0D3DD...) and Update v131072 (F48BD40D89B529C1...).
# Art and fonts are decoded at runtime from the player's own UI/UIPak.pak RomFS.
set(DKCTF_MODULE_SOURCES
    0100C1F0051B6000.cpp
    dkctf_indices.h
    dkctf_memory_reader.cpp
    dkctf_memory_reader.h
    dkctf_romfs_assets.cpp
    dkctf_romfs_assets.h
    dkctf_save_format.h
    dkctf_stage_coords.h
    dkctf_stage_guids.h
    dkctf_theme.h
    dkctf_ui_renderer.cpp
    dkctf_ui_renderer.h)
dsmod_add_module(dsmod-dkctf EXCLUDE_FROM_ALL
    TITLE 0100C1F0051B6000
    SOURCES ${DKCTF_MODULE_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions)
target_compile_options(dsmod-dkctf PRIVATE -Wall -Wextra -Werror)
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-dkctf-save KEEP_ASSERTS SOURCES dkctf_save_test.cpp)
    dsmod_add_test(dsmod-dkctf-indices KEEP_ASSERTS SOURCES dkctf_indices_test.cpp)
    dsmod_add_test(dsmod-dkctf-ui KEEP_ASSERTS
        SOURCES dkctf_ui_test.cpp dkctf_ui_renderer.cpp dkctf_romfs_assets.cpp)
endif()
if(BUILD_TESTING AND NOT ANDROID AND Python3_Interpreter_FOUND)
    add_test(NAME dsmod-dkctf-manifest
        COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_LIST_DIR}/../../tools/donkey-kong-country-tropical-freeze/gen_manifest.py"
            --check)
endif()
# --- end dsmod-dkctf ---

# --- Persona 4 Golden (dsmod-p4g) ---
# Game 1.0.2. Font, portraits, icons and texts are read at run time from the player's own
# data_e.cpk / data.cpk with Persona 5 Royal's archive reader.
set(P4G_MODULE_SOURCES
    010062B01525C000.cpp
    p4g_art.h
    p4g_font.h
    p4g_help.h
    p4g_labels.h
    p4g_map.h
    p4g_pins.inc
    p4g_reader.h
    p4g_text.h
    p5r_dialogue_reader.h
    p5r_font.h
    p5r_romfs_assets.cpp
    p5r_romfs_assets.h)
dsmod_add_module(dsmod-p4g EXCLUDE_FROM_ALL
    TITLE 010062B01525C000
    SOURCES ${P4G_MODULE_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions eden_dsmod_get_font_extensions)
target_compile_options(dsmod-p4g PRIVATE -Wall -Wextra -Werror)
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-p4g-module SOURCES p4g_module_test.cpp ${P4G_MODULE_SOURCES})
endif()
if(BUILD_TESTING AND NOT ANDROID AND Python3_Interpreter_FOUND)
    add_test(NAME dsmod-p4g-manifest
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/p4g/gen_manifest.py" --check)
    set_tests_properties(dsmod-p4g-manifest PROPERTIES SKIP_RETURN_CODE 77)
endif()
# --- end dsmod-p4g ---

# --- Unicorn Overlord (dsmod-uo) ---
# Western v1.05 (C841FFE2717FF03A). Decodes Minimap_BG.ftx and all 62 playable hero portraits
# (CharaImg/CharaImg*.ftx) live at runtime from Unicorn.CPK / UnicornPatch.CPK.
set(UO_MODULE_SOURCES
    010069401ADB8000.cpp
    uo_cpk.h
    uo_data.h)
dsmod_add_module(dsmod-uo EXCLUDE_FROM_ALL
    TITLE 010069401ADB8000
    SOURCES ${UO_MODULE_SOURCES}
    EXPORTS eden_dsmod_get_module eden_dsmod_get_extensions)
target_compile_options(dsmod-uo PRIVATE -Wall -Wextra -Werror)
if(BUILD_TESTING AND NOT ANDROID)
    dsmod_add_test(dsmod-uo-module KEEP_ASSERTS
        SOURCES uo_module_test.cpp ${UO_MODULE_SOURCES})
endif()
if(BUILD_TESTING AND NOT ANDROID AND Python3_Interpreter_FOUND)
    add_test(NAME dsmod-uo-manifest
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/unicorn-overlord/gen_manifest.py" --check)
endif()
# --- end dsmod-uo ---
