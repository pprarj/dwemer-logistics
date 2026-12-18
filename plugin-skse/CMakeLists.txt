cmake_minimum_required(VERSION 3.21)

# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 Awrawra
# Pure rules/tests and engine-bound DLL use separate targets.
project(
    DwemerLogistics
    VERSION 1.3.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/Version.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/Version.h"
    @ONLY
)

find_package(toml11 CONFIG REQUIRED)

add_library(DwemerLogisticsEngine STATIC
    src/Engine/ContainerPreset.cpp
    src/Engine/ContainerSave.cpp
    src/Engine/CraftQueue.cpp
    src/Engine/SmithingXp.cpp
    src/Engine/AmbiguityResolver.cpp
    src/Engine/RouterGraph.cpp
    src/Engine/VirtualInventory.cpp
    src/Engine/Config.cpp
    src/Engine/AlchemyEffect.cpp
    src/Engine/Craftability.cpp
    src/Engine/AlchemyKnowledge.cpp
    src/Engine/StashCapacity.cpp
)
target_compile_features(DwemerLogisticsEngine PUBLIC cxx_std_23)
target_link_libraries(DwemerLogisticsEngine PUBLIC toml11::toml11)
target_include_directories(DwemerLogisticsEngine PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

add_executable(DwemerLogisticsTests
    tests/main.cpp
    tests/test_container_presets.cpp
    tests/test_craft_queue.cpp
    tests/test_smithing_xp.cpp
    tests/test_ambiguity_resolver.cpp
    tests/test_router_graph.cpp
    tests/test_virtual_inventory.cpp
    tests/test_config.cpp
    tests/test_alchemy_effect.cpp
    tests/test_craftability.cpp
    tests/test_alchemy_knowledge.cpp
    tests/test_stash_capacity.cpp
    tests/test_cosave_dispatch.cpp
    tests/test_hotkey_context.cpp
    tests/test_container_name.cpp
    tests/test_panel_layout.cpp
)
target_link_libraries(DwemerLogisticsTests PRIVATE DwemerLogisticsEngine)
target_compile_features(DwemerLogisticsTests PRIVATE cxx_std_23)

enable_testing()
add_test(NAME DwemerLogisticsTests COMMAND DwemerLogisticsTests)

set(BUILD_TESTS OFF CACHE BOOL "Disable CommonLibSSE-NG tests in consumer" FORCE)

set(ENABLE_SKYRIM_VR OFF CACHE BOOL "Dwemer Logistics does not target VR" FORCE)

add_subdirectory(extern/commonlibsse-ng EXCLUDE_FROM_ALL)

include(extern/commonlibsse-ng/cmake/CommonLibSSE.cmake)

find_package(safetyhook CONFIG REQUIRED)

add_commonlibsse_plugin(
    ${PROJECT_NAME}
    AUTHOR "Awrawra"
    SOURCES
        src/plugin.cpp
        src/PluginDeclaration.cpp
        src/Core/Log.cpp
        src/Core/AppConfig.cpp
        src/Core/AutomatonModule.cpp
        src/Core/CraftingModule.cpp
        src/Core/LogisticsModule.cpp
        src/Core/UIModule.cpp
        src/EngineBound/ItemRefFactory.cpp
        src/EngineBound/SkillMapping.cpp
        src/EngineBound/RecipeCatalog.cpp
        src/EngineBound/CraftExecutor.cpp
        src/EngineBound/ContainerEligibility.cpp
        src/EngineBound/ContainerInventory.cpp
        src/EngineBound/ContainerRegistry.cpp
        src/EngineBound/ContainerPresets.cpp
        src/EngineBound/RuleEvaluation.cpp
        src/EngineBound/CellProximity.cpp
        src/EngineBound/Router.cpp
        src/EngineBound/VirtualInventorySync.cpp
        src/EngineBound/ConfigLoader.cpp
        src/EngineBound/AlchemyCraftExecutor.cpp
        src/EngineBound/StationDetector.cpp
        src/EngineBound/CraftingStationKeywords.cpp
        src/EngineBound/AlchemyStationKeyword.cpp
        src/EngineBound/CraftingMenuSwap.cpp
        src/EngineBound/HotkeyContext.cpp
        src/EngineBound/ContainerTargeting.cpp
        src/EngineBound/DepositAction.cpp
        src/EngineBound/CCORCompat.cpp
        src/EngineBound/AlchemyKnowledgeBuilder.cpp
        src/EngineBound/AutomatonSummonWatcher.cpp
        src/EngineBound/AutomatonStash.cpp
        src/EngineBound/AutomatonActivation.cpp
        src/EngineBound/TomeDistribution.cpp
)

target_include_directories(${PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/extern/SKSEMenuFramework"
)

# Use the handwritten declaration to retain the Address Library format 5 flag.
get_target_property(dl_sources ${PROJECT_NAME} SOURCES)
list(REMOVE_ITEM dl_sources "${CMAKE_CURRENT_BINARY_DIR}/__${PROJECT_NAME}Plugin.cpp")
set_target_properties(${PROJECT_NAME} PROPERTIES SOURCES "${dl_sources}")
target_compile_definitions(${PROJECT_NAME} PRIVATE
    DWEMERLOGISTICS_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    DWEMERLOGISTICS_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    DWEMERLOGISTICS_VERSION_PATCH=${PROJECT_VERSION_PATCH})

target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_23)

target_link_libraries(${PROJECT_NAME} PRIVATE
    DwemerLogisticsEngine
    safetyhook::safetyhook
    toml11::toml11
)

target_include_directories(${PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
)

target_precompile_headers(${PROJECT_NAME} PRIVATE src/PCH.h)

if(NOT DEFINED DWEMERLOGISTICS_OUTPUT_FOLDER AND DEFINED ENV{DWEMERLOGISTICS_OUTPUT_FOLDER})
    set(DWEMERLOGISTICS_OUTPUT_FOLDER "$ENV{DWEMERLOGISTICS_OUTPUT_FOLDER}")
endif()

if(MSVC)
    target_link_options(${PROJECT_NAME} PRIVATE "/Brepro")
endif()

if(NOT DEFINED DWEMERLOGISTICS_OUTPUT_FOLDER)
    set(DWEMERLOGISTICS_OUTPUT_FOLDER "" CACHE PATH "Optional explicit DLL/config deployment directory")
endif()

if(DWEMERLOGISTICS_OUTPUT_FOLDER)
    message(STATUS "DLL deploy folder: ${DWEMERLOGISTICS_OUTPUT_FOLDER}")
    add_custom_command(
        TARGET ${PROJECT_NAME}
        POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${DWEMERLOGISTICS_OUTPUT_FOLDER}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:${PROJECT_NAME}>" "${DWEMERLOGISTICS_OUTPUT_FOLDER}"
        VERBATIM
    )

    add_custom_command(
        TARGET ${PROJECT_NAME}
        POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/../config/DwemerLogistics.toml" "${DWEMERLOGISTICS_OUTPUT_FOLDER}"
        VERBATIM
    )
endif()
