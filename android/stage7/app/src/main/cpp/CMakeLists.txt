cmake_minimum_required(VERSION 3.21)
project(JellyGameAndroidValidation LANGUAGES CXX)

find_package(SDL3 REQUIRED CONFIG)

function(AddPinnedRecastNavigation)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    set(RECASTNAVIGATION_DEMO OFF)
    set(RECASTNAVIGATION_TESTS OFF)
    set(RECASTNAVIGATION_EXAMPLES OFF)
    # Recast 1.6.0 declares CMake 3.1. Preserve these options under its older policy scope.
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
    add_subdirectory("${STAGE7_DEPENDENCIES}/recastnavigation-1.6.0"
        "${CMAKE_CURRENT_BINARY_DIR}/recast" EXCLUDE_FROM_ALL)
endfunction()
AddPinnedRecastNavigation()

add_library(glm::glm-header-only INTERFACE IMPORTED)
set_target_properties(glm::glm-header-only PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${STAGE7_DEPENDENCIES}/glm-1.0.3")
configure_file("${STAGE7_DEPENDENCIES}/json.hpp" "${CMAKE_CURRENT_BINARY_DIR}/headers/nlohmann/json.hpp" COPYONLY)
add_library(nlohmann_json::nlohmann_json INTERFACE IMPORTED)
set_target_properties(nlohmann_json::nlohmann_json PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_CURRENT_BINARY_DIR}/headers")
set(sharedSource "${CMAKE_CURRENT_LIST_DIR}/../../../../../../src")
include("${sharedSource}/RuntimeTarget.cmake")
include("${sharedSource}/JoltTarget.cmake")
include("${sharedSource}/WorldTarget.cmake")

add_library(main SHARED Main.cpp MobilePresentation.cpp ProbeAssets.cpp ProbeRenderer.cpp
    "${sharedSource}/StageFourMotion.cpp" "${sharedSource}/StageFiveFlow.cpp"
    "${sharedSource}/StageFiveAudio.cpp" "${sharedSource}/StageNineReplay.cpp")
target_compile_features(main PRIVATE cxx_std_17)
target_include_directories(main SYSTEM PRIVATE "${STAGE7_DEPENDENCIES}")
target_link_libraries(main PRIVATE JellyGameWorld SDL3::SDL3 log)

