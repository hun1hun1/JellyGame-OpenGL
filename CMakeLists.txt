cmake_minimum_required(VERSION 3.21)
project(JellyGameOpenGL LANGUAGES CXX)

find_package(glfw3 CONFIG REQUIRED)
find_package(glad CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)

add_executable(JellyGameOpenGL src/main.cpp)
target_compile_features(JellyGameOpenGL PRIVATE cxx_std_17)
target_compile_definitions(JellyGameOpenGL PRIVATE GLFW_INCLUDE_NONE)
target_link_libraries(JellyGameOpenGL PRIVATE glfw glad::glad glm::glm-header-only)

set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT JellyGameOpenGL)