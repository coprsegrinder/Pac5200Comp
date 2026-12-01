# Smooth motion (Step 59)

**Request:** unlock the frame rate without changing the game's logic, for a smoother image (your choice among the options: interpolated sprite motion; FPS Native/Unlocked in Graphics Options).

## What it does
The game updates 59.92 times a second and that cannot change (its logic, sound and RANDOM follow it). In Unlocked mode the program draws a picture for **every refresh of the display** instead:
- `Video::render` also fills `Layers`: the playfield alone (colours and which playfield colour it is), and for each of the four players (with its missile) and the fifth player (PRIOR bit 4) which pixels it covers and in which colour, plus the line's priority register.
- `Interpolator::push` takes the layers of each new frame, finds the sprites (groups of connected pixels per player), and pairs each with the nearest alike sprite of the same player in the previous frame: at most 8 half colour clocks and 6 scan lines apart, size within 8 pixels. Its move is the change of the centre of its box.
- `Interpolator::compose(t)` makes the picture `t` (0 to 1) of the way: the playfield layer of the newest frame, enlarged four times, with each sprite drawn back along its move by `(1 - t)` of it, on a canvas four times as fine (1,344 x 960), so a sprite can stand between two of the machine's pixels. Sprites with no partner (new, or through the tunnel) are drawn where they are. Where sprite and playfield overlap, GTIA's priority decides, as in the machine's picture (`compose_pixel`, which the machine's own render uses too).
- At `t` = 1 the picture is the machine's frame exactly (tested in 1,302 frames). The program shows `t = time since the newest frame / frame period`: the newest frame one frame late, so the picture between exists.

## What it does not do
The maze, dots and text are not moved or blended; only sprites. A sprite that changes shape (the mouth opening) is drawn in its newest shape moving along; it appears and vanishes as in the original (the original's flicker is kept). The window's own scaling (linear) smooths the canvas to the window.

## Cost and checks
A frame costs 0.5 ms to take in and a picture between 0.4 ms to compose (5 MB of canvas): about 2 % of a 144 Hz frame. `test_interpolator` checks the sprite drawing on synthetic frames and, in 1,302 frames of play, that the last picture is the machine's frame and that 99.6 % of the sprites are followed; `ctest app_unlocked app_menu_fps` run the program.

## Changes after the first trial (your screenshot)
- **Cut sprites in the lowest corridor:** a pixel's number was 16 bits and overflowed at scan line 203; fixed (F-437, tested with a sprite at rows 191-200).
- **Pac-Man's mouth:** a sprite's move is the shift that lays the two frames best over each other, and pixels gained or lost between two frames fade in and out (F-438). The step pattern of the game itself (F-439) stays.

## Steady clock (after your second report)
The position between two frames no longer comes from when a frame arrived but from a steady playhead (`main.cpp`): it advances at the game's rate with every refresh and is nudged to stay half a frame behind the newest frame. Late or early frames no longer stop or jump the sprites. Still open: the game itself moves Pac-Man only in some frames (F-439), which an interpolation of two frames cannot even out; spreading a move over several frames would do that at the cost of a few frames of delay (your decision).

## Lag filter (after your third report)
Each paired sprite is drawn with a lag filter (`Interpolator::set_smoothing`, 0.35 in the program): every frame its drawn position moves 35 % of the way to the real one, so the game's steps and rests (F-439) are spread over about three frames. The cost is a lag of about two frames of motion. The last picture of a frame is then no longer exactly the machine's frame while a sprite moves (the tests use the exact mode, smoothing 1).

## Intermissions, score pop-ups, the display's rate (after your fourth report)
- In an intermission nothing is smoothed (F-445): the movies move playfield parts that cannot be followed, so every picture is the machine's frame exactly. The movies run at the game's rate in Unlocked mode too.
- A sprite that replaces another (a ghost that becomes its score, a fruit that becomes its score) is a new sprite and appears at once, as at Native (F-447).
- Pictures are capped at the display's refresh rate (F-446).

**Update (your fifth request):** an intermission reached in play is shown at the game's own rate (a picture for every frame) even in Unlocked mode; the unlocked pictures come back after the movie (F-448).

**Update:** Unlocked is the default FPS option; `--native` starts with Native (F-449).
