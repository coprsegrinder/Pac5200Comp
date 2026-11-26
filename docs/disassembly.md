# Disassembly configuration and the initial disassembly (Stages 26 and 27)

**Milestone: the first bit-exact rebuild.** The reconstructed assembly source, assembled with cc65, reproduces the original 16,384-byte ROM exactly (SHA-256 `5097B4763EEFD8650781698E36B68BC0C9AE0863916312E6FA4364E4DA104080`, the same as the ROM). Gate: `python -I tools/build_reconstruction.py`. Conventions: `docs/decisions/ADR-0004-reconstruction-source-conventions.md`.
The source is derived material and stays local (`src/reconstruction/pacman.s`, `pacman.cfg`; git-ignored). It is regenerated from the ROM by the committed tool, deterministically (T-059).

## 1. Disassembler configuration (Stage 26)
| Item | Setting | Basis |
|---|---|---|
| CPU | NMOS 6502, documented opcodes only (`.setcpu "6502"`) | F-034 (no undocumented or 65C02-only opcodes in reached code) |
| Address window | `$6000-$9FFF`, linear, file offset + `$6000` | F-097 (the program's own addressing); hardware aliases `$4000-$5FFF`, `$A000-$BFFF` |
| Code regions | the 12 reached regions of the region database | `tools/build_regions.py` (F-077, F-078) |
| Data regions | all other regions: compressed streams, dictionary, fonts, sound, text, display lists, tables, fills | F-084, F-083, F-086 |
| Assembler / linker | ca65 / ld65 from `tools/external/cc65` (V2.19 snapshot, `docs/tooling.md`) | ADR-0003 |
| Output | one segment `ROM`, one memory area at `$6000`, 16 KB file | `pacman.cfg` |
| Symbols | automatic labels named after program addresses | ADR-0004 |
The two independent decoders (`da65` and the project's own) agree on the instruction boundaries of all code regions (F-035). Region boundaries between code and data are those established in Steps 14-16.

## 2. The initial disassembly (Stage 27)
- **Size:** 4,509 source lines: 3,369 instructions (12 code regions), 674 labels, 314 `.byte` rows, 7 `.res` lines for fills.
- **Labels:** every address that an instruction refers to inside cartridge space (branch, jump, call and data-read targets) gets a label; no target fell inside an instruction (every reference could be written symbolically).
- **Mirrors:** the program never uses the aliases; the generator would write alias references as `Lxxxx-$2000` / `+$2000` (none exist).
- **Zero-page forms:** six `,Y` instructions with zero-page operands are written `a:$00xx,y` (`$868F`, `$9375`, `$9923`, `$9928`, `$992C`, `$99D6`); they have no zero-page form, so this is not a quirk of the original.
- **Data:** written byte by byte with region comments; no data labels beyond those referenced from code; pointer tables, sound records, glyphs etc. are not yet structured (Stages 29-30, 49).
- **Names:** the initial source had only address-based labels (`L7200`); Stage 30 (Step 19) added inferred names and comments, see `docs/annotation.md` and `docs/symbols.md`. The source statistics above describe the initial Step 17 source. Later steps added generated signature comments for all 107 functions (Step 22, `docs/calling.md`).

## 3. How the bit-exact gate works and what it proves
`tools/build_reconstruction.py`: generate the source, run `ca65` and `ld65`, compare the result with the ROM (size, SHA-256, first differing offset). Exit code 0 only if identical.
**It proves:** the source assembles to exactly the original bytes, so it is a complete, lossless representation of the ROM (code, data, fills, header).
**It does not prove:** that the code/data split is right. A data area wrongly written as instructions would still round-trip. Correctness of the split comes from tracing (execution paths), the `da65` cross-check and later dynamic traces (Stages 28, 29, 53). It also does not prove behaviour equivalence (Phase IX).
Negative tests: a changed operand, a changed data byte, a deleted instruction, a syntax error and a different ROM are all reported as failures (T-058, T-060).

## 4. How to rebuild
1. `python -I tools/gen_disasm.py` writes `src/reconstruction/pacman.s` and `pacman.cfg` (local).
2. `python -I tools/build_reconstruction.py` generates, assembles, links and compares (`--no-generate` to use an edited source; `--src` and `--build` select folders).
3. The gate must print `RESULT: PASS (byte-identical)`.
Requires the ROM in the project folder and cc65 in `tools/external/cc65` (`docs/tooling.md`).

## 5. Open questions
1. Instruction-boundary and code/data verification beyond tracing (Stage 28, 29).
2. Naming and annotation (Stage 30); structuring data (`.word` tables, `.byte` records, strings).
3. Whether to split the single source into several files (by subsystem) once the structure is understood (Stage 74).
