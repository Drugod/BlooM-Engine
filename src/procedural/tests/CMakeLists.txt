cmake_minimum_required(VERSION 3.16)
project(BlooMProceduralTests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
add_executable(bloom_proc_tests proc_tests.cpp ../proc_map.cpp ../proc_provider.cpp ../proc_grammar.cpp ../proc_shapes.cpp ../proc_level.cpp ../proc_detail.cpp ../proc_director.cpp ../proc_progression.cpp ../proc_combat.cpp)
target_sources(bloom_proc_tests PRIVATE ../obsidian/grower.cpp ../obsidian/geometry.cpp ../obsidian/cave.cpp ../obsidian/global_grower.cpp ../obsidian/seed.cpp)
find_package(Threads REQUIRED)
target_link_libraries(bloom_proc_tests PRIVATE Threads::Threads)
enable_testing()
add_test(NAME procedural_contracts COMMAND bloom_proc_tests)

add_executable(obsidian_v20_tests obsidian_v20_tests.cpp ../proc_info.cpp
    ../obsidian/v20_random.cpp ../obsidian/prefab_fit.cpp ../obsidian/brush.cpp
    ../obsidian/seed.cpp ../obsidian/grammar.cpp ../obsidian/grammar_catalog.cpp
    ../obsidian/growth_state.cpp ../obsidian/stair_prefabs.cpp
    ../obsidian/csg_overlap.cpp ../obsidian/csg_reach.cpp ../obsidian/doom_sector.cpp
    ../obsidian/v20_data.cpp ../obsidian/v20_util.cpp ../obsidian/v20_level.cpp ../obsidian/v20_luastr.cpp ../obsidian/v20_naming.cpp ../obsidian/v20_episode.cpp ../obsidian/v20_prepare.cpp ../obsidian/v20_title.cpp ../obsidian/v20_sky.cpp ../obsidian/v20_gfx.cpp ../obsidian/v20_factory.cpp ../obsidian/v20_generate.cpp
    ../obsidian/v20_replay.cpp ../obsidian/v20_obsidian.cpp ../obsidian/v20_grower.cpp ../obsidian/v20_seed.cpp ../obsidian/v20_prefab.cpp
    ../obsidian/v20_grower_pass.cpp ../obsidian/v20_grower_rooms.cpp
    ../obsidian/v20_grower_all.cpp ../obsidian/v20_area.cpp ../obsidian/v20_area_junctions.cpp
    ../obsidian/v20_connect.cpp ../obsidian/v20_area_chunks.cpp
    ../obsidian/v20_quest.cpp ../obsidian/v20_level_build.cpp ../obsidian/v20_director.cpp ../obsidian/v20_director_design.cpp ../obsidian/v20_director_eval.cpp
    ../obsidian/v20_quest_major.cpp ../obsidian/v20_quest_order.cpp
    ../obsidian/v20_quest_zones.cpp ../obsidian/v20_quest_themes.cpp
    ../obsidian/v20_quest_items.cpp ../obsidian/v20_monster_pacing.cpp
    ../obsidian/v20_room_build.cpp ../obsidian/v20_layout.cpp
    ../obsidian/v20_layout_lighting.cpp ../obsidian/v20_layout_traps.cpp
    ../obsidian/v20_layout_decor.cpp ../obsidian/v20_room_doors.cpp
    ../obsidian/v20_room_heights.cpp ../obsidian/v20_cave.cpp
    ../obsidian/v20_grid.cpp ../obsidian/v20_trans.cpp ../obsidian/v20_room_sky.cpp ../obsidian/v20_cave_build.cpp ../obsidian/v20_scenic.cpp ../obsidian/v20_room_border.cpp
    ../obsidian/v20_layout_corners.cpp ../obsidian/v20_render.cpp
    ../obsidian/v20_wadfab.cpp ../obsidian/ajpoly/aj_map.cc ../obsidian/ajpoly/aj_poly.cc
    ../obsidian/ajpoly/aj_util.cc ../obsidian/ajpoly/aj_wad.cc
    ../obsidian/v20_brush.cpp ../obsidian/v20_fabricate.cpp ../obsidian/v20_render_chunk.cpp
    ../obsidian/csg/csg_main.cpp ../obsidian/csg/csg_spots.cpp
    ../obsidian/csg/csg_bsp.cpp ../obsidian/csg/csg_shade.cpp ../obsidian/csg/csg_doom.cpp ../obsidian/csg/doom_output.cpp
    ../obsidian/v20_render_area.cpp ../obsidian/v20_render_spots.cpp
    ../obsidian/v20_player.cpp ../obsidian/v20_monster_fill.cpp ../obsidian/v20_fight.cpp ../obsidian/v20_items.cpp)
add_test(NAME obsidian_v20_primitives COMMAND obsidian_v20_tests)

# FASE 1.5: prefab assembler, validator and tools
set(PREFAB_SOURCES ../prefab/prefab_udmf.cpp ../prefab/prefab_specials.cpp ../prefab/prefab_acs.cpp ../prefab/prefab_geom.cpp
    ../prefab/prefab.cpp ../prefab/prefab_assembler.cpp ../prefab/prefab_check.cpp)
add_executable(uzb_prefab uzb_prefab.cpp ../proc_info.cpp ${PREFAB_SOURCES})
if(WIN32)
    target_link_libraries(uzb_prefab PRIVATE ws2_32) # serve: the validator of Prefab Forge
endif()
add_executable(prefab_tests prefab_tests.cpp ../proc_info.cpp ${PREFAB_SOURCES})
add_test(NAME prefab_assembler COMMAND prefab_tests)

set(OBSIDIAN_V20_SOURCE "" CACHE PATH "Optional pinned Obsidian source for test-only RNG comparison")
if(OBSIDIAN_V20_SOURCE)
    target_sources(obsidian_v20_tests PRIVATE
        "${OBSIDIAN_V20_SOURCE}/source_files/obsidian_main/sys_xoshiro.cc")
    target_include_directories(obsidian_v20_tests PRIVATE "${OBSIDIAN_V20_SOURCE}/source_files")
    target_compile_definitions(obsidian_v20_tests PRIVATE BLOOM_TEST_OBSIDIAN_V20)
endif()
