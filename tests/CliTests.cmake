# ppuc-config's commands that change a project: new-variant, add-rule, agents. Run by ctest as
# cmake -DPPUC_CONFIG=<ppuc-config> -DFIXTURE=<game folder> -DWORK=<folder> -P CliTests.cmake.
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/.git")

function(run expect_regex)
    execute_process(COMMAND "${PPUC_CONFIG}" ${ARGN} --author tests
                    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "ppuc-config ${ARGN} failed (${code}):\n${out}${err}")
    endif()
    if(NOT out MATCHES "${expect_regex}")
        message(FATAL_ERROR "ppuc-config ${ARGN}: no \"${expect_regex}\" in:\n${out}")
    endif()
    set(last_output "${out}" PARENT_SCOPE)
endfunction()

run("wrote" import "${FIXTURE}" "${WORK}/Game")
run("variant [0-9a-f-]+: Test Lua" new-variant "${WORK}/Game" --title "Test Lua" --rom test_l1)
run("rule ([0-9a-f-]+): .*\\.lua \\(0[0-9]+-mode-test\\.lua in the game folder\\)"
    add-rule "${WORK}/Game" --variant "Test Lua" --title "mode test")
string(REGEX MATCH "rule ([0-9a-f-]+):" _ "${last_output}")
set(rule "${CMAKE_MATCH_1}")
file(READ "${WORK}/Game/project/rules/${rule}.json" rule_json)
if(NOT rule_json MATCHES "\"role\": \"game\"" OR NOT rule_json MATCHES "\"title\": \"mode test\"")
    message(FATAL_ERROR "the rule is no game rule of the variant:\n${rule_json}")
endif()
if(NOT EXISTS "${WORK}/Game/project/rules/${rule}.lua")
    message(FATAL_ERROR "the rule has no Lua file")
endif()
run("Test Lua \\(" info "${WORK}/Game")
# A kit add-on: added to the project and named in the variant, listed, kept in the project.
file(WRITE "${WORK}/addon/addon.yaml" "name: test\nversion: 1.0.0\nrequires: {kit: 1}\n")
file(WRITE "${WORK}/addon/0200-test.lua" "kit.test = {}\n")
run("added test 1\\.0\\.0" addon "${WORK}/Game" "${WORK}/addon" --variant "Test Lua")
run("test 1\\.0\\.0" addon "${WORK}/Game")
if(NOT EXISTS "${WORK}/Game/project/media/addons/test/0200-test.lua")
    message(FATAL_ERROR "the add-on is not in the project")
endif()
# No rule made with Blockly: nothing differs (the command needs Qt Qml, built with the app).
run("" blockly "${WORK}/Game")
run("wrote AGENTS\\.md" agents "${WORK}/Game")
file(READ "${WORK}/AGENTS.md" agents)
if(NOT agents MATCHES "ppuc-config check Game")
    message(FATAL_ERROR "AGENTS.md does not name the project folder:\n${agents}")
endif()
foreach(skill add-mode fill-gaps-from-sources reverse-engineer-rom)
    if(NOT EXISTS "${WORK}/.claude/skills/${skill}/SKILL.md")
        message(FATAL_ERROR "no skill ${skill}")
    endif()
endforeach()
run("kept AGENTS\\.md" agents "${WORK}/Game" --update)
# A PUP pack planned for a machine with a backglass only (no ffmpeg needed for --dry-run).
file(WRITE "${WORK}/pup/screens.pup"
     "ScreenNum,ScreenDes,PlayList,PlayFile,Loopit,Active,Priority,CustomPos\n"
     "0,Topper,top,,0,Show,100,\n2,Backglass,bg,,0,Show,100,\n")
file(WRITE "${WORK}/pup/playlists.pup"
     "ScreenNum,Folder,Des,AlphaSort,RestSeconds,Volume,Priority\n0,top,,0,0,100,1\n"
     "2,bg,,0,0,100,1\n")
file(WRITE "${WORK}/pup/bg/a.mp4" "video")
file(WRITE "${WORK}/pup/top/t.mp4" "video")
run("convert  bg/a\\.mp4 at 1280x720.*leave out top/t\\.mp4"
    pup-convert "${WORK}/pup" "${WORK}/pup-converted" --backglass 1280x720 --dry-run)
if(NOT last_output MATCHES "screen 0 switched off")
    message(FATAL_ERROR "the topper is not switched off:\n${last_output}")
endif()
file(REMOVE_RECURSE "${WORK}")
