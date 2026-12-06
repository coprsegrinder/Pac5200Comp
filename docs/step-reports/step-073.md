# Step 73 report: the shader readers

- **Step completed:** the reader of the slang presets and shaders, the PNG reader, and the CRT shader files in the project. Nothing the player sees changes.
- **Approach:** after the readers of your 8-bit port, rewritten in C++ (`docs/shader-readers.md` section 4).
- **Files affected:** `src/port/app/{slang,png}.hpp (new),CMakeLists.txt`; `tests/{test_png,test_slang,test_slang_driver}.cpp, png_vectors.hpp (new), CMakeLists.txt`; `tools/gen_png_vectors.py (new)`; `third-party/crt-shaders/ (new, 30 files)`; `.gitattributes`; `docs/{shader-readers.md (new),decisions/ADR-0012,findings-log,test-log,progress}.md`.
- **Verification:** T-465 to T-470.
- **Changed from the plan of Step 72:** the shader files came now, not at Step 74: the readers are checked against them.
- **Limits:** compiled on one driver; nothing drawn with the shaders yet (`docs/shader-readers.md` section 6).
- **Your check:** approved.
- **Next step proposed:** Step 74, the OpenGL pass runner with crt-aperture and zfast-crt-composite.
