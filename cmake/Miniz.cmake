# miniz as the static target miniz, linked privately into the core (io/Zip.cpp only). The zip
# library ColorizingDMD writes its project files with. Built here from the release's single
# file (miniz.c, miniz.h): miniz's own CMake project asks for a CMake older than 3.5.
set(PPUC_CONFIG_MINIZ_VERSION "3.1.2")
set(PPUC_CONFIG_MINIZ_DIR "" CACHE PATH
    "folder holding miniz.c and miniz.h of a release; empty fetches the pinned one")

if(PPUC_CONFIG_MINIZ_DIR)
    get_filename_component(ppuc_config_miniz_dir "${PPUC_CONFIG_MINIZ_DIR}" ABSOLUTE
        BASE_DIR "${PROJECT_SOURCE_DIR}")
else()
    include(FetchContent)
    FetchContent_Declare(miniz
        URL "https://github.com/richgel999/miniz/releases/download/${PPUC_CONFIG_MINIZ_VERSION}/miniz-${PPUC_CONFIG_MINIZ_VERSION}.zip"
        DOWNLOAD_EXTRACT_TIMESTAMP ON)
    FetchContent_MakeAvailable(miniz)
    set(ppuc_config_miniz_dir "${miniz_SOURCE_DIR}")
endif()

add_library(miniz STATIC "${ppuc_config_miniz_dir}/miniz.c")
target_include_directories(miniz SYSTEM PUBLIC "${ppuc_config_miniz_dir}")
set_target_properties(miniz PROPERTIES POSITION_INDEPENDENT_CODE ON LINKER_LANGUAGE C)
if(MSVC)
    target_compile_options(miniz PRIVATE /w)
else()
    target_compile_options(miniz PRIVATE -w)
endif()
