# Step 77 report: testing and discrepancies (Stages 84 to 90)

- **Step completed:** the evidence for the seven stages is brought together, measured again where it was old, and the remaining differences listed.
- **Approach:** `docs/testing-and-equivalence.md`.
- **Files affected:** `src/port/app/CMakeLists.txt` (the compiler's libraries inside the `g++` program); `docs/{testing-and-equivalence,findings-log,test-log,progress}.md`.
- **Verification:** T-487 to T-491; F-502 to F-507. All four presets pass (64 and 65 tests); the reconstruction is byte-identical. `pacman5200.exe` rebuilt, SHA-256 begins `b92539df`.
- **Limits:** one machine; line coverage is not a check of results; no new Altirra runs were made.
- **Open for later steps:** G1 (comparison gap), G2 (RANDOM after RESET), G4 (three warnings), D8 (before a release).
- **Your check:** start `pacman5200.exe` as usual; then approve.
