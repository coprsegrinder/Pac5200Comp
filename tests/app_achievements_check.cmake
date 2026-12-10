# The program and its achievements file (Step 69): what is earned is written, read by the next run, a file that is not
# sealed is put aside, a file that cannot be written is said, and the page of the menu is given what the file holds
# (Step 70); and what is earned is announced (Step 71).
# Run as: cmake -DEXE=<pacman5200> -DROM=<Pac-Man.a52> -DDIR=<scratch folder> -P app_achievements_check.cmake
file(REMOVE_RECURSE ${DIR})
file(MAKE_DIRECTORY ${DIR})
set(PMA ${DIR}/save/achievements.pma)
set(BAD ${DIR}/save/achievements.bad)

# a game of 900 frames with START at 440: left alone it eats a few dots
function(run_app out_var file)
    execute_process(COMMAND ${EXE} ${ROM} --headless --mute --stats --start-at 440 --frames 900 --achievements ${file} ${ARGN}
                    OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "program failed (${rc}): ${err}")
    endif()
    set(${out_var} "${out}" PARENT_SCOPE)
endfunction()

function(expect text pattern what)
    if(NOT text MATCHES "${pattern}")
        message(FATAL_ERROR "${what}: expected /${pattern}/ in: ${text}")
    endif()
endfunction()

# 1. no file: First Bite is earned and the file is made. It is announced: the notice, the chime, and on a (virtual)
# DualSense the gold of the light bar and a pulse. This run has a sound device, SDL's own "dummy" one, which plays
# nothing: nothing is heard (the run takes as long as the game does).
set(ENV{SDL_AUDIODRIVER} dummy)
execute_process(COMMAND ${EXE} ${ROM} --headless --stats --start-at 440 --frames 900 --achievements ${PMA}
                        --push VPAD_PLUG:dualsense OUTPUT_VARIABLE o ERROR_VARIABLE err RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "program failed (${rc}): ${err}")
endif()
expect("${o}" "achievement: FIRST BITE" "earned")
expect("${o}" "notice: FIRST BITE" "the notice")
expect("${o}" "chime played" "the chime")
expect("${o}" "light pad 1: 255 170 0" "gold")
expect("${o}" "light pad 1: 255 230 120" "the lighter gold")
expect("${o}" "rumble pad 1: 28270 43690" "the pulse")
if(NOT EXISTS ${PMA})
    message(FATAL_ERROR "no file was written")
endif()
file(SIZE ${PMA} size)
if(NOT size EQUAL 200)
    message(FATAL_ERROR "the file has ${size} bytes")
endif()

# 2. the next run reads it: not earned a second time, and the dots go on counting
run_app(o ${PMA})
expect("${o}" "achievements read: 1 earned, ([1-9][0-9]*) dots" "read")
string(REGEX MATCH "achievements read: 1 earned, ([0-9]+) dots" _ "${o}")
set(first ${CMAKE_MATCH_1})
if(o MATCHES "achievement: FIRST BITE")
    message(FATAL_ERROR "earned twice: ${o}")
endif()
run_app(o ${PMA})
string(REGEX MATCH "achievements read: 1 earned, ([0-9]+) dots" _ "${o}")
math(EXPR twice "${first} * 2")
if(NOT CMAKE_MATCH_1 EQUAL twice)
    message(FATAL_ERROR "the dots after two games should be ${twice}: ${o}")
endif()
# the menu's Achievements page shows what was read (no game is started: nothing is added to it)
math(EXPR thrice "${first} * 3")
execute_process(COMMAND ${EXE} ${ROM} --headless --mute --frames 30 --achievements ${PMA}
                        --push ESC,DOWN,DOWN,DOWN,DOWN,DOWN,ENTER OUTPUT_VARIABLE o)
expect("${o}" "achievements page: 1 earned, ${thrice} dots" "the page")

# 3. a file that is not sealed is put aside as it is, and the achievements start again
file(WRITE ${PMA} "PMAC edited by hand")
run_app(o ${PMA})
expect("${o}" "achievements file put aside" "put aside")
expect("${o}" "achievement: FIRST BITE" "starting again")
file(READ ${BAD} kept)
if(NOT kept STREQUAL "PMAC edited by hand")
    message(FATAL_ERROR "the file put aside was changed: ${kept}")
endif()

# 4. a folder that cannot be written: the player is told, the game runs
file(WRITE ${DIR}/blocker "a file where a folder should be")
run_app(o ${DIR}/blocker/save/achievements.pma)
expect("${o}" "achievements cannot be saved" "the notice")

# 5. --no-settings: nothing is read or written
file(REMOVE_RECURSE ${DIR}/save)
run_app(o ${PMA} --no-settings)
if(EXISTS ${PMA})
    message(FATAL_ERROR "--no-settings wrote the file")
endif()
message(STATUS "app achievements file: all checks passed")
