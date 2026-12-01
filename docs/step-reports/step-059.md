# Step 59 report: unlocked frame rate with smoothed sprite motion

- **Step completed:** Graphics Options has FPS: Native (default) or Unlocked. Unlocked draws a picture for every refresh of the display with the sprites drawn part of the way between two frames; the game's logic, sound and RANDOM are untouched (`docs/smooth-motion.md`).
- **Results:** the last picture of every frame equals the machine's frame cell for cell (1,302 frames of play); 99.6 % of the sprites are followed from frame to frame; a frame costs 0.5 ms and a picture between 0.4 ms; 400 frames take 6.68 s in both modes; 26 tests pass. The fifth player's missiles (which the game uses for pictures of its own) are sprites too.
- **Limits:** the picture shows the newest frame one frame late in Unlocked mode; only sprites are smoothed (the maze, dots and text are not); I could not watch it on a high-refresh display myself: the quality of the motion is for you to judge.
- **Decisions for you:** Native is the default; say if Unlocked should be. The six new mutation rows were checked one by one, the whole mutation set was not run again.
- **Proposed next step:** the rest of the Modernization section (CRT filter, settings file so that the choices are remembered, recording), as you decide.
