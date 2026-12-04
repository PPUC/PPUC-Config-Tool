cmake_minimum_required(VERSION 3.20)

# The tool's version. 0.x until the first release; 1.0.0 replaces the Drupal config-tool.
project(PPUCConfigTool VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PPUC_CONFIG_BUILD_TESTS "Build the tests" ON)
option(PPUC_CONFIG_BUILD_APP "Build the editor (needs Qt 6 Widgets)" ON)
# For the release packages (packaging/, .github/workflows/config-tool.yml): the editor as the
# packages ship it (no console window on Windows).
option(PPUC_CONFIG_PACKAGE "Build the editor the way the release packages ship it" OFF)

# Only for the project's own targets, so the flags do not reach third-party code.
function(ppuc_config_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
endfunction()

# yaml-cpp at the commit libppuc pins (YAML_CPP_SHA in libppuc/platforms/config.sh), so that the
# tool reads and writes YAML with the parser the machine reads it with. A local checkout can be
# given instead, for offline builds.
include(cmake/YamlCpp.cmake)
include(cmake/Miniz.cmake)
include(cmake/Lua.cmake)

add_subdirectory(core)
add_subdirectory(cli)

# libppuc's own validator, as an executable of its own (tools/libppuc-check/README.md): the
# exported io-boards.yaml is checked by the code the machine runs, not by a copy of its rules.
add_subdirectory(tools/libppuc-check)

if(PPUC_CONFIG_BUILD_APP)
    # Multimedia: the library's preview plays videos and sounds in place.
    find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Multimedia MultimediaWidgets)
    add_subdirectory(app)
endif()

if(PPUC_CONFIG_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
