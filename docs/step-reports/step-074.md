# Step 74 report: the shader chain

- **Step completed:** the OpenGL pass runner, running crt-aperture and zfast-crt-composite, started with `--crt aperture|zfast`.
- **Approach:** `docs/shader-chain.md`; the 336-pixel width section 2, what was found on the shaders section 3.
- **Files affected:** `src/port/app/{gl_api,gl_chain,canvas_downsample}.hpp (new),presenter.hpp,main.cpp,CMakeLists.txt`; `tests/{crt_shot.cpp (new),test_picture_fit.cpp}`; `tools/check_crt.py (new)`; `docs/{shader-chain.md (new),findings-log,test-log,progress}.md`.
- **Verification:** T-471 to T-476.
- **Limits:** section 5 of the doc.
- **Your check:** approved.
- **Next step proposed:** Step 75, the guest shader and the CRT setting in the menu.
