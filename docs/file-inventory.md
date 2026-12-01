# File inventory (Stage 6)

Snapshot: 2026-11-26, after Step 2 (commit `32824a6`). Volatile project documents are listed by group without
hashes, since their content changes as work proceeds (git history is their record). The two **original
materials** are fixed and have full hashes.

## A. Original materials (must never change)

| File | Format | Size (bytes) | SHA-256 | Role | In git? |
|---|---|---|---|---|---|
| `Pac-Man.a52` | Raw binary data, no readable container header (F-005, to be confirmed in Stage 11) | 16,384 | `5097B4763EEFD8650781698E36B68BC0C9AE0863916312E6FA4364E4DA104080` | The original ROM; subject of the project. Fingerprint check: `python -I tools/verify_rom.py` | No (ignored) |
| `Decompilation steps.txt` | ASCII text, LF line endings, 349 lines | 16,051 | see full hash below | Master methodology: 100 stages, 10 phases | Yes |
| `5200.rom` | Raw binary, no container header evident | 2,048 | `06B250F18983D058C0F156CE7EE88AE48B6EAF11E6F10F21DCCF6AC7FFB6A6AF` | Console firmware (BIOS) supplied by the user at Step 6; used for emulation. CRC32 `4248D3E3`, MD5 `281F20EA4320404EC820FB7EC0693B38`, SHA-1 `6AD7A1E8C9FAD486FBEC9498CB48BF5BC3ADC530` | No (ignored by `*.rom`) |

Full SHA-256 of `Decompilation steps.txt`: `1afa7d69b5463a2379aeb1197dc66e918346a7b56a22a2fc6f09c421bfae2090`.

Other fingerprints of the ROM (CRC32, MD5, SHA-1) are in `docs/findings-log.md` (F-002, F-006).

## B. Project files created by this project (tracked in git)

