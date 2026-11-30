cmake_minimum_required(VERSION 3.16)
project(BlooMProceduralTests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
add_executable(bloom_proc_tests proc_tests.cpp ../proc_map.cpp ../proc_provider.cpp ../proc_grammar.cpp ../proc_shapes.cpp ../proc_level.cpp ../proc_detail.cpp ../proc_director.cpp ../proc_progression.cpp ../proc_combat.cpp)
target_sources(bloom_proc_tests PRIVATE ../obsidian/grower.cpp ../obsidian/geometry.cpp ../obsidian/cave.cpp ../obsidian/global_grower.cpp ../obsidian/seed.cpp)
find_package(Threads REQUIRED)
target_link_libraries(bloom_proc_tests PRIVATE Threads::Threads)
enable_testing()
add_test(NAME procedural_contracts COMMAND bloom_proc_tests)

add_executable(obsidian_v20_tests obsidian_v20_tests.cpp
    ../obsidian/v20_random.cpp ../obsidian/prefab_fit.cpp ../obsidian/brush.cpp
    ../obsidian/seed.cpp ../obsidian/grammar.cpp ../obsidian/grammar_catalog.cpp
    ../obsidian/growth_state.cpp ../obsidian/stair_prefabs.cpp
    ../obsidian/csg_overlap.cpp ../obsidian/csg_reach.cpp ../obsidian/doom_sector.cpp
    ../obsidian/v20_data.cpp)
add_test(NAME obsidian_v20_primitives COMMAND obsidian_v20_tests)

set(OBSIDIAN_V20_SOURCE "" CACHE PATH "Optional pinned Obsidian source for test-only RNG comparison")
if(OBSIDIAN_V20_SOURCE)
    target_sources(obsidian_v20_tests PRIVATE
        "${OBSIDIAN_V20_SOURCE}/source_files/obsidian_main/sys_xoshiro.cc")
    target_include_directories(obsidian_v20_tests PRIVATE "${OBSIDIAN_V20_SOURCE}/source_files")
    target_compile_definitions(obsidian_v20_tests PRIVATE BLOOM_TEST_OBSIDIAN_V20)
endif()
