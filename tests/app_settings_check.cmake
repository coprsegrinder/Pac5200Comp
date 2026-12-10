# The program and its settings file (Step 61): started with a file it takes what the file says, the command line wins,
# a change made in the menu is written, a bad file changes nothing, and a folder that cannot be written is said.
# Run as: cmake -DEXE=<pacman5200> -DROM=<Pac-Man.a52> -DDIR=<scratch folder> -P app_settings_check.cmake
file(REMOVE_RECURSE ${DIR})
file(MAKE_DIRECTORY ${DIR})
set(INI ${DIR}/save/settings.ini)

# The output goes straight into a file (no pipe between the program and the test), and the picture the program saves as its
# last act shows whether it reached its end: once a run exited with 0 and the test had none of its output (K-011).
function(run_app out_var)
    file(REMOVE ${DIR}/out.txt ${DIR}/end.bmp)
    execute_process(COMMAND ${EXE} ${ROM} --headless --mute --frames 30 --settings ${INI} --screenshot ${DIR}/end.bmp ${ARGN}
                    OUTPUT_FILE ${DIR}/out.txt ERROR_VARIABLE err RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "program failed (${rc}): ${err}")
    endif()
    file(READ ${DIR}/out.txt out)
    if(out STREQUAL "") # every call here prints the menu's state
        if(EXISTS ${DIR}/end.bmp)
            set(end "reached its end")
        else()
            set(end "did not reach its end")
        endif()
        message(FATAL_ERROR "the program printed nothing; it ${end} (exit ${rc}): ${err}")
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

# 4. a change in the menu is written: Escape, Graphics Options, Enter on the display mode (the third row; fullscreen -> windowed)
run_app(o --push ESC,DOWN,DOWN,ENTER,DOWN,DOWN,ENTER)
expect("${o}" "display windowed, fps native" "menu change")
file(READ ${INI} written)
expect("${written}" "display_mode=windowed" "display change saved")
expect("${written}" "fps=native" "the other setting kept")

# 5. the FPS item (the first row)
run_app(o --push ESC,DOWN,DOWN,ENTER,ENTER)
expect("${o}" "fps unlocked" "fps change")
file(READ ${INI} written)
expect("${written}" "fps=unlocked" "fps change saved")

# 5b. the frame counter item (the second row) is written
run_app(o --push ESC,DOWN,DOWN,ENTER,DOWN,ENTER)
file(READ ${INI} written)
expect("${written}" "frame_counter=on" "frame counter saved")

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
run_app(o --no-settings --push ESC,DOWN,DOWN,ENTER,ENTER)
file(READ ${INI} untouched)
expect("${untouched}" "display_mode=fullscreen" "no-settings leaves the file alone")
message(STATUS "app settings: all checks passed")

# 9. the Sound page: the file's volume and mute are read; a change in the page is written (Escape, Down, Down, Enter =
#    the Sound page; Left lowers the volume by a tenth; Down, Enter = mute)
file(WRITE ${INI} "volume=60\nmute=off\n")
run_app(o --push ESC,ESC)
expect("${o}" "volume 60 %, mute off" "volume read")
run_app(o --push ESC,DOWN,DOWN,DOWN,ENTER,LEFT,LEFT,DOWN,ENTER)
expect("${o}" "volume 40 %, mute on" "sound page")
file(READ ${INI} written)
expect("${written}" "volume=40" "volume saved")
expect("${written}" "mute=on" "mute saved")
expect("${written}" "fps=unlocked" "the other settings are kept")
message(STATUS "app sound settings: all checks passed")

# 10. the volume reaches the speaker: the same game with the volume at 100 % and at 50 % (a quarter of the amplitude:
#     the audio taper), and muted (silence); the program's own sound device is the "dummy" one of a headless run
function(peak_for out_var volume mute)
    file(WRITE ${INI} "volume=${volume}\nmute=${mute}\n")
    execute_process(COMMAND ${EXE} ${ROM} --headless --start-at 60 --frames 500 --stats --settings ${INI}
                    OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "program failed (${rc}): ${err}")
    endif()
    string(REGEX MATCH "sound peak ([0-9]+)" _ "${out}")
    set(${out_var} ${CMAKE_MATCH_1} PARENT_SCOPE)
endfunction()
peak_for(full 100 off)
peak_for(half 50 off)
peak_for(muted 100 on)
if(full LESS 1000)
    message(FATAL_ERROR "the game made no sound to measure (peak ${full})")
endif()
math(EXPR quarter "${full} / 4")
math(EXPR low "${quarter} - ${full} / 50")
math(EXPR high "${quarter} + ${full} / 50")
if(half LESS ${low} OR half GREATER ${high})
    message(FATAL_ERROR "50 % should be a quarter of ${full} (${quarter}), the peak was ${half}")
endif()
if(NOT muted EQUAL 0)
    # the first frame of the ramp may carry a little: it must be small
    math(EXPR small "${full} / 20")
    if(muted GREATER ${small})
        message(FATAL_ERROR "muted but the peak was ${muted}")
    endif()
endif()
message(STATUS "app sound volume: peak ${full} at 100 %, ${half} at 50 %, ${muted} muted")

