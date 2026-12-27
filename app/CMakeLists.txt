set(CMAKE_AUTOMOC ON)

# The window, as a library of its own so that widget tests can link it (as ColorizingDMD's
# colorizing_qt_v2_widgets).
add_library(ppuc_config_widgets STATIC
    AddressSwitchView.cpp
    AddressSwitchView.h
    BoardPicture.cpp
    BoardPicture.h
    BoardsWindow.cpp
    BoardsWindow.h
    BusSession.cpp
    BusSession.h
    Appearance.cpp
    Appearance.h
    AssetBrowser.cpp
    AssetBrowser.h
    BlocklyEditor.cpp
    BlocklyEditor.h
    CollaborationWindow.cpp
    CollaborationWindow.h
    ColorEdit.cpp
    ColorEdit.h
    ComponentEditor.cpp
    ComponentEditor.h
    FieldWidgets.cpp
    FieldWidgets.h
    HandbookWindow.cpp
    HandbookWindow.h
    LedEffectPreview.cpp
    LedEffectPreview.h
    LuaEditor.cpp
    LuaLanguageServer.cpp
    LuaEditor.h
    MainWindow.cpp
    MainWindow.h
    MediaPage.cpp
    MediaPage.h
    NavigationHistory.h
    PackEditor.cpp
    PackEditor.h
    PlayfieldPage.cpp
    VpxTableImport.cpp
    PlayfieldPage.h
    Run.cpp
    Run.h
    PupConvertDialog.cpp
    SettingsDialog.cpp
    SimulatorSession.cpp
    SimulatorSession.h
    UnixStream.cpp
    UnixStream.h
    PupConvertDialog.h
    SettingsDialog.h
    SlideEditor.cpp
    SlideEditor.h
    RulesPlayfieldWindow.cpp
    RulesPlayfieldWindow.h
    ScoreboardPage.cpp
    ScoreboardPage.h
    ProjectDocument.cpp
    SourcesPage.cpp
    SourcesPage.h
    TableEditor.cpp
    TableEditor.h
    Translations.cpp
    Translations.h
    VirtualMachineWindow.cpp
    VirtualMachineWindow.h
    WheelGuard.cpp
    WiringDiagramWindow.cpp
    WiringDiagramWindow.h
    WheelGuard.h
    WizardDialog.cpp
    WizardDialog.h
    ZoomPicture.cpp
    ZoomPicture.h
)
target_include_directories(ppuc_config_widgets PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ppuc_config_widgets PUBLIC ppuc_config_core ppuc_config_blockly Qt6::Widgets Qt6::Multimedia
                                                  Qt6::MultimediaWidgets Qt6::Network)
# The LED effect preview runs io-boards' WS2812FX (libs/WS2812FX).
target_link_libraries(ppuc_config_widgets PRIVATE ws2812fx_desktop)
# Winsock: the board simulator's state socket (UnixStream.cpp).
if(WIN32)
    target_link_libraries(ppuc_config_widgets PRIVATE ws2_32)
endif()
target_compile_definitions(ppuc_config_widgets PUBLIC QT_NO_KEYWORDS)
if(PPUC_CONFIG_WITH_WEBVIEW)
    target_link_libraries(ppuc_config_widgets PUBLIC Qt6::WebView)
    target_compile_definitions(ppuc_config_widgets PUBLIC PPUC_CONFIG_WEBVIEW)
endif()
if(PPUC_CONFIG_WITH_PDF)
    target_link_libraries(ppuc_config_widgets PUBLIC Qt6::PdfWidgets)
    target_compile_definitions(ppuc_config_widgets PUBLIC PPUC_CONFIG_PDF)
endif()
ppuc_config_enable_warnings(ppuc_config_widgets)

# The translations of the user interface (Translations.h), built in under :/i18n. Qt Linguist
# edits translations/configtool_<language>.ts; the target update_translations runs lupdate over
# the sources of the user interface to add new and changed texts to them (translations/README.md).
if(PPUC_CONFIG_PACKAGE)
    # A package has the translations.
    find_package(Qt6 REQUIRED COMPONENTS LinguistTools)
else()
    find_package(Qt6 QUIET COMPONENTS LinguistTools)
