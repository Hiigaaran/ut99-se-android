cmake_minimum_required(VERSION 3.22)
project(UT99SEAndroid C CXX)

if(NOT ANDROID)
	message(FATAL_ERROR "This CMake entry point is for the Android NDK only.")
endif()

if(NOT ANDROID_ABI STREQUAL "arm64-v8a" AND NOT ANDROID_ABI STREQUAL "x86_64")
	message(FATAL_ERROR "Only arm64-v8a and x86_64 are supported, not ${ANDROID_ABI}.")
endif()

get_filename_component(PROJECT_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
set(SDL3_ROOT "${PROJECT_ROOT}/third_party/SDL3")
set(ENGINE_ROOT "${PROJECT_ROOT}/engine")

# SDL3 as a shared library: SDLActivity loads libSDL3.so before libmain.so.
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory("${SDL3_ROOT}" "${CMAKE_BINARY_DIR}/SDL3")

# Let SurrealWidgets use the in-tree SDL3 target instead of find_package().
set(SDL3_FOUND TRUE)
set(SDL3_INCLUDE_DIRS "${SDL3_ROOT}/include")
include_directories("${SDL3_ROOT}/include")

add_subdirectory("${ENGINE_ROOT}" "${CMAKE_BINARY_DIR}/engine")
