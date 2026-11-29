cmake_minimum_required(VERSION 3.16)
project(tinytopia VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# raylib 5.5: use an installed copy if present, otherwise fetch it.
find_package(raylib 5.5 QUIET)
if(NOT raylib_FOUND)
    include(FetchContent)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(raylib
        URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz)
    FetchContent_MakeAvailable(raylib)
endif()

file(GLOB TINYTOPIA_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.c)
add_executable(tinytopia ${TINYTOPIA_SOURCES})
target_include_directories(tinytopia PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(tinytopia PRIVATE raylib)
target_compile_definitions(tinytopia PRIVATE _DEFAULT_SOURCE)

if(MSVC)
    target_compile_options(tinytopia PRIVATE /W3)
    target_compile_definitions(tinytopia PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(tinytopia PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
    target_link_libraries(tinytopia PRIVATE m)
endif()
if(APPLE)
    target_link_libraries(tinytopia PRIVATE "-framework IOKit" "-framework Cocoa" "-framework OpenGL")
endif()

# The game looks for ./assets, ../assets or ../../assets next to the binary,
# so running from the build folder works out of the box.
set_target_properties(tinytopia PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