# 11. the output filter: read from the file, changed on the Sound page (Escape, Down, Down, Enter = the page; Down,
#     Down = the Output Filter; Right = the next one: soft -> warm), written with the other settings kept
file(WRITE ${INI} "output_filter=off\nvolume=100\n")
run_app(o --push ESC,ESC)
expect("${o}" "filter off" "filter read")
file(WRITE ${INI} "volume=100\n")
run_app(o --push ESC,ESC)
expect("${o}" "filter soft" "the default filter is soft")
run_app(o --push ESC,DOWN,DOWN,DOWN,ENTER,DOWN,DOWN,RIGHT)
expect("${o}" "filter warm" "filter changed")
file(READ ${INI} written)
expect("${written}" "output_filter=warm" "filter saved")
expect("${written}" "volume=100" "the other settings are kept")

# 12. the filters reach the speaker: the largest sample of the same game is of the same size with the filter off and soft
#     (a clean conversion of the same sound: within 15 %), and warm is quieter (it cuts the top and the bottom)
function(peak_with out_var filter)
    file(WRITE ${INI} "output_filter=${filter}\n")
    execute_process(COMMAND ${EXE} ${ROM} --headless --start-at 60 --frames 500 --stats --settings ${INI}
                    OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "program failed (${rc}): ${err}")
    endif()
    string(REGEX MATCH "sound peak ([0-9]+)" _ "${out}")
    set(${out_var} ${CMAKE_MATCH_1} PARENT_SCOPE)
endfunction()
peak_with(p_off off)
peak_with(p_soft soft)
peak_with(p_warm warm)
math(EXPR near_low "${p_off} * 85 / 100")
math(EXPR near_high "${p_off} * 115 / 100")
if(p_soft LESS ${near_low} OR p_soft GREATER ${near_high})
    message(FATAL_ERROR "soft should be about as loud as off (${p_off}), the peak was ${p_soft}")
endif()
if(NOT p_warm LESS ${p_off})
    message(FATAL_ERROR "warm should be quieter than off (${p_off}), the peak was ${p_warm}")
endif()
message(STATUS "app output filter: peak ${p_off} off, ${p_soft} soft, ${p_warm} warm")

# 13. the vibration (Step 66): changed on the Controls page with a pad that can rumble (Escape, Down x3, Enter = the page;
#     Down = Vibration; Enter = the on -> off), written, and read again
file(WRITE ${INI} "volume=100\n")
run_app(o --push VPAD_PLUG:xbox,WAIT,ESC,DOWN,DOWN,DOWN,DOWN,ENTER,DOWN,DOWN,ENTER)
file(READ ${INI} written)
expect("${written}" "vibration=off" "vibration saved")
expect("${written}" "volume=100" "the other settings are kept")
file(WRITE ${INI} "vibration=light\n")
run_app(o --push VPAD_PLUG:xbox,WAIT,ESC,DOWN,DOWN,DOWN,DOWN,ENTER,DOWN,DOWN,ENTER)
file(READ ${INI} written)
expect("${written}" "vibration=heavy" "vibration read: light, then the next")
message(STATUS "app vibration: all checks passed")

# 14. the light bar (Step 67): changed on the Controls page with a PlayStation pad (Down, Down = Light Bar; Enter = the
#     on -> off), the light goes out at once, written, and read again
file(WRITE ${INI} "volume=100\n")
run_app(o --push VPAD_PLUG:dualsense,WAIT,ESC,DOWN,DOWN,DOWN,DOWN,ENTER,DOWN,DOWN,DOWN,ENTER,WAIT)
expect("${o}" "light pad 1: 70 55 0.*light pad 1: 0 0 0" "the light follows the setting")
file(READ ${INI} written)
expect("${written}" "light_bar=off" "light bar saved")
expect("${written}" "vibration=heavy" "the vibration is not touched")
run_app(o --push VPAD_PLUG:dualsense,WAIT,ESC)
if(NOT o MATCHES "light pad 1: 0 0 0" OR o MATCHES "light pad 1: 255")
    message(FATAL_ERROR "a saved Off keeps the light dark: ${o}")
endif()
message(STATUS "app light bar: all checks passed")

# pause when the window is left: a saved "off" is read even when it is the only line (Graphics Options, item 6 toggles it back)
file(WRITE ${INI} "pause_on_focus_loss=off\n")
run_app(o --push ESC,DOWN,DOWN,ENTER,DOWN,DOWN,DOWN,DOWN,DOWN,DOWN,ENTER)
file(READ ${INI} written)
expect("${written}" "pause_on_focus_loss=on" "a saved off is read, then toggled")

# the window's place: restored, then written back as it was; a place off every screen is replaced
file(WRITE ${INI} "display_mode=windowed\nwindow_x=60\nwindow_y=50\nwindow_w=640\nwindow_h=480\n")
run_app(o --push ESC,ESC)
file(READ ${INI} written)
expect("${written}" "window_x=60\nwindow_y=50\nwindow_w=640\nwindow_h=480" "the window place is restored and kept")
file(WRITE ${INI} "display_mode=windowed\nwindow_x=9000\nwindow_y=9000\nwindow_w=640\nwindow_h=480\n")
run_app(o --push ESC,ESC)
file(READ ${INI} written)
if(written MATCHES "window_x=9000")
    message(FATAL_ERROR "a place off every screen was used: ${written}")
endif()
