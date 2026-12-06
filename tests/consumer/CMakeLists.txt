# A project of its own, standing in for one that uses appconfig.
#
# The interesting part is that it pulls jsonw in itself, before appconfig: that
# is the case where appconfig must use the jsonw target that is already there
# rather than add a second one, and nothing in appconfig's own build exercises
# it. CI configures this directory as its own project.
cmake_minimum_required(VERSION 3.5)

project(appconfig_consumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Our own dependency on jsonw, added before appconfig knows anything about it.
set(JSONW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(JSONW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../../external/jsonw" jsonw)

# appconfig, which now has to find the jsonw target above.
set(APPCONFIG_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(APPCONFIG_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../.." appconfig)

add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE appconfig)
target_compile_options(consumer PRIVATE -Wall -Wextra -pedantic)
