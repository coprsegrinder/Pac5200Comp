# Step 72 report: an OpenGL picture path

- **Step completed:** the picture is drawn with OpenGL 4.5, looking as before; the SDL renderer stays as the fall back. No shader yet.
- **Your decisions:** OpenGL draws everything where it is there; the shader files are to be copied into the project (done at Step 74) (ADR-0012).
- **Approach:** the presentation moved out of `main.cpp` into `presenter.hpp`; framebuffer copies repeat the two scaling stages; no new library.
- **Files affected:** `src/port/app/{presenter.hpp,picture_fit.hpp (new),main.cpp,CMakeLists.txt}`; `tests/{test_picture.cpp,test_picture_fit.cpp (new),CMakeLists.txt}`; `docs/{picture-path.md,decisions/ADR-0012 (new),platform-program,findings-log,test-log,progress}.md`; a wrong test number corrected in `step-071.md`.
- **Verification:** T-459 to T-464.
- **Limits:** one graphics card and driver tried; smoothed pictures differ by up to 3 of 255 (`docs/picture-path.md` section 4).
- **Your check:** tested and approved.
- **Next step proposed:** Step 73, the slang preset reader and the PNG reader.
