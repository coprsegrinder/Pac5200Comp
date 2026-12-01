# The program and its settings file (Step 61): started with a file it takes what the file says, the command line wins,
# a change made in the menu is written, a bad file changes nothing, and a folder that cannot be written is said.
# Run as: cmake -DEXE=<pacman5200> -DROM=<Pac-Man.a52> -DDIR=<scratch folder> -P app_settings_check.cmake
file(REMOVE_RECURSE ${DIR})
file(MAKE_DIRECTORY ${DIR})
set(INI ${DIR}/save/settings.ini)

function(run_app out_var)
    execute_process(COMMAND ${EXE} ${ROM} --headless --mute --frames 30 --settings ${INI} ${ARGN}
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

# 1. no file: the defaults (a headless run has no window, so its menu starts as a window; the FPS default is unlocked)
run_app(o --push ESC,ESC)
expect("${o}" "fps unlocked" "defaults")

# 2. a file: what it says (fullscreen, native)
file(MAKE_DIRECTORY ${DIR}/save)
file(WRITE ${INI} "display_mode=fullscreen\nfps=native\n")
run_app(o --push ESC,ESC)
expect("${o}" "display borderless fullscreen, fps native" "file read")

# 3. the command line wins over the file
run_app(o --push ESC,ESC --windowed --unlocked)
expect("${o}" "display windowed, fps unlocked" "command line")
file(READ ${INI} kept)
expect("${kept}" "display_mode=fullscreen" "the command line does not rewrite the file")

# 4. a change in the menu is written: Escape, Graphics Options, Enter on the display mode (fullscreen -> windowed)
run_app(o --push ESC,DOWN,ENTER,ENTER)
expect("${o}" "display windowed, fps native" "menu change")
file(READ ${INI} written)
expect("${written}" "display_mode=windowed" "display change saved")
expect("${written}" "fps=native" "the other setting kept")

# 5. the FPS item
run_app(o --push ESC,DOWN,ENTER,DOWN,ENTER)
expect("${o}" "fps unlocked" "fps change")
file(READ ${INI} written)
expect("${written}" "fps=unlocked" "fps change saved")

# 6. a damaged file changes nothing and the program starts
file(WRITE ${INI} "\xff\xfe junk\n=\nfps=sideways\n")
run_app(o --push ESC,ESC)
expect("${o}" "fps unlocked" "damaged file")

# 7. a folder that cannot be written: the player is told, the game runs
file(WRITE ${DIR}/blocker "a file where a folder should be")
execute_process(COMMAND ${EXE} ${ROM} --headless --mute --frames 30 --settings ${DIR}/blocker/save/settings.ini --push ESC,ESC
                OUTPUT_VARIABLE o ERROR_VARIABLE e RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "a folder that cannot be written stopped the game: ${e}")
endif()
expect("${o}" "settings cannot be saved" "the notice")

# 8. --no-settings: nothing is read or written
file(WRITE ${INI} "display_mode=fullscreen\nfps=native\n")
run_app(o --no-settings --push ESC,DOWN,ENTER,ENTER)
file(READ ${INI} untouched)
expect("${untouched}" "display_mode=fullscreen" "no-settings leaves the file alone")
message(STATUS "app settings: all checks passed")
