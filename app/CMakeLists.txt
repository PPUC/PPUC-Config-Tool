set(CMAKE_AUTOMOC ON)

# The window, as a library of its own so that widget tests can link it (as ColorizingDMD's
# colorizing_qt_v2_widgets).
add_library(ppuc_config_widgets STATIC
    ComponentEditor.cpp
    ComponentEditor.h
    MainWindow.cpp
    MainWindow.h
    team/GitHub.cpp
    team/GitHub.h
    team/TeamController.cpp
    team/TeamController.h
    team/TeamDialogs.cpp
    team/TeamDialogs.h
    team/TeamRemote.cpp
    team/TeamRemote.h
)
target_include_directories(ppuc_config_widgets PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ppuc_config_widgets PUBLIC ppuc_config_core Qt6::Widgets Qt6::Network)
# The GitHub OAuth app (device flow on) the team features sign in through. A client ID is no
# secret; the environment's PPUC_CONFIG_GITHUB_CLIENT_ID overrides it at run time.
set(PPUC_CONFIG_GITHUB_CLIENT_ID "" CACHE STRING "Client ID of the GitHub OAuth app for teams")
set_property(SOURCE team/GitHub.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    "PPUC_CONFIG_GITHUB_CLIENT_ID=\"${PPUC_CONFIG_GITHUB_CLIENT_ID}\"")
target_compile_definitions(ppuc_config_widgets PUBLIC QT_NO_KEYWORDS)
ppuc_config_enable_warnings(ppuc_config_widgets)

add_executable(ppuc-config-tool main.cpp)
target_link_libraries(ppuc-config-tool PRIVATE ppuc_config_widgets)
ppuc_config_enable_warnings(ppuc-config-tool)

# On macOS an app bundle in every build, as ColorizingDMD's: the Dock and the menu bar name the
# app after the bundle. Icons, translations and packaging follow (docs/status.md).
if(APPLE)
    set_target_properties(ppuc-config-tool PROPERTIES
        OUTPUT_NAME "PPUC Config Tool"
        MACOSX_BUNDLE ON
        MACOSX_BUNDLE_BUNDLE_NAME "PPUC Config Tool"
        MACOSX_BUNDLE_GUI_IDENTIFIER org.ppuc.configtool
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
endif()
