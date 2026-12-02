cmake_minimum_required(VERSION 3.21)
project(JellyGameOpenGL LANGUAGES CXX)

find_package(glfw3 CONFIG REQUIRED)
find_package(glad CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(unofficial-omniverse-physx-sdk CONFIG REQUIRED)
find_package(recastnavigation CONFIG REQUIRED)
find_path(MINIAUDIO_INCLUDE_DIR miniaudio.h REQUIRED)

add_executable(JellyGameOpenGL src/main.cpp src/StageOneSample.cpp src/StageTwoPhysics.cpp
    src/StageTwoRules.cpp src/StageTwoGame.cpp src/StageTwoRender.cpp src/StageThreeRules.cpp
    src/StageThreeNavigation.cpp src/StageThreeAgent.cpp src/StageThreeVerify.cpp
    src/StageFourRender.cpp src/StageFourMotion.cpp src/StageFive.cpp src/StageFiveAudio.cpp)
target_compile_features(JellyGameOpenGL PRIVATE cxx_std_17)
target_compile_definitions(JellyGameOpenGL PRIVATE GLFW_INCLUDE_NONE)
target_include_directories(JellyGameOpenGL PRIVATE "${MINIAUDIO_INCLUDE_DIR}")
target_link_libraries(JellyGameOpenGL PRIVATE glfw glad::glad glm::glm-header-only
    nlohmann_json::nlohmann_json unofficial::omniverse-physx-sdk::sdk RecastNavigation::Recast
    RecastNavigation::Detour windowscodecs ole32)

set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT JellyGameOpenGL)

include(CTest)
if(BUILD_TESTING)
    add_executable(StageOneRuntimeTest tests/StageOneRuntimeTest.cpp)
    target_compile_features(StageOneRuntimeTest PRIVATE cxx_std_17)
    target_include_directories(StageOneRuntimeTest PRIVATE src)
    target_link_libraries(StageOneRuntimeTest PRIVATE glm::glm-header-only)
    add_test(NAME StageOneRuntime COMMAND StageOneRuntimeTest)

    add_executable(StageTwoRulesTest tests/StageTwoRulesTest.cpp src/StageTwoRules.cpp)
    target_compile_features(StageTwoRulesTest PRIVATE cxx_std_17)
    target_include_directories(StageTwoRulesTest PRIVATE src)
    target_link_libraries(StageTwoRulesTest PRIVATE glm::glm-header-only)
    add_test(NAME StageTwoRules COMMAND StageTwoRulesTest)

    add_executable(StageThreeRulesTest tests/StageThreeRulesTest.cpp src/StageThreeRules.cpp)
    target_compile_features(StageThreeRulesTest PRIVATE cxx_std_17)
    target_include_directories(StageThreeRulesTest PRIVATE src)
    target_link_libraries(StageThreeRulesTest PRIVATE glm::glm-header-only)
    add_test(NAME StageThreeRules COMMAND StageThreeRulesTest)

    add_executable(StageFourMotionTest tests/StageFourMotionTest.cpp src/StageFourMotion.cpp)
    target_compile_features(StageFourMotionTest PRIVATE cxx_std_17)
    target_include_directories(StageFourMotionTest PRIVATE src)
    target_link_libraries(StageFourMotionTest PRIVATE glm::glm-header-only nlohmann_json::nlohmann_json)
    add_test(NAME StageFourMotion COMMAND StageFourMotionTest)
endif()
