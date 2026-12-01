add_executable(ppuc_config_tests
    main.cpp
    GameFolderImportTests.cpp
    ProjectFileTests.cpp
    StackGameTests.cpp
    ValueTests.cpp
)
target_link_libraries(ppuc_config_tests PRIVATE ppuc_config_core)
target_compile_definitions(ppuc_config_tests PRIVATE
    PPUC_CONFIG_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    # The PPUC workspace this repository is checked out in, for StackGameTests.cpp.
    PPUC_CONFIG_STACK_DIR="${PROJECT_SOURCE_DIR}/..")
ppuc_config_enable_warnings(ppuc_config_tests)
add_test(NAME ppuc_config_tests COMMAND ppuc_config_tests)

if(TARGET ppuc_config_widgets)
    # sameDocument() and the fixtures from main.cpp's support are not needed here; the widget
    # tests have a main of their own.
    add_executable(ppuc_config_widget_tests WidgetTests.cpp)
    target_link_libraries(ppuc_config_widget_tests PRIVATE ppuc_config_widgets)
    target_compile_definitions(ppuc_config_widget_tests PRIVATE
        PPUC_CONFIG_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
    ppuc_config_enable_warnings(ppuc_config_widget_tests)
    add_test(NAME ppuc_config_widget_tests COMMAND ppuc_config_widget_tests)
endif()

# libppuc's validator on what the tool generates (tools/libppuc-check).
if(TARGET libppuc-check)
    add_test(NAME libppuc_accepts_minimal_game
        COMMAND ppuc-config check "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/minimal-game"
            --libppuc-check $<TARGET_FILE:libppuc-check>)
    foreach(game emdemo tmwrp)
        set(folder "${PROJECT_SOURCE_DIR}/../ppuc_games/${game}")
        if(EXISTS "${folder}/io-boards.yaml")
            add_test(NAME libppuc_accepts_${game}
                COMMAND ppuc-config check "${folder}" --libppuc-check $<TARGET_FILE:libppuc-check>)
        endif()
    endforeach()
endif()

# A test that waits for something (a dialog nobody closes) fails instead of hanging.
get_property(ppuc_config_tests_all DIRECTORY PROPERTY TESTS)
set_tests_properties(${ppuc_config_tests_all} PROPERTIES TIMEOUT 120)
