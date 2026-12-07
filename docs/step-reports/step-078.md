# Step 78 report: the gaps left by Step 77

- **Step completed:** the three gaps are closed. After RESET the random numbers stay exact; the comparison with the original now goes through a power pellet, eaten ghosts, a fruit, the extra life, game over, pause and RESET; the trapping preset builds as it is.
- **Approach:** the original's RESET jumps back to its own start-up, so the timing shadow is no longer switched off. The new comparison run is one scripted game, played by the port and by Altirra with the same inputs.
- **Files affected:** `src/port/hw/src/{machine,interpolator}.cpp`; `tests/{test_machine.cpp,CMakeLists.txt,script_events.txt}`; `tools/capture_frames.py`; `docs/{testing-and-equivalence,timing-shadow,findings-log,test-log,progress}.md`.
- **Verification:** T-492 to T-495; F-508 to F-510. 14,848 frames equal to Altirra's; four more pictures with 0 cells different; all four presets and the trapping preset pass; the reconstruction is byte-identical. `pacman5200.exe` rebuilt, SHA-256 begins `72549104`.
- **Limits:** one scripted game, with the score and the dot count set early to bring the extra life and the fruit; sound was not compared in this run; the long run is skipped in the builds without optimization.
- **Open for later steps:** G3 (one machine and one driver), D8 (before a release).
- **Your check:** start `pacman5200.exe`, play, press Backspace (RESET), start again with Enter; then approve.
