cmake_minimum_required(VERSION 3.24)

project(breakout CXX)

set(CMAKE_CXX_STANDARD 17)

set(CMAKE_EXPORT_COMMANDS ON)

find_package(Vulkan REQUIRED)
find_package(glfw3 REQUIRED)

add_executable(breakout main.cpp)

target_link_libraries(breakout PRIVATE Vulkan::Vulkan glfw)
