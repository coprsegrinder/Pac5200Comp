# Step 75 report: the guest shader and the CRT setting

- **Step completed:** the shader chain runs crt-guest-advanced-ntsc (19 passes); Graphics Options has a CRT SHADER row (Off, Aperture, Zfast, Guest Advanced); the choice is saved (`crt_shader=`).
- **Approach:** `docs/shader-chain.md` sections 7 to 10.
- **Files affected:** `src/port/app/{gl_chain,gl_api,menu,settings}.hpp,main.cpp,CMakeLists.txt`; `tests/{test_chain (new),test_menu,test_settings}.cpp`; `docs/{shader-chain,saved-settings,findings-log,test-log,progress}.md`.
- **Verification:** T-477 to T-482.
- **Decision for you:** the default is **Off** (the picture as before); say if you want a shader on by default.
- **Limits:** section 10 of the doc; one driver (NVIDIA).
- **Your check:** approved.
- **Next step proposed:** Step 76, the final regression of the modernization.
