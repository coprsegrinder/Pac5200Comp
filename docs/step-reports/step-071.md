# Step 71 report: an achievement is announced

- **Step completed:** a notice in the picture, a chime, a pulse and gold on a PlayStation pad's light bar.
- **Approach:** as the reference's (place, times, notes, colours); all read the game only.
- **Files affected:** `src/port/app/{toast.hpp (new),sound.hpp,haptics.hpp,main.cpp}`; `tests/{test_toast.cpp (new),test_sound.cpp,test_haptics.cpp,app_achievements_check.cmake,CMakeLists.txt}`; `docs/{achievements,platform-program,vibration,light-bar,sound-page,findings-log,test-log,progress}.md`.
- **Verification:** T-454 to T-459.
- **Found by the full run:** two pad tests took the achievement's pulse for a death's rumble, and one older test depended on timing; all three fixed in the tests' own waiting commands (T-458).
- **Notice's place:** stays at the top left, as tested and approved (it covers the 1UP score and part of the maze while it shows).
- **Your check:** tested and approved.
- **Next step proposed:** Step 72, the OpenGL pass-through.
