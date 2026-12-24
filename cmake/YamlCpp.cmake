# yaml-cpp as the static target yaml-cpp::yaml-cpp, linked privately into the core only: no
# header of the core includes it, so nothing that links the core sees it.
#
# The commit is the one libppuc pins (YAML_CPP_SHA in libppuc/platforms/config.sh). Raise both
# together.
set(PPUC_CONFIG_YAML_CPP_SHA "fce6a3c2ead8ac4146e7f6345f8e34b63f989311")
set(PPUC_CONFIG_YAML_CPP_DIR "" CACHE PATH
    "yaml-cpp source checkout; empty fetches the pinned commit from GitHub")

set(YAML_CPP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_CONTRIB OFF CACHE BOOL "" FORCE)
set(YAML_CPP_INSTALL OFF CACHE BOOL "" FORCE)
set(YAML_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

if(PPUC_CONFIG_YAML_CPP_DIR)
    get_filename_component(ppuc_config_yaml_dir "${PPUC_CONFIG_YAML_CPP_DIR}" ABSOLUTE
        BASE_DIR "${PROJECT_SOURCE_DIR}")
    add_subdirectory("${ppuc_config_yaml_dir}" "${CMAKE_BINARY_DIR}/yaml-cpp" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(yaml-cpp
        URL "https://github.com/jbeder/yaml-cpp/archive/${PPUC_CONFIG_YAML_CPP_SHA}.tar.gz"
        DOWNLOAD_EXTRACT_TIMESTAMP ON)
    FetchContent_MakeAvailable(yaml-cpp)
endif()

# Third-party code: its warnings are not this project's to fix.
if(MSVC)
    target_compile_options(yaml-cpp PRIVATE /w)
else()
    target_compile_options(yaml-cpp PRIVATE -w)
endif()
