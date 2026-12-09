# Saved settings (Step 61)

**Asked for:** Modernization plan, Step 61 (after the reference's `docs/73`). Every setting changed in the menu is remembered; everything is written in the program's own folder (portable: nothing in the registry or AppData).

## What is kept, and where
`save/settings.ini` in the folder of `pacman5200.exe` (found with `SDL_GetBasePath`). A text file; deleting it gives the defaults.

```
version=1
display_mode=fullscreen | windowed
fps=unlocked | native
volume=0 .. 100          (tens; Step 62)
mute=on | off
output_filter=off | soft | warm   (Step 63; the default is soft)
crt_shader=off | aperture | zfast | guest   (Step 75; the default is off)
vibration=off | light | heavy     (Step 66; the default is heavy)
light_bar=off | on     (Step 67; the default is on; light and heavy of earlier files mean on)
pause_on_focus_loss=on | off      (leaving the window during a game opens the menu; the default is on)
key_up, key_up2, key_down, key_down2, key_left, key_left2, key_right, key_right2, key_start, key_start2, key_pause, key_pause2, key_reset, key_reset2, key_players, key_players2, key_level, key_level2 = a key name as SDL writes it (up, w, return, keypad *, f2 ...) or none      (C3: the keys of the Change keys page; a name that is not understood, a reserved key (Esc, F11, Delete) or a key given twice gives the usual keys; the file has them only once one was changed)
window_x= window_y= window_w= window_h=   (where the window was; written when it goes fullscreen and at the end; ignored if off every screen)
```
More lines will be added with the later steps (shaders).
The achievements are in their own sealed file beside it (Step 69, `docs/achievements.md` section 4).

## When it is read and written
- **Read** once at the start, before the window is made.
- **Command line wins**: `--windowed`, `--native`, `--unlocked` override the file for that run and are not written.
- **Written** at once when the player changes a setting (the pause menu, F11), through a temporary file and a rename (a power cut never leaves half a file), with the setting the player did not change as the file had it.
- **Headless runs** (the tests) neither read nor write the file unless `--settings FILE` names one; `--no-settings` never touches it.

## A bad file
Each line is checked on its own: a missing line, an unknown key, a value that is not one of the choices, a damaged or empty file leaves the default of that setting; the game always starts.

## A folder that cannot be written (your decision, F-452)
The game runs normally without saving and says so: a notice over the bottom of the picture for 8 seconds at the start (or when a later save fails), a red line on the Graphics Options page, and a message on the console.

## Checks
`test_settings` (the text and the disk), `ctest app_settings` (the real program: `tests/app_settings_check.cmake`), the notice looked at in two pictures. The program started by hand: the first start writes nothing; a change writes the file.

## Limits
- The file is not tied to a monitor: a saved fullscreen on another monitor simply fills that one.
- The notice covers the bottom of the picture (the lives row) for 8 seconds.
