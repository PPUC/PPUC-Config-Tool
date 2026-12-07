# Blockly's Lua generator in Qt's JavaScript engine (libs/blockly): a rule's blocks into Lua,
# as config-tool made it, for the window and for ppuc-config; and the editor's page
# (BlocklyPage), which the window shows in Qt WebView or a web browser.
add_library(ppuc_config_blockly STATIC BlocklyLua.cpp BlocklyLua.h BlocklyPage.cpp BlocklyPage.h
    BlocklyRules.cpp BlocklyRules.h)
target_include_directories(ppuc_config_blockly PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ppuc_config_blockly PUBLIC ppuc_config_core Qt6::Core PRIVATE Qt6::Qml)
qt_add_resources(ppuc_config_blockly "blockly_js"
    PREFIX "/blockly"
    BASE "${PROJECT_SOURCE_DIR}/libs/blockly"
    FILES
        "${PROJECT_SOURCE_DIR}/libs/blockly/blockly_compressed.js"
        "${PROJECT_SOURCE_DIR}/libs/blockly/msg/en.js"
        "${PROJECT_SOURCE_DIR}/libs/blockly/blocks_compressed.js"
        "${PROJECT_SOURCE_DIR}/libs/blockly/lua_compressed.js"
        "${PROJECT_SOURCE_DIR}/libs/blockly/ppuc-blocks.js"
        "${PROJECT_SOURCE_DIR}/libs/blockly/ppuc-toolbox.js"
        "${PROJECT_SOURCE_DIR}/libs/blockly/ppuc-editor.js")
ppuc_config_enable_warnings(ppuc_config_blockly)
