cmake_minimum_required(VERSION 3.21)
option(JELLYGAME_USE_JOLT "Use the shared Jolt world in the Windows game" OFF)

option(JELLYGAME_BUILD_CLIENT "Build the Windows client and its presentation tests" ON)
if(NOT JELLYGAME_BUILD_CLIENT)
    set(VCPKG_MANIFEST_NO_DEFAULT_FEATURES ON)
endif()
project(JellyGameOpenGL LANGUAGES CXX)

option(JELLYGAME_REQUIRE_REPLAY "Require the complete Jolt map tests in this build" OFF)

find_package(glm CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(recastnavigation CONFIG REQUIRED)
include(src/RuntimeTarget.cmake)
if(JELLYGAME_USE_JOLT)
    include(src/JoltTarget.cmake)
elseif(JELLYGAME_BUILD_CLIENT)
    find_package(unofficial-omniverse-physx-sdk CONFIG REQUIRED)
else()
    message(FATAL_ERROR "The standalone core requires JELLYGAME_USE_JOLT=ON and STAGE7_DEPENDENCIES")
endif()
include(src/WorldTarget.cmake)
include(src/CoreTarget.cmake)

if(JELLYGAME_BUILD_CLIENT)
    find_package(glfw3 CONFIG REQUIRED)
    find_package(glad CONFIG REQUIRED)
    find_path(MINIAUDIO_INCLUDE_DIR miniaudio.h REQUIRED)
    include(src/ClientTarget.cmake)
    include(src/PresentationTarget.cmake)
    add_executable(JellyGameOpenGL src/main.cpp src/UnitySamplePreview.cpp src/WindowsGameClient.cpp
        src/GlfwPlayPlatform.cpp src/GameScenarioChecks.cpp src/WorldScenarioChecks.cpp
        src/OpenGlWorldRenderer.cpp src/OpenGlUiRenderer.cpp)
    target_compile_features(JellyGameOpenGL PRIVATE cxx_std_17)
    target_compile_definitions(JellyGameOpenGL PRIVATE GLFW_INCLUDE_NONE)
    target_link_libraries(JellyGameOpenGL PRIVATE JellyGameClient JellyGamePresentation glfw glad::glad
        windowscodecs ole32)
    set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT JellyGameOpenGL)
endif()

if(JELLYGAME_USE_JOLT)
    add_executable(StageNineReplay src/WorldReplayMain.cpp src/WorldReplay.cpp)
    target_link_libraries(StageNineReplay PRIVATE JellyGameCore)
    if(MINGW)
        target_link_options(StageNineReplay PRIVATE -municode)
    endif()
endif()

include(CTest)
set(JELLYGAME_STAGE9_CONTENT "" CACHE PATH "Path to exported content containing play.json")
if(JELLYGAME_REQUIRE_REPLAY AND NOT (BUILD_TESTING AND JELLYGAME_USE_JOLT AND
        EXISTS "${JELLYGAME_STAGE9_CONTENT}/play.json"))
    message(FATAL_ERROR "Required Jolt replay unavailable. Check BUILD_TESTING, JELLYGAME_USE_JOLT and JELLYGAME_STAGE9_CONTENT.")
