# appconfig - header-only C++11 reading and validation of a JSON config file.
#
# Minimum 3.5 for the same reason as jsonw: it is the oldest version CMake 4.x
# still accepts, and it works with the cmake3 package on CentOS 7. The stock
# CentOS 7 "cmake" is 2.8.12 and is too old - use cmake3 there.
cmake_minimum_required(VERSION 3.5)

# The version lives in include/appconfig/version.hpp and is read out of it, so
# that the header a program compiles against and the version CMake reports can
# never drift apart.
file(READ "${CMAKE_CURRENT_LIST_DIR}/include/appconfig/version.hpp" _appconfig_version_header)
foreach(_part MAJOR MINOR PATCH)
    string(REGEX MATCH "define APPCONFIG_VERSION_${_part} ([0-9]+)"
           _matched "${_appconfig_version_header}")
    if(NOT _matched)
        message(FATAL_ERROR "cannot find APPCONFIG_VERSION_${_part} in include/appconfig/version.hpp")
    endif()
    set(_appconfig_version_${_part} "${CMAKE_MATCH_1}")
endforeach()
unset(_appconfig_version_header)

project(appconfig
        VERSION "${_appconfig_version_MAJOR}.${_appconfig_version_MINOR}.${_appconfig_version_PATCH}"
        LANGUAGES CXX)

message(STATUS "appconfig: version ${PROJECT_VERSION}")

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)        # plain C++11, no GNU extensions

option(APPCONFIG_BUILD_TESTS    "Build the appconfig test suite" ON)
option(APPCONFIG_BUILD_EXAMPLES "Build the appconfig examples"   ON)
option(APPCONFIG_WERROR         "Turn compiler warnings into errors" OFF)

set(APPCONFIG_JSONW_DIR "" CACHE PATH
    "Directory holding jsonw, if it is neither external/jsonw nor a sibling of this one")

# ---------------------------------------------------------------------------
# find jsonw
#
# appconfig is built on jsonw (https://github.com/elampros/jsonw) and on nothing
# else; json-c comes in through jsonw. Four ways to point at it, in this order:
#
#   1. the enclosing project already added jsonw, so the target is there
#   2. -DAPPCONFIG_JSONW_DIR=/path/to/jsonw
#   3. external/jsonw - the git submodule, which is the usual case:
#        git clone --recurse-submodules https://github.com/elampros/app-config-cxx
#        git submodule update --init          (in a clone that already exists)
#   4. ../jsonw - a checkout next to this one
# ---------------------------------------------------------------------------

if(TARGET jsonw)
    message(STATUS "appconfig: using the jsonw target the enclosing project defined")
else()
    if(APPCONFIG_JSONW_DIR)
        set(_jsonw_dir "${APPCONFIG_JSONW_DIR}")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/jsonw/CMakeLists.txt")
        set(_jsonw_dir "${CMAKE_CURRENT_SOURCE_DIR}/external/jsonw")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../jsonw/CMakeLists.txt")
        set(_jsonw_dir "${CMAKE_CURRENT_SOURCE_DIR}/../jsonw")
    else()
        message(FATAL_ERROR
            "jsonw was not found.\n"
            "  git submodule update --init\n"
            "or point CMake at a checkout of it with -DAPPCONFIG_JSONW_DIR=/path/to/jsonw")
    endif()

    # jsonw's own tests and examples are its business, not ours. FORCE because
    # jsonw declares them with option(), and with CMP0077 unset (minimum 3.5)
    # option() would write over a plain variable.
    set(JSONW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
    set(JSONW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)

    message(STATUS "appconfig: jsonw from ${_jsonw_dir}")
    add_subdirectory("${_jsonw_dir}" "${CMAKE_CURRENT_BINARY_DIR}/jsonw")
endif()

# ---------------------------------------------------------------------------
# the library itself: headers only, nothing to compile
# ---------------------------------------------------------------------------

add_library(appconfig INTERFACE)
target_include_directories(appconfig INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(appconfig INTERFACE jsonw)

# Warning flags are for our own targets, not for users of the library, who may
# well build with different settings.
set(APPCONFIG_WARNINGS -Wall -Wextra -pedantic)
if(APPCONFIG_WERROR)
    list(APPEND APPCONFIG_WARNINGS -Werror)
endif()

# ---------------------------------------------------------------------------
# tests
# ---------------------------------------------------------------------------

if(APPCONFIG_BUILD_TESTS)
    enable_testing()
    add_executable(test_appconfig tests/test_appconfig.cpp)
    target_link_libraries(test_appconfig PRIVATE appconfig)
    target_include_directories(test_appconfig PRIVATE tests)
    target_compile_options(test_appconfig PRIVATE ${APPCONFIG_WARNINGS})
    add_test(NAME appconfig COMMAND test_appconfig)
endif()

# ---------------------------------------------------------------------------
# tests/consumer is a project of its own: it is what a program using appconfig
# looks like from the outside. CI builds it both as a subproject of a bigger
# CMake project and against the installed headers, so the two ways the README
# promises cannot quietly stop working. It is not built from here.
# ---------------------------------------------------------------------------

# ---------------------------------------------------------------------------
# examples
# ---------------------------------------------------------------------------

# An example is documentation that compiles, which is only half of it: it is
# also documentation that runs. Each one returns non-zero if what it says turns
# out not to be true, so when the tests are built too, each is registered as a
# test and ctest runs the lot. A new example cannot then be forgotten by CI.
if(APPCONFIG_BUILD_EXAMPLES)
    set(APPCONFIG_EXAMPLES
        demo              # the short one: plain structs
        station_monitor)  # the full one: real classes, nested sections, enums

    foreach(_example ${APPCONFIG_EXAMPLES})
        add_executable(${_example} "examples/${_example}.cpp")
        target_link_libraries(${_example} PRIVATE appconfig)
        target_compile_options(${_example} PRIVATE ${APPCONFIG_WARNINGS})
        if(APPCONFIG_BUILD_TESTS)
            add_test(NAME "example_${_example}" COMMAND ${_example})
        endif()
    endforeach()
endif()

# ---------------------------------------------------------------------------
# installing: copy the headers, nothing else
# ---------------------------------------------------------------------------

include(GNUInstallDirs)
install(DIRECTORY include/appconfig DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
