cmake_minimum_required(VERSION 3.24)

project(breakout CXX)

set(CMAKE_CXX_STANDARD 17)

set(CMAKE_EXPORT_COMMANDS ON)

find_package(Vulkan REQUIRED)
# Windows: build the C++ runtime into the exe, so friends don't need to install it
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

# Use the installed GLFW, or download it if there isn't one
include(FetchContent)
FetchContent_Declare(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
    FIND_PACKAGE_ARGS NAMES glfw3)
FetchContent_MakeAvailable(glfw)

add_executable(breakout main.cpp)

target_link_libraries(breakout PRIVATE Vulkan::Vulkan glfw)
