# The core: the game model, its files and everything else without a user interface. No Qt, so
# that the CLI and the tests use it headless (as ColorizingDMD's core).
add_library(ppuc_config_core STATIC
    edit/Clipboard.cpp
    edit/History.cpp
    edit/VariantImport.cpp
    import/Archive.cpp
    import/ContentImport.cpp
    import/DrupalTerms.cpp
    io/Ini.cpp
    io/Json.cpp
    io/TarGz.cpp
    io/Yaml.cpp
    io/Zip.cpp
    lsp/LuaWorkspace.cpp
    model/BoardTypes.cpp
    model/Game.cpp
    model/IniKeys.cpp
    model/IniPages.cpp
    model/IniTiers.cpp
    model/LuaApi.cpp
    model/Schema.cpp
    model/Sources.cpp
    project/ProjectFile.cpp
    project/TableFolder.cpp
    project/VariantExport.cpp
    runtime/GameFolderImport.cpp
    runtime/Library.cpp
    runtime/Packs.cpp
    runtime/RuntimePart.cpp
    runtime/Variants.cpp
    runtime/Wiring.cpp
    text/Message.cpp
    validate/Checklist.cpp
    validate/LuaCheck.cpp
    validate/Validation.cpp
    value/Value.cpp
    wizard/DeviceData.cpp
    wizard/ExtractionPrompt.cpp
    wizard/GameBuilder.cpp
    wizard/HardwareAllocator.cpp
    wizard/Platform.cpp
    wizard/PlayfieldDiagram.cpp
)

target_include_directories(ppuc_config_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

# PRIVATE: only io/Yaml.cpp includes yaml-cpp, only io/Zip.cpp miniz and only validate/LuaCheck.cpp
# Lua; no header of the core does, so none of them reaches the targets that link it.
target_link_libraries(ppuc_config_core
    PRIVATE
        yaml-cpp::yaml-cpp
        miniz
        ppuc_config_lua
)

target_compile_definitions(ppuc_config_core PUBLIC PPUC_CONFIG_VERSION="${PROJECT_VERSION}")

ppuc_config_enable_warnings(ppuc_config_core)