endif()
if(BUILD_TESTING)
    add_executable(StageOneRuntimeTest tests/RuntimeSessionTest.cpp)
    target_compile_features(StageOneRuntimeTest PRIVATE cxx_std_17)
    target_include_directories(StageOneRuntimeTest PRIVATE src)
    target_link_libraries(StageOneRuntimeTest PRIVATE JellyGameRuntime)
    add_executable(SessionInputTest tests/SessionInputTest.cpp)

    target_link_libraries(SessionInputTest PRIVATE JellyGameClient)

    add_test(NAME SessionInput COMMAND SessionInputTest)
    if(JELLYGAME_BUILD_CLIENT)
        target_compile_definitions(StageOneRuntimeTest PRIVATE JELLYGAME_TEST_USER_FILES=1)
        target_link_libraries(StageOneRuntimeTest PRIVATE JellyGameClient)
    endif()
    add_test(NAME StageOneRuntime COMMAND StageOneRuntimeTest)

    add_executable(StageTwoRulesTest tests/MatchRulesTest.cpp)
    target_compile_features(StageTwoRulesTest PRIVATE cxx_std_17)
    target_include_directories(StageTwoRulesTest PRIVATE src)
    target_link_libraries(StageTwoRulesTest PRIVATE JellyGameRuntime)
    add_test(NAME StageTwoRules COMMAND StageTwoRulesTest)

    add_executable(StageThreeRulesTest tests/MapEnvironmentRulesTest.cpp src/MapEnvironmentRules.cpp)
    target_compile_features(StageThreeRulesTest PRIVATE cxx_std_17)
    target_include_directories(StageThreeRulesTest PRIVATE src)
    target_link_libraries(StageThreeRulesTest PRIVATE glm::glm-header-only)
    add_test(NAME StageThreeRules COMMAND StageThreeRulesTest)

    add_executable(CoreProtocolTest tests/CoreProtocolTest.cpp)
    target_link_libraries(CoreProtocolTest PRIVATE JellyGameCore)
    add_test(NAME CoreProtocol COMMAND CoreProtocolTest "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/core")

    if(JELLYGAME_BUILD_CLIENT)
        add_executable(StageFourMotionTest tests/ClothSimulationTest.cpp src/ClothSimulation.cpp)
        target_compile_features(StageFourMotionTest PRIVATE cxx_std_17)
        target_include_directories(StageFourMotionTest PRIVATE src)
        target_link_libraries(StageFourMotionTest PRIVATE glm::glm-header-only nlohmann_json::nlohmann_json)
        add_test(NAME StageFourMotion COMMAND StageFourMotionTest)
    endif()

    if(JELLYGAME_USE_JOLT AND JELLYGAME_STAGE9_CONTENT)
        add_test(NAME StageNineFullMap COMMAND StageNineReplay "${JELLYGAME_STAGE9_CONTENT}")
        foreach(testName IN ITEMS ClassicHostReplay ModeRules)
            add_executable(${testName}Test tests/${testName}Test.cpp)
            target_link_libraries(${testName}Test PRIVATE JellyGameCore)
            add_test(NAME ${testName} COMMAND ${testName}Test "${JELLYGAME_STAGE9_CONTENT}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/core")
        endforeach()

        add_executable(MultiplayerWorldTest tests/MultiplayerWorldTest.cpp)
        target_link_libraries(MultiplayerWorldTest PRIVATE JellyGameCore)
        add_test(NAME MultiplayerWorld COMMAND MultiplayerWorldTest "${JELLYGAME_STAGE9_CONTENT}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/core")
        add_executable(CoreReplayTest tests/CoreReplayTest.cpp)
        target_link_libraries(CoreReplayTest PRIVATE JellyGameCore)
        add_test(NAME CoreReplay COMMAND CoreReplayTest "${JELLYGAME_STAGE9_CONTENT}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/core")
        if(JELLYGAME_BUILD_CLIENT)
            add_executable(WorldViewTest tests/WorldViewTest.cpp)
            target_link_libraries(WorldViewTest PRIVATE JellyGameClient)
            add_test(NAME WorldView COMMAND WorldViewTest "${JELLYGAME_STAGE9_CONTENT}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/core")

            add_executable(PlaybackCadenceTest tests/PlaybackCadenceTest.cpp)
            target_link_libraries(PlaybackCadenceTest PRIVATE JellyGameClient)
            add_executable(
                MultiplayerSessionTest
                tests/MultiplayerSessionTest.cpp
            )

            target_link_libraries(
                MultiplayerSessionTest
                PRIVATE JellyGameClient
            )

            add_test(
                NAME MultiplayerSession
                COMMAND MultiplayerSessionTest
                "${JELLYGAME_STAGE9_CONTENT}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/core"
            )
            if(MINGW)
                target_link_options(PlaybackCadenceTest PRIVATE -municode)
            endif()
            add_test(NAME PlaybackCadence COMMAND PlaybackCadenceTest "${JELLYGAME_STAGE9_CONTENT}")
        endif()
    endif()
endif()
