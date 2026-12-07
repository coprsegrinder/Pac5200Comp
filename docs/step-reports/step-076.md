# Step 76 report: the final regression of the modernization

- **Step completed:** the modernization (Steps 60 to 75) is checked as a whole and its documents are brought together.
- **Approach:** `docs/modernization.md` (what the program has now, in one place) and `docs/mutation-run.md` (the mutation run: 325 small changes of the source, 205 noticed at first, 272 (84 %) after the work of this step, the 53 survivors judged one by one).
- **Files affected:** `tools/mutation_run.py` (new); `tests/{pinned_pictures.hpp,test_pinned_pictures.cpp}` (new: a checksum of every pixel of 110 pictures); `tests/test_{haptics,filter,achievements,settings,pads,menu,chain,png,slang}.cpp`, `tests/png_vectors.hpp`, `tools/gen_png_vectors.py`; `docs/{modernization,mutation-run,findings-log,test-log,progress,modernization-plan}.md`. No change in what the program does.
- **Verification:** T-484 to T-486; F-499 to F-501. All four presets pass (64 and 65 tests), the reconstruction is byte-identical, all 64 tests pass under the trapping build (one older warning not made an error). `pacman5200.exe` rebuilt, SHA-256 begins `ca2600a2`.
- **Menu layout:** the menu's pages (main, graphics with the CRT row, sound, controls, achievements, help) are pinned picture by picture; I changed nothing in them.
- **Limits:** the shader chain was tried on one driver (NVIDIA); the mutation tool changes operators and numbers only.
- **Your check:** the final approval of the modernization.