endif()
if(Qt6LinguistTools_FOUND)
    # The core's texts too (text/Message.h): marked with QT_TRANSLATE_NOOP in the context
    # "ppucconfig::core", translated by the window.
    file(GLOB ppuc_config_ui_sources CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/*.h"
        "${PROJECT_SOURCE_DIR}/core/*/*.cpp" "${PROJECT_SOURCE_DIR}/core/*/*.h")
    qt_add_translations(ppuc_config_widgets
        TS_FILES "${PROJECT_SOURCE_DIR}/translations/configtool_de.ts"
        SOURCES ${ppuc_config_ui_sources}
        INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}"
        RESOURCE_PREFIX "/i18n"
        LUPDATE_OPTIONS -locations none)
    # Qt's own translations of the same languages, built in as well when this Qt has them, so
    # that no package has to ship them.
    set(ppuc_config_qt_translations "")
    foreach(language de)
        set(file "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_TRANSLATIONS}/qtbase_${language}.qm")
        if(EXISTS "${file}")
            list(APPEND ppuc_config_qt_translations "${file}")
        endif()
    endforeach()
    if(ppuc_config_qt_translations)
        qt_add_resources(ppuc_config_widgets "qt_translations"
            PREFIX "/i18n"
            BASE "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_TRANSLATIONS}"
            FILES ${ppuc_config_qt_translations})
    endif()
else()
    message(WARNING "Qt6 LinguistTools not found: the tool is built in English only")
endif()

# The handbook, read in the window (Help -> Handbook) as it is in the repository: the chapters of
# handbook/<language>/ at :/handbook/<language>/. English is complete; another language may lack a
# chapter, which is then shown in English.
file(GLOB ppuc_config_handbook_languages LIST_DIRECTORIES true "${PROJECT_SOURCE_DIR}/handbook/*")
foreach(folder ${ppuc_config_handbook_languages})
    if(NOT IS_DIRECTORY "${folder}")
        continue()
    endif()
    get_filename_component(language "${folder}" NAME)
    file(GLOB chapters CONFIGURE_DEPENDS "${folder}/*.md")
    foreach(chapter ${chapters})
        get_filename_component(name "${chapter}" NAME)
        set_source_files_properties("${chapter}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
    endforeach()
    qt_add_resources(ppuc_config_widgets "handbook_${language}"
        PREFIX "/handbook/${language}"
        FILES ${chapters}
    )
endforeach()

add_executable(ppuc-config-tool main.cpp)
target_link_libraries(ppuc-config-tool PRIVATE ppuc_config_widgets)
ppuc_config_enable_warnings(ppuc-config-tool)

# Photos of the board types, beside a board's type in its form (BoardPicture).
qt_add_resources(ppuc_config_widgets "board_pictures"
    PREFIX "/"
    FILES
        boards/IO_16_8_1.jpg
        boards/IO_16x8_matrix.jpg
        boards/Opto_16.jpg
        boards/Out_8x10.jpg
)

# The application icon: in the window (:/icons, main.cpp), in the .exe on Windows, in the bundle
# on macOS. Made from packaging/icon/configtool-1024.png, the PPUC logo (ppuc-logo.png) as a
# rounded square.
qt_add_resources(ppuc-config-tool "app_icons"
    PREFIX "/"
    FILES
        icons/configtool-64.png
        icons/configtool-256.png
        icons/configtool-512.png
)
if(WIN32)
    target_sources(ppuc-config-tool PRIVATE "${PROJECT_SOURCE_DIR}/packaging/windows/ConfigTool.rc")
endif()

# The target keeps its name; the file is called PPUC-Config-Tool. On macOS it is an app bundle
# in every build, "PPUC Config Tool.app", as ColorizingDMD's: the Dock and the menu bar name the
# app after the bundle.
set_target_properties(ppuc-config-tool PROPERTIES OUTPUT_NAME PPUC-Config-Tool)
if(APPLE)
    set_target_properties(ppuc-config-tool PROPERTIES
        OUTPUT_NAME "PPUC Config Tool"
        MACOSX_BUNDLE ON
        MACOSX_BUNDLE_INFO_PLIST "${PROJECT_SOURCE_DIR}/packaging/macos/Info.plist.in"
        MACOSX_BUNDLE_BUNDLE_NAME "PPUC Config Tool"
        MACOSX_BUNDLE_GUI_IDENTIFIER org.ppuc.configtool
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_ICON_FILE ConfigTool.icns)
    set(ppuc_config_icns "${PROJECT_SOURCE_DIR}/packaging/macos/ConfigTool.icns")
    set_source_files_properties("${ppuc_config_icns}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    target_sources(ppuc-config-tool PRIVATE "${ppuc_config_icns}")
endif()

if(PPUC_CONFIG_PACKAGE)
    # No console window on Windows; Qt6::Core links its WinMain entry point for it.
    set_target_properties(ppuc-config-tool PROPERTIES WIN32_EXECUTABLE ON)
endif()
