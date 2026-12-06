# ADR-0012: The picture path: OpenGL 4.5, with the SDL renderer behind it

- **Status:** Accepted (user decisions of Step 72, 2026-12-05)
- **Context:** the CRT shaders of the modernization plan (Steps 73-75) need OpenGL 4.5; the program drew through SDL's renderer, which cannot run them.
- **Decisions:**
  1. Where the machine has OpenGL 4.5, **OpenGL draws everything**, shaders or none: choosing a shader later makes no new window. (The other choice offered, OpenGL only while a shader is on, was not taken.)
  2. Without it, and in the headless test runs, the **SDL renderer draws as before**.
  3. For the later steps the three third-party shader files are **copied into the project** (`third-party/crt-shaders/`), unmodified, with their authors, licence text, source and the SHA-256 of each file, and committed. Meant for Step 74, they were copied at Step 73, whose readers are checked against them.
- **Consequences:** two picture paths to keep alike (`test_picture` compares them); still no new library (the OpenGL functions are asked from SDL at run time, nothing of OpenGL is linked). The shader files are GPL; they stay separate files that the program reads, and this has to be looked at again before any release (ADR-0001).
