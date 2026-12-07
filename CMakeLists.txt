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
    # WS2812FX, the LED effects io-boards runs, for the LED effect preview (libs/WS2812FX).
    add_subdirectory(libs/WS2812FX)
    # Multimedia: the library's preview plays videos and sounds in place.
    find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Multimedia MultimediaWidgets Qml Network)
    # Blockly's Lua generator in Qt's JavaScript engine (blockly/), for the window and
    # ppuc-config: a rule made with config-tool's Blockly gets its Lua from its blocks.
    add_subdirectory(blockly)
    target_link_libraries(ppuc-config PRIVATE ppuc_config_blockly)
    target_compile_definitions(ppuc-config PRIVATE PPUC_CONFIG_BLOCKLY)
    # Qt PDF, where it is installed: the library's preview shows a PDF (a scanned manual)
    # zoomable in place. Without it, a PDF is opened in the system's viewer.
    # Homebrew's qt formula links the frameworks but not their include folders: point
    # Qt6PdfWidgets_DIR at qtwebengine's (lib/cmake/Qt6PdfWidgets) there. A package whose
    # include folders are missing is left out rather than failing the build.
    find_package(Qt6 6.4 QUIET COMPONENTS PdfWidgets)
    if(TARGET Qt6::PdfWidgets)
        foreach(pdfTarget Qt6::Pdf Qt6::PdfWidgets)
            get_target_property(pdfIncludes ${pdfTarget} INTERFACE_INCLUDE_DIRECTORIES)
            foreach(pdfInclude IN LISTS pdfIncludes)
                if(NOT pdfInclude MATCHES "\\$<" AND NOT EXISTS "${pdfInclude}")
                    set(PPUC_CONFIG_PDF_BROKEN "${pdfInclude}")
                endif()
            endforeach()
        endforeach()
    endif()
    # CI builds the packages with it: there a missing Qt PDF is an error, not a smaller app.
    option(PPUC_CONFIG_REQUIRE_PDF "Fail when Qt PDF is not found" OFF)
    if(PPUC_CONFIG_REQUIRE_PDF AND (NOT TARGET Qt6::PdfWidgets OR PPUC_CONFIG_PDF_BROKEN))
        message(FATAL_ERROR "Qt PDF (PdfWidgets) is required (PPUC_CONFIG_REQUIRE_PDF) but "
                            "not usable: ${PPUC_CONFIG_PDF_BROKEN}")
    endif()
    if(TARGET Qt6::PdfWidgets AND NOT PPUC_CONFIG_PDF_BROKEN)
        set(PPUC_CONFIG_WITH_PDF ON)
        message(STATUS "Qt PDF: PDFs are previewed in place")
    elseif(PPUC_CONFIG_PDF_BROKEN)
        message(STATUS "Qt PDF left out: ${PPUC_CONFIG_PDF_BROKEN} is missing")
    else()
        message(STATUS "Qt PDF not found: PDFs are opened in the system's viewer")
    endif()
    # Qt WebView, for editing a Blockly rule's blocks in the window (app/BlocklyEditor.h). Only
    # where its backend is the system's own web view (macOS: WebKit); elsewhere it would bring
    # Qt WebEngine (Chromium), so there the blocks are edited in the system's web browser.
    if(APPLE)
        set(PPUC_CONFIG_WEBVIEW_DEFAULT ON)
    else()
        set(PPUC_CONFIG_WEBVIEW_DEFAULT OFF)
    endif()
    option(PPUC_CONFIG_WEBVIEW "Edit Blockly rules in the window with Qt WebView"
           ${PPUC_CONFIG_WEBVIEW_DEFAULT})
    if(PPUC_CONFIG_WEBVIEW)
        find_package(Qt6 6.4 QUIET COMPONENTS WebView)
        if(TARGET Qt6::WebView)
            set(PPUC_CONFIG_WITH_WEBVIEW ON)
            message(STATUS "Qt WebView: Blockly rules are edited in the window")
        else()
            message(STATUS "Qt WebView not found: Blockly rules are edited in a web browser")
        endif()
    endif()
    # The macOS package is built with it (.github/workflows/config-tool.yml).
    option(PPUC_CONFIG_REQUIRE_WEBVIEW "Fail when Qt WebView is not found" OFF)
    if(PPUC_CONFIG_REQUIRE_WEBVIEW AND NOT PPUC_CONFIG_WITH_WEBVIEW)
        message(FATAL_ERROR "Qt WebView is required (PPUC_CONFIG_REQUIRE_WEBVIEW) but not found")
    endif()
    add_subdirectory(app)
endif()

if(PPUC_CONFIG_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
