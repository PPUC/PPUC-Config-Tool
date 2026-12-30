add_executable(ppuc_config_tests
    main.cpp
    ArchiveTests.cpp
    BoardHardwareTests.cpp
    CpuLedTests.cpp
    BusTests.cpp
    ContentImportTests.cpp
    EditTests.cpp
    GameFolderImportTests.cpp
    KitAddonsTests.cpp
    LampTests.cpp
    LuaTests.cpp
    LspTests.cpp
    PackEditTests.cpp
    PlatformTests.cpp
    PupConvertTests.cpp
    ProjectFileTests.cpp
    StackGameTests.cpp
    TableFolderTests.cpp
    RulesPreviewTests.cpp
    SimulatorTests.cpp
    TableImportTests.cpp
    TextTests.cpp
    ValueTests.cpp
    VariantTests.cpp
    VpxPluginTests.cpp
    WiringTests.cpp
    WizardTests.cpp
)
target_link_libraries(ppuc_config_tests PRIVATE ppuc_config_core)
target_compile_definitions(ppuc_config_tests PRIVATE
    PPUC_CONFIG_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    # The PPUC workspace this repository is checked out in, for StackGameTests.cpp.
    PPUC_CONFIG_STACK_DIR="${PROJECT_SOURCE_DIR}/.."
    # The sources and translations/, for TextTests.cpp.
    PPUC_CONFIG_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
ppuc_config_enable_warnings(ppuc_config_tests)
add_test(NAME ppuc_config_tests COMMAND ppuc_config_tests)

# Flash's archive export from config-tool (content and, beside it, what the exporter wrote from
# it), unpacked once at configure time for ContentImportTests.cpp.
set(ppuc_config_flash_archive
    "${PROJECT_SOURCE_DIR}/../ppuc_games/flash/Flash_877888bc-06a9-428a-91ab-6d821e104107.tar.gz")
if(EXISTS "${ppuc_config_flash_archive}")
    set(ppuc_config_flash_dir "${CMAKE_CURRENT_BINARY_DIR}/flash-archive")
    if(NOT EXISTS "${ppuc_config_flash_dir}/content/ppuc/game.yml")
        file(ARCHIVE_EXTRACT INPUT "${ppuc_config_flash_archive}"
            DESTINATION "${ppuc_config_flash_dir}")
    endif()
    target_compile_definitions(ppuc_config_tests PRIVATE
        PPUC_CONFIG_FLASH_ARCHIVE_DIR="${ppuc_config_flash_dir}")
endif()
# config-tool's game folder download, "PPUC_Game_Folder_<game>_<uuid>/ppuc/...", made from the
# minimal game in each tar format a download may come in.
set(ppuc_config_download_dir "${CMAKE_CURRENT_BINARY_DIR}/downloads")
set(ppuc_config_download_root "${ppuc_config_download_dir}/staging/PPUC_Game_Folder_Minimal_0000")
file(REMOVE_RECURSE "${ppuc_config_download_dir}/staging")
file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/minimal-game/"
    DESTINATION "${ppuc_config_download_root}/ppuc")
foreach(format paxr gnutar pax)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E tar czf "${ppuc_config_download_dir}/minimal-${format}.tar.gz"
            --format=${format} PPUC_Game_Folder_Minimal_0000
        WORKING_DIRECTORY "${ppuc_config_download_dir}/staging"
        RESULT_VARIABLE ppuc_config_tar_result)
    if(NOT ppuc_config_tar_result EQUAL 0)
        message(FATAL_ERROR "cannot make the ${format} test download")
    endif()
endforeach()
target_compile_definitions(ppuc_config_tests PRIVATE
    PPUC_CONFIG_DOWNLOADS_DIR="${ppuc_config_download_dir}")
if(EXISTS "${ppuc_config_flash_archive}")
    target_compile_definitions(ppuc_config_tests PRIVATE
        PPUC_CONFIG_FLASH_ARCHIVE="${ppuc_config_flash_archive}")
endif()

if(TARGET libppuc-check)
    target_compile_definitions(ppuc_config_tests PRIVATE
        PPUC_CONFIG_LIBPPUC_CHECK="$<TARGET_FILE:libppuc-check>")
    add_dependencies(ppuc_config_tests libppuc-check)
endif()

if(TARGET ppuc_config_widgets)
    # sameDocument() and the fixtures from main.cpp's support are not needed here; the widget
    # tests have a main of their own.
    # A stand-in for lua-language-server (FakeLuaServer.cpp).
    add_executable(fake_lua_language_server FakeLuaServer.cpp)
    add_executable(ppuc_config_widget_tests WidgetTests.cpp)
    target_link_libraries(ppuc_config_widget_tests PRIVATE ppuc_config_widgets)
    add_dependencies(ppuc_config_widget_tests fake_lua_language_server)
    target_compile_definitions(ppuc_config_widget_tests PRIVATE
        PPUC_CONFIG_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        PPUC_CONFIG_DOWNLOADS_DIR="${ppuc_config_download_dir}"
        PPUC_CONFIG_FAKE_LUA_SERVER="$<TARGET_FILE:fake_lua_language_server>")
    ppuc_config_enable_warnings(ppuc_config_widget_tests)
    add_test(NAME ppuc_config_widget_tests COMMAND ppuc_config_widget_tests)

    # The Boards window on io-boards' board simulator through ppuc's ppuc-bus
    # (BoardsWidgetTests.cpp); skipped without them (PPUC_CONFIG_BUS, PPUC_IO_SIM).
    add_executable(ppuc_config_boards_tests BoardsWidgetTests.cpp)
    target_link_libraries(ppuc_config_boards_tests PRIVATE ppuc_config_widgets)
    target_compile_definitions(ppuc_config_boards_tests PRIVATE
        PPUC_CONFIG_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        PPUC_CONFIG_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    ppuc_config_enable_warnings(ppuc_config_boards_tests)
    add_test(NAME ppuc_config_boards_tests COMMAND ppuc_config_boards_tests)
endif()

# libppuc's validator on what the tool generates (tools/libppuc-check).
if(TARGET libppuc-check)
    add_test(NAME libppuc_accepts_minimal_game
        COMMAND ppuc-config check "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/minimal-game"
            --libppuc-check $<TARGET_FILE:libppuc-check>)
    add_test(NAME libppuc_accepts_hello_world
        COMMAND ppuc-config check "${PROJECT_SOURCE_DIR}/examples/hello-world"
            --libppuc-check $<TARGET_FILE:libppuc-check>)
    foreach(game emdemo tmwrp)
        set(folder "${PROJECT_SOURCE_DIR}/../ppuc_games/${game}")
        if(EXISTS "${folder}/io-boards.yaml")
            add_test(NAME libppuc_accepts_${game}
                COMMAND ppuc-config check "${folder}" --libppuc-check $<TARGET_FILE:libppuc-check>)
        endif()
    endforeach()
endif()

# ppuc-config's commands that change a project.
add_test(NAME ppuc_config_cli
    COMMAND ${CMAKE_COMMAND} -DPPUC_CONFIG=$<TARGET_FILE:ppuc-config>
        "-DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/minimal-game"
        "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/cli-work"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/CliTests.cmake")

# A test that waits for something (a dialog nobody closes) fails instead of hanging.
get_property(ppuc_config_tests_all DIRECTORY PROPERTY TESTS)
set_tests_properties(${ppuc_config_tests_all} PROPERTIES TIMEOUT 120)
