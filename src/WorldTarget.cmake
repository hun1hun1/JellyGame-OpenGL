add_library(JellyGameWorld STATIC
    "${CMAKE_CURRENT_LIST_DIR}/StageTwoJoltPhysics.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/StageTwoGame.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/StageThreeRules.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/StageThreeNavigation.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/StageThreeAgent.cpp")
target_link_libraries(JellyGameWorld PUBLIC JellyGameRuntime PRIVATE Jolt::Jolt
    RecastNavigation::Recast RecastNavigation::Detour)
target_compile_definitions(JellyGameWorld PRIVATE JELLYGAME_PORTABLE_MAP_RANDOM)
set_target_properties(JellyGameWorld PROPERTIES POSITION_INDEPENDENT_CODE ON)
