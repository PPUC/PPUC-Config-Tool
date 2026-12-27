# Lua as the static target ppuc_config_lua, linked privately into the core: the rules editor
# compiles a rule without running it (validate/LuaCheck.cpp), and the rules preview runs a game's
# rules in ppuc's simulator (sim/RulesPreview.cpp), both with the Lua ppuc runs. The version is
# ppuc's LUA_VERSION (ppuc/platforms/config.sh). Of the standard libraries only those ppuc opens
# are built: base, table, string and math; none that reaches files or programs.
set(PPUC_CONFIG_LUA_VERSION "5.5.1")
set(PPUC_CONFIG_LUA_SHA256 "1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce")
set(PPUC_CONFIG_LUA_DIR "" CACHE PATH
    "folder holding a Lua release (with src/); empty fetches the pinned one")

if(PPUC_CONFIG_LUA_DIR)
    get_filename_component(ppuc_config_lua_dir "${PPUC_CONFIG_LUA_DIR}" ABSOLUTE
        BASE_DIR "${PROJECT_SOURCE_DIR}")
else()
    include(FetchContent)
    FetchContent_Declare(lua
        URL "https://www.lua.org/ftp/lua-${PPUC_CONFIG_LUA_VERSION}.tar.gz"
        URL_HASH "SHA256=${PPUC_CONFIG_LUA_SHA256}"
        DOWNLOAD_EXTRACT_TIMESTAMP ON
        # Lua's tarball has a Makefile, no CMake project: a folder without CMakeLists.txt makes
        # FetchContent_MakeAvailable only download and extract it.
        SOURCE_SUBDIR no-cmake-project)
    FetchContent_MakeAvailable(lua)
    set(ppuc_config_lua_dir "${lua_SOURCE_DIR}")
endif()

set(ppuc_config_lua_sources)
foreach(name lapi lauxlib lcode lctype ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes
        lparser lstate lstring ltable ltm lundump lvm lzio
        lbaselib lmathlib lstrlib ltablib)
    list(APPEND ppuc_config_lua_sources "${ppuc_config_lua_dir}/src/${name}.c")
endforeach()

add_library(ppuc_config_lua STATIC ${ppuc_config_lua_sources})
target_include_directories(ppuc_config_lua SYSTEM PUBLIC "${ppuc_config_lua_dir}/src")
set_target_properties(ppuc_config_lua PROPERTIES POSITION_INDEPENDENT_CODE ON LINKER_LANGUAGE C
    C_STANDARD 99)
if(MSVC)
    target_compile_options(ppuc_config_lua PRIVATE /w)
else()
    target_compile_options(ppuc_config_lua PRIVATE -w)
endif()
