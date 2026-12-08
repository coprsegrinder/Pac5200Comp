# Documentation index

Where to find what. The pages named "Stage N" or "Step N" in their title were written at that point of the work and describe what was found or built then; the pages in bold below say how things are now.

## By subject (stages 91 to 100 of the plan)

| Stage | Subject | Start here | Details |
|---|---|---|---|
| 91 | Source code | **`source-guide.md`** | `function-coverage.md` (every original routine and its C++ function), the comments at the head of each source file |
| 92 | The original program's architecture | **`original-software.md`** | `memory-map.md`, `startup-and-main-loop.md`, `interrupts-and-main-loop.md`, `external-interface.md`, `regions-and-code-data-map.md`, `rom-layout.md`, `cpu-and-instruction-set.md`, `hardware-dependencies.md` |
| 93 | Binary analysis | `findings-log.md` | `disassembly.md`, `annotation.md`, `code-data-separation.md`, `code-entry-points.md`, `entry-points-and-dependencies.md`, `control-flow.md`, `functions-and-loops.md`, `calling.md`, `conventions-and-relations.md`, `stack-and-memory.md`, `toolchain-clues.md`, `runtime-inspection.md`, `runtime-correlation.md`, `dynamic-analysis.md` |
| 94 | Data structures | `symbols.md` (generated: every name and address) | `variables.md`, `arrays-and-structures.md`, `pointers.md`, `lookup-tables.md`, `constants-and-algorithms.md`, `data-classification.md`, `data-and-lowlevel.md` |
| 95 | Behaviour | **`behaviour.md`** | `state-and-algorithms.md`, `input-output-reconstruction.md`, `input-output-states.md`, `ghost-routines.md`, `player-routines.md`, `ghost-house-and-sound.md`, `sprites-and-state.md`, `round-board-and-death.md`, `game-step.md`, `intermission-movie.md` |
| 96 | Resources | `resources.md` | section 6 there: what the port adds |
| 97 | Build and dependencies | **`building.md`** | `tooling.md` (downloads and their SHA-256), `file-inventory.md`, `decisions/ADR-0008-build-environment-and-conventions.md` |
| 98 | Testing and known issues | **`testing-and-equivalence.md`**, **`known-issues.md`** | `test-log.md`, `play-test.md`, `mutation-run.md` |
| 99-100 | Release and preservation | **`building.md`** sections 6 to 8 | |

## The port
| Part | Pages |
|---|---|
| Design | `architecture.md`, `project-structure.md` (as planned and set up at the start), `decisions/` (all decisions, ADR-0001 to ADR-0013) |
| Hardware models | `frame-driver.md`, `hardware-subsystems.md`, `video-subsystem.md`, `audio-subsystem.md`, `timing-shadow.md` |
| The program | `platform-program.md`, `smooth-motion.md` |
| What was added to the game | **`modernization.md`** (all of it), `modernization-plan.md`, `saved-settings.md`, `sound-page.md`, `controls-page.md`, `vibration.md`, `light-bar.md`, `achievements.md` |
| Pictures and shaders | `picture-path.md`, `shader-readers.md`, `shader-chain.md` |

## The project
`00-project-plan.md`, `progress.md` (every step and its approval), `step-reports/`, `conventions.md`, `glossary.md`, `references.md`, `tooling-assessment.md` (the proposal made before any tool was installed).

`python -I tools/check_docs.py` checks that the files the documents name exist, that this index and the source guide leave nothing out and that `symbols.md` equals what its generator writes.
