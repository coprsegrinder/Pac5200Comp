# Progress

| Step | Stage ref | Description | Status | Date |
|---|---|---|---|---|
| 0 | - | Initial inspection and plan (`docs/00-project-plan.md`) | Approved | 2026-11-26 |
| 1 | 9 (partial) | Workspace skeleton, git init, ignore rules, baseline docs | Approved | 2026-11-26 |
| 2 | 7 | ROM integrity verification, known-good database check, `tools/verify_rom.py` | Approved | 2026-11-26 |
| 3 | 6 | File inventory (`docs/file-inventory.md`) | Approved | 2026-11-26 |
| 4 | 5, 8 | Supporting material survey, duplicate/dependency record (`docs/references.md`) | Approved | 2026-11-26 |
| 5 | 9 | Conventions, templates, test log, glossary, .gitattributes | Approved | 2026-11-26 |
| 6 | 10 (part 1) | Tooling assessment and proposal (`docs/tooling-assessment.md`); nothing installed | Approved | 2026-11-26 |
| 7 | 10 (part 2) | Firmware recorded, ADR-0003, cc65 installed and verified (`docs/tooling.md`) | Approved | 2026-11-26 |
| 8 | 10 (part 3) | Altirra 4.40 installed; game runs on replacement firmware; real firmware registered and verified | Approved | 2026-11-26 |
| 9 | 11, 12 | File format, cartridge header, memory layout (`docs/rom-layout.md`, `tools/analyze_rom_layout.py`) | Approved | 2026-11-26 |
| 10 | 13, 14 | CPU and instruction set (`docs/cpu-and-instruction-set.md`, `tools/trace_opcodes.py`) | Approved | 2026-11-26 |
| 11 | 15, 16 | Operating environment and hardware dependencies (`docs/hardware-dependencies.md`, `tools/hardware_usage.py`) | Approved | 2026-11-26 |
| 12 | 17 | Toolchain and development-style clues (`docs/toolchain-clues.md`, `tools/toolchain_clues.py`) | Approved | 2026-11-26 |
| 13 | 18, 19 | Libraries/dependencies; entry points, vectors and firmware services (`docs/entry-points-and-dependencies.md`, `tools/entry_points.py`) | Approved | 2026-11-26 |
| 14 | 20 | Memory layout reconstruction (`docs/memory-map.md`, `tools/memory_map.py`): completes Phase II | Approved | 2026-11-26 |
| 15 | 21, 22, 23 | Binary loading, structure, initial code/data map (`docs/regions-and-code-data-map.md`, `tools/build_regions.py`) | Approved | 2026-11-26 |
| 16 | 24, 25 | Data region identification (compressed streams found), code entry points and call graph (`docs/data-classification.md`, `docs/code-entry-points.md`) | Approved | 2026-11-26 |
| 17 | 26, 27 | Disassembler configuration and initial disassembly; **first bit-exact rebuild** (`docs/disassembly.md`, `tools/gen_disasm.py`, `tools/build_reconstruction.py`, ADR-0004) | Approved | 2026-11-26 |
| 18 | 28, 29 | Instruction boundary verification; code/data separation refinement (`docs/code-data-separation.md`, `tools/verify_boundaries.py`, `tools/table_extents.py`) | Approved | 2026-11-26 |
| 19 | 30 | Disassembly annotation (`docs/annotation.md`, `docs/symbols.md`, `tools/annotations.py`, ADR-0005); completes Phase III | Approved | 2026-11-26 |
| 20 | 31, 32, 33 | Branch identification, jump destination resolution, control-flow graph (`docs/control-flow.md`, `tools/build_cfg.py`) | Approved | 2026-11-26 |
| 21 | 34, 35 | Loop identification, function boundary identification (`docs/functions-and-loops.md`, `tools/functions.py`, `tools/loops.py`); main loop found | Approved | 2026-11-26 |
| 22 | 36, 37, 38 | Function calls, parameters, return values (`docs/calling.md`, `tools/calling.py`, `tools/effects.py`, `tools/sim6502.py`) | Approved | 2026-11-26 |
| 23 | 39, 40 | Calling conventions and function relationship map (`docs/conventions-and-relations.md`, `tools/relations.py`); completes Phase IV | Approved | 2026-11-26 |
| 24 | 41, 42, 43 | Global variables, local (scratch) variables, register usage (`docs/variables.md`, `tools/variables.py`); seven names added | Approved | 2026-11-29 |
| 25 | 44, 45, 46 | Stack reconstruction, heap and dynamic memory analysis, pointers and references (`docs/stack-and-memory.md`, `docs/pointers.md`, `tools/stack_heap.py`, `tools/pointers.py`); two names added | Approved | 2026-11-29 |
| 26 | 47, 48 | Array reconstruction and structure/object reconstruction (`docs/arrays-and-structures.md`, `tools/arrays.py`); two names added | Approved | 2026-11-29 |
| 27 | 49, 50 | Lookup table reconstruction, constants and algorithm identification (`docs/lookup-tables.md`, `docs/constants-and-algorithms.md`, `tools/tables.py`, `tools/algorithms.py`); 21 names added; **completes Phase V** | Approved | 2026-11-30 |
| 28 | 51, 52, 53 | Execution environment (Altirra driver), baseline execution testing and execution trace collection (`docs/dynamic-analysis.md`, `tools/altirra_run.py`, `tools/dynamic.py`, `tools/dynamic_check.py`); static findings confirmed on a running game | Approved | 2026-11-30 |
| 29 | 54, 55, 56 | Breakpoint configuration, runtime memory inspection and register inspection (`docs/runtime-inspection.md`, `tools/breakpoints.py`, `tools/runtime_check.py`, key injection in `tools/dynamic.py`); two RAM areas named | Approved | 2026-11-30 |
| 30 | 57, 58, 59 | Input and output observation, state transition observation and firmware interface tracing (`docs/input-output-states.md`, `tools/io_check.py`, controller injection in `tools/dynamic.py`); F-221 disproven, Step 29 runs repeated | Approved | 2026-11-30 |
| 31 | 60 | Runtime behaviour correlation (`docs/runtime-correlation.md`, `tools/correlate.py`); new scenarios (two players, level, scripted board clear, intermission); 8 names added; **completes Phase VI** | Approved | 2026-11-30 |
| 32 | 61, 62 | Initialisation and start-up reconstruction (both start-up paths replayed bit-exact in the simulator) and main execution loop reconstruction (`docs/startup-and-main-loop.md`, `tools/startup.py`, `tools/mainloop.py`); 6 names added; first step of Phase VII | Approved | 2026-11-30 |
| 33 | 63, 64 | Input processing and output processing reconstruction (`docs/input-output-reconstruction.md`, `tools/inputproc.py`, `tools/outputproc.py`, `tools/replay.py`, `tools/antic.py`): stick, rules and key models checked against the ROM and the live game; display lists, raster timeline and sprite memory; one-pass and handler replays identical to Altirra; two display lists renamed | Approved | 2026-11-30 |
| 34 | 65, 66 | Internal state management and core algorithm reconstruction (`docs/state-and-algorithms.md`, `tools/states.py`, `tools/gamealgo.py`): twelve state machines, movement and speed, ghost steering, scatter/chase schedule, eating, pellets and collisions as models equal to the ROM; the scripted power-pellet run reaches the last six functions (all 107 executed); 29 names added | Approved | 2026-11-30 |
| 35 | 67, 68 | External interface reconstruction and communication and data exchange (`docs/external-interface.md`, `tools/interface.py`, `tools/system.py`, `tools/altirra_keys.py`): the console contract of the cartridge, the firmware key translation (real keystrokes in Altirra, F-270 settled), no protocols, data exchanged inside the console; the ROM with a minimal firmware model equals Altirra's RAM on the title screen and after START | Approved | 2026-11-30 |
| 36 | 69, 70 | Text, font, graphics and sound resources (`docs/resources.md`, `tools/resources.py`): the three decompressed streams equal the RAM; stream 2 is the maze master (correction), with 256 dots, 4 pellets and the status row tied to the counters; texts, player and ghost images, intermission music and start jingle against the runs; local rendering of the screens | Approved | 2026-11-30 |
| 37 | 71, 72 | Target architecture and implementation language (`docs/architecture.md`, `docs/decisions/ADR-0006-target-architecture.md`, `ADR-0007-implementation-language.md`, `tools/architecture.py`): deterministic C++17 core with the 16 KB RAM image as state, one step per frame, platform layer for video, audio and input, ROM data read from the user's ROM at run time (ADR-0001 open point); 11 layered modules proposed; first start of Phase VIII | Approved | 2026-11-30 |
| 38 | 73, 74 | Build environment and project structure (`docs/project-structure.md`, `docs/decisions/ADR-0008-build-environment-and-conventions.md`, `CMakeLists.txt`, `CMakePresets.json`, `src/port/core/`, `tests/`, `tools/build_port.py`, `tools/gen_ram.py`, `tools/check_layers.py`): four toolchain presets with warnings as errors, 11 module directories, generated 16 KB RAM image with 201 fields checked against 38 recorded images, SHA-256 ROM check, own test harness and LLVM 4/120 style (user choices); compiling skeleton core | Awaiting approval | 2026-11-30 |