| Group | Files | Purpose |
|---|---|---|
| Root | `README.md`, `.gitignore` | Overview, copyright exclusion rules |
| `docs/` | `00-project-plan.md`, `progress.md`, `findings-log.md`, `file-inventory.md`, `references.md`, `conventions.md`, `glossary.md`, `test-log.md`, `tooling-assessment.md`, `tooling.md`, `rom-layout.md`, `cpu-and-instruction-set.md`, `hardware-dependencies.md`, `toolchain-clues.md`, `entry-points-and-dependencies.md`, `memory-map.md`, `regions-and-code-data-map.md`, `data-classification.md`, `code-entry-points.md`, `disassembly.md`, `code-data-separation.md`, `annotation.md`, `symbols.md`, `control-flow.md`, `functions-and-loops.md`, `calling.md`, `conventions-and-relations.md`, `variables.md`, `stack-and-memory.md`, `pointers.md`, `arrays-and-structures.md`, `lookup-tables.md`, `constants-and-algorithms.md` | Plan, progress table, findings, this inventory |
| `docs/decisions/` | `ADR-0001-copyright-policy.md`, `ADR-0002-project-decisions-baseline.md`, `ADR-0003-tooling-and-firmware.md`, `ADR-0004-reconstruction-source-conventions.md`, `ADR-0005-naming-and-annotation-policy.md`, `ADR-0006-target-architecture.md`, `ADR-0007-implementation-language.md`, `ADR-0008-build-environment-and-conventions.md`, `ADR-0009-blocking-rom-loops-as-frame-steps.md` | Decision records |
| `docs/step-reports/` | `step-001.md`, `step-002.md`, `step-003.md`, `step-004.md`, `step-005.md`, `step-006.md`, `step-007.md`, `step-008.md`, `step-009.md`, `step-010.md`, `step-011.md`, `step-012.md`, `step-013.md`, `step-014.md`, `step-015.md`, `step-016.md`, `step-017.md`, `step-018.md`, `step-019.md`, `step-020.md`, `step-021.md`, `step-022.md`, `step-023.md`, `step-024.md`, `step-025.md`, `step-026.md`, `step-027.md`, `step-028.md`, `step-029.md`, `step-030.md`, `step-031.md`, `step-032.md`, `step-033.md`, `step-034.md`, `step-035.md`, `step-036.md`, `step-037.md`, `step-038.md`, `step-039.md`, `step-040.md`, `step-041.md`, `step-042.md`, `step-043.md`, `step-044.md`, `step-045.md`, `step-046.md`, `step-047.md`, `step-048.md`, `step-049.md`, `step-050.md`, `step-051.md`, `step-052.md`, `step-053.md`, `step-054.md`, `step-055.md` | One report per approved step |
| `tools/` | `verify_rom.py`, `selftest_cc65.py`, `analyze_rom_layout.py`, `trace_opcodes.py`, `hardware_usage.py`, `toolchain_clues.py`, `entry_points.py`, `memory_map.py`, `build_regions.py`, `data_usage.py`, `decode_streams.py`, `subroutines.py`, `gen_disasm.py`, `build_reconstruction.py`, `verify_boundaries.py`, `table_extents.py`, `annotations.py`, `build_cfg.py`, `functions.py`, `loops.py`, `effects.py`, `sim6502.py`, `calling.py`, `relations.py`, `variables.py`, `stack_heap.py`, `pointers.py`, `arrays.py`, `tables.py`, `algorithms.py`, `altirra_run.py`, `dynamic.py`, `dynamic_check.py`, `breakpoints.py`, `runtime_check.py`, `io_check.py`, `correlate.py`, `startup.py`, `mainloop.py`, `inputproc.py`, `outputproc.py`, `replay.py`, `antic.py`, `states.py`, `gamealgo.py`, `interface.py`, `system.py`, `altirra_keys.py`, `resources.py`, `architecture.py`, `build_port.py`, `gen_ram.py`, `check_layers.py`, `oracle_vectors.py`, `coverage.py`, `capture_hw.py` | ROM fingerprint check, cc65 self-test, ROM layout analysis, code tracing and opcode census, hardware register usage report, toolchain clue report, entry-point catalogue, memory map, region database builder/checker, data usage classifier, stream extent finder, subroutine catalogue, disassembly generator, bit-exact gate, boundary verifier, table extent finder, annotation tables, control-flow graph builder/checker, function partition, loop analysis, instruction effects model, 6502 simulator, call/parameter/return analysis, conventions and relationship map |
| `docs/templates/` | `step-report.md` | Report template |
| Root (more) | `CMakeLists.txt`, `CMakePresets.json`, `.clang-format`, `cmake/PmWarnings.cmake`, `src/port/core/`, `tests/*.cpp`, `tests/pm_test.hpp`, `.gitattributes` | Line-ending and binary rules |
| Placeholders | `.gitkeep` in `docs/decisions`, `docs/step-reports`, `release`, `src/port`, `src/platform-win`, `tests`, `tools` | Keep empty folders in git |

## C. Folders that exist but are empty and ignored by git (local only)

`analysis/`, `src/reconstruction/`, `build/`, `original/`, plus `tools/external/` (cc65 and Altirra, see `docs/tooling.md`) and `analysis/evidence/` (local screen captures from Steps 8 and 13), `analysis/step28/`, `analysis/step29/` (Altirra run results), `analysis/step9/`, `analysis/step10/`, `analysis/step11/` (local firmware snippets and tool output) (unused for now; the ROM stays in the project root).

## D. Not present

No supporting materials (manuals, documentation, source, symbols, other ROM revisions) exist in the project
folder. No duplicates were found: the two original files are unrelated (ROM vs. text), and no second ROM
revision is present. No external dependencies are recorded in the ROM file itself (to be examined in
Stage 18). The ROM's exact revision is unknown (F-012).

## E. Verification of this inventory

Checked by script: every file under the project folder (excluding `.git`) appears above. See `step-003.md`.
