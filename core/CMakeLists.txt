# The core: the game model, its files and everything else without a user interface. No Qt, so
# that the CLI and the tests use it headless (as ColorizingDMD's core).
add_library(ppuc_config_core STATIC
    edit/History.cpp
    import/ContentImport.cpp
    import/DrupalTerms.cpp
    io/Ini.cpp
    io/Json.cpp
    io/Yaml.cpp
    io/Zip.cpp
    model/BoardTypes.cpp
    model/Game.cpp
    model/IniKeys.cpp
    model/Schema.cpp
    model/TeamState.cpp
    project/ComponentEntries.cpp
    project/ProjectFile.cpp
    runtime/GameFolderImport.cpp
    team/Claims.cpp
    team/Team.cpp
    runtime/RuntimePart.cpp
    validate/Validation.cpp
    value/Value.cpp
)

target_include_directories(ppuc_config_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

# PRIVATE: only io/Yaml.cpp includes yaml-cpp and only io/Zip.cpp miniz; no header of the core
# does, so neither reaches the targets that link it.
target_link_libraries(ppuc_config_core
    PRIVATE
        yaml-cpp::yaml-cpp
        miniz
)

target_compile_definitions(ppuc_config_core PUBLIC PPUC_CONFIG_VERSION="${PROJECT_VERSION}")

ppuc_config_enable_warnings(ppuc_config_core)
