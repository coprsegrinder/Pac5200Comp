# Test log

Record every test. Never delete or edit a past result; add a new row for re-runs. Type: A = automated, M = manual (user).

| ID | Date | Step | Type | Test | Expected | Actual | Status | Method / evidence |
|---|---|---|---|---|---|---|---|---|
| T-001 | 2026-11-26 | 2 | A | ROM matches recorded size, CRC32, MD5, SHA-1, SHA-256 | all PASS, exit 0 | all PASS, exit 0 | Pass | `python -I tools/verify_rom.py` |
| T-002 | 2026-11-26 | 2 | A | Verifier detects a modified ROM (1 byte changed in a temp copy) | FAIL on hashes, exit 1 | FAIL on crc32/md5/sha1/sha256, exit 1 | Pass | negative test, temp copy deleted |
| T-003 | 2026-11-26 | 3 | A | Every file on disk appears in the file inventory; originals match recorded size/SHA-256 | none missing | none missing, both match | Pass | script, see step-003 |
| T-004 | 2026-11-26 | 1 | A | ROM and derived-material folders are git-ignored; no `.a52` in the git index | ignored; count 0 | ignored; count 0 | Pass | `git check-ignore`, `git ls-files` |
| T-005 | 2026-11-26 | 5 | A | ROM fingerprint regression check | all PASS | all PASS | Pass | `python -I tools/verify_rom.py` |
| T-006 | 2026-11-26 | 6 | A | ROM fingerprint regression check | all PASS | all PASS | Pass | `python -I tools/verify_rom.py` |
| T-007 | 2026-11-26 | 7 | A | Firmware `5200.rom` is git-ignored and not tracked | ignored; count 0 | ignored by `*.rom`; count 0 | Pass | `git check-ignore -v`, `git ls-files` |
| T-008 | 2026-11-26 | 7 | A | ROM fingerprint regression check | all PASS | all PASS | Pass | `python -I tools/verify_rom.py` |
| T-009 | 2026-11-26 | 7 | A | cc65 self-test: assemble, link (16 KB), disassemble, reassemble gives identical bytes | PASS, exit 0 | PASS, exit 0 | Pass | `python -I tools/selftest_cc65.py` |
| T-010 | 2026-11-26 | 8 | M/A | Game ROM starts in Altirra 4.40 (profile 5200, replacement firmware) | title screen appears | title screen appeared (captured) | Pass | window capture; user visual check not yet done |
| T-011 | 2026-11-26 | 8 | A | Altirra debugger starts from command line and executes `/debugcmd` commands | memory dump shown | dump shown in Console | Pass | `/debug /debugcmd:"db bffa l6"` |
| T-012 | 2026-11-26 | 8 | A | `5200.rom` loads via `Kernel path` in profile | firmware active | NOT loaded (`$F800` all FF, black screen) | **Fail (method rejected)** | debugger; documented as F-023; real firmware must be added through the Firmware dialog |
| T-013 | 2026-11-26 | 8 | A | ROM fingerprint regression check | all PASS | all PASS | Pass | `python -I tools/verify_rom.py` |
| T-014 | 2026-11-26 | 8 | M+A | After the user registered `5200.rom`: emulated memory `$F800-$F80F` and `$FFF0-$FFFF` equal the bytes of `5200.rom` (offsets 0x00 and 0x7F0) | identical bytes | identical (32 bytes read; not quoted here) | Pass | debugger `db f800 l20`, `db fff0 l10`; file bytes read separately |
| T-015 | 2026-11-26 | 8 | A | Game starts to the title screen with the real firmware active | title screen | title screen identical to the replacement-firmware run | Pass | window capture; user visual check not yet done |
| T-016 | 2026-11-26 | 9 | A | ROM layout analysis: size, no CART magic, FF/00 runs, header equals last 24 bytes, `$BFFD != $FF`, entry in ROM, entry not erased, linear-mapping contrast | all PASS | all PASS | Pass | `python -I tools/analyze_rom_layout.py` |
| T-017 | 2026-11-26 | 9 | A | Layout tool rejects a wrong file (the 2 KB firmware) | exit 1 | exit 1 (size check FAIL, header skipped) | Pass | `python -I tools/analyze_rom_layout.py 5200.rom` |
| T-018 | 2026-11-26 | 9 | M/A | Altirra memory at `$8386`, `$A386`, `$9386`, `$5386`, `$7386`, `$BFE8-$BFFF` equals file bytes at offsets 0x2386, 0x2386, 0x3386, 0x1386, 0x1386, 0x3FE8-0x3FFF; `$4000`, `$6000` are FF | equal | equal | Pass | debugger `db`; compared by eye against file bytes, not automated |
| T-019 | 2026-11-26 | 9 | A | Firmware code references header addresses `$BFE8`, `$BFFC`, `$BFFD`, `$BFFE` | references found | 6 references found at `$FD28`, `$FD2F`, `$FE6B`, `$FE74`, `$FE7A`, `$FE92` | Pass | byte scan of `5200.rom` plus `da65` |
| T-020 | 2026-11-26 | 9 | A | ROM fingerprint regression; cc65 self-test | PASS | PASS | Pass | `verify_rom.py`, `selftest_cc65.py` |
| T-021 | 2026-11-26 | 10 | A | Tracer on the ROM: no undocumented/65C02-only/BRK/overlap in reached code | none found, exit 0 | none found, exit 0 (3,360 instructions) | Pass | `python -I tools/trace_opcodes.py --crosscheck --firmware 5200.rom` |
| T-022 | 2026-11-26 | 10 | A | Tracer detects planted opcodes (test copies of the ROM with `1A` or `87` at the entry point) | flagged, exit 1 | both flagged, exit 1 | Pass | temporary files, deleted |
| T-023 | 2026-11-26 | 10 | A | Independent decoder `da65` agrees with tracer on instruction counts for every reached span | 0 mismatches | 13 spans, 0 mismatches | Pass | `--crosscheck` (an earlier run showed 12 mismatches caused by my line-counting; fixed in the tool, decoding was never at fault) |
| T-024 | 2026-11-26 | 10 | A | Handler-install rule finds addresses | known pairs found | `$751C`, `$854F`, `$85A2`, `$85E5` found (first version missed two because a later store overwrote the earlier value; fixed) | Pass | tool output compared with manual listing of `STA $02xx` sites |
| T-025 | 2026-11-26 | 10 | A | ROM fingerprint, layout analysis, cc65 self-test regression | all PASS | all PASS | Pass | `verify_rom.py`, `analyze_rom_layout.py`, `selftest_cc65.py` |
| T-026 | 2026-11-26 | 11 | A | Extended handler rule (`LDX/LDY` forms) finds `$85D1`; trace and `da65` cross-check still clean | `$85D1` found; 0 problems; 0 mismatches | found; 3,369 instructions, 0 problems, 0 mismatches | Pass | `python -I tools/trace_opcodes.py --crosscheck --firmware 5200.rom` |
| T-027 | 2026-11-26 | 11 | A | Hardware usage tool: every reached memory operand classified; no accesses outside RAM/cart/GTIA/ANTIC/POKEY/firmware | `none` outside | none outside | Pass | `python -I tools/hardware_usage.py` |
| T-028 | 2026-11-26 | 11 | M/A | Start-up constants read by `da65` match the usage report (e.g. `NMIEN=$C0`, `IRQEN=$40`, `PMBASE=$20`, writes at `$839D/$83A2/$83A7/$83AC`) | consistent | consistent | Pass | compared by eye: `da65` listing of `$8386-$83F3` vs report |
| T-029 | 2026-11-26 | 11 | A | ROM fingerprint, layout and cc65 self-test regression | all PASS | all PASS | Pass | `verify_rom.py`, `analyze_rom_layout.py`, `selftest_cc65.py` |
| T-030 | 2026-11-26 | 12 | A | Toolchain clue tool runs on the ROM and reports all six sections | report produced, exit 0 | produced, exit 0 | Pass | `python -I tools/toolchain_clues.py` |
| T-031 | 2026-11-26 | 12 | A | Text search: screen-code and ASCII search for words (PRESS, START, PLAYER, GAME, LEVEL, HIGH, SCORE, ATARI, NAMCO, 1982, COPY ...) | hits located or absence shown | 9 words located in `0x3DB4-0x3F59`, PAC and MAN in the header; no ATARI/NAMCO/1982/COPY or any ASCII text | Pass | ad-hoc script, results in F-050, F-051 |
| T-032 | 2026-11-26 | 12 | A | Credit text is referenced by reached code | at least one reference | `LDA $9E7B` at `$979D` and `LDA $9E8B` at `$97A3` | Pass | scan of absolute operands into the text block |
| T-033 | 2026-11-26 | 12 | A | ROM fingerprint, layout, trace and cc65 regression | all PASS | all PASS | Pass | `verify_rom.py`, `analyze_rom_layout.py`, `trace_opcodes.py --crosscheck --firmware`, `selftest_cc65.py` |
| T-034 | 2026-11-26 | 13 | A | Entry-point catalogue tool: entry vector, game-installed vectors, firmware vectors, default vector table found by code pattern | consistent, exit 0 | consistent, exit 0 | Pass | `python -I tools/entry_points.py --firmware 5200.rom` |
| T-035 | 2026-11-26 | 13 | A | Entry-point tool rejects a non-cartridge file | exit 1, no crash | exit 1, message | Pass | `python -I tools/entry_points.py 5200.rom` (first version crashed with an IndexError; fixed) |
| T-036 | 2026-11-26 | 13 | M/A | Altirra at game's first VBI: RAM vectors equal static prediction | `03 FC B8 FC D1 85 A1 FE 02 FD E5 85` | identical | Pass | breakpoint with command, `analysis/evidence/step13-altirra-first-vbi-state.png` |
| T-037 | 2026-11-26 | 13 | M/A | Altirra: breakpoint at game entry `$8386` triggers | triggers | did NOT trigger (also `$8650`), while `$85D1` triggered | Inconclusive | see F-069; entry state not observed |
| T-038 | 2026-11-26 | 13 | A | Regression: ROM fingerprint, layout, cc65 self-test, trace with `da65` cross-check (12 spans, 0 mismatches) | all PASS | all PASS | Pass | `verify_rom.py`, `analyze_rom_layout.py`, `selftest_cc65.py`, `trace_opcodes.py --crosscheck --firmware` |
| T-039 | 2026-11-26 | 14 | A | Memory-map tool runs; rejects wrong-size file | report, exit 0; exit 1 for wrong size | report, exit 0; exit 1 for `5200.rom` and an empty file | Pass | `python -I tools/memory_map.py` |
| T-040 | 2026-11-26 | 14 | A | Display-list decoder: decoded lists end with JVB back to their own start and consume exactly the bytes up to it; sizes 6, 35, 34, 29 | consistent | consistent for all four lists | Pass | decoder output; compared with the byte dumps |
| T-041 | 2026-11-26 | 14 | A | The RAM display-list template at ROM `$754E` decoded correctly (29 bytes copied by `LDX #$1C` loop; list ends with JVB to `$0480`) | JVB -> `$0480` | JVB -> `$0480` | Pass | byte dump and decoder; the first version of the tool decoded a wrong address (`$7580`, assumed page-aligned) and produced nonsense, which exposed the bug; fixed to use the exact base address |
| T-042 | 2026-11-26 | 14 | A | Class totals add up to 16,384 bytes | sum = 16384 | sum = 16384 | Pass | arithmetic on the tool's class table |
| T-043 | 2026-11-26 | 14 | A | Regression: ROM fingerprint, layout, cc65 self-test, trace + `da65` cross-check, entry-point catalogue | all PASS | all PASS | Pass | the five tool commands |
| T-044 | 2026-11-26 | 15 | A | Region database builds: every ROM byte in exactly one region, class totals sum to 16,384, self-check passes | built and self-checked | 39 regions, built and self-checked | Pass | `python -I tools/build_regions.py` |
| T-045 | 2026-11-26 | 15 | A | `--check` detects a mislabelled region (a code region relabelled fill_zero) | INVALID, exit 1 | `fill_zero not zero at 0x1000`, INVALID, exit 1 | Pass | temporary modified database |
| T-046 | 2026-11-26 | 15 | A | `--check` detects a missing region | INVALID, exit 1 | `gap or overlap at 0x16EA`, INVALID, exit 1 | Pass | temporary modified database |
| T-047 | 2026-11-26 | 15 | A | `--check` detects a modified ROM (1 byte changed) | INVALID, exit 1 | `built from a different ROM`, INVALID, exit 1 | Pass | temporary ROM copy |
| T-048 | 2026-11-26 | 15 | A | `tools/memory_map.py` output unchanged after refactoring (new helper `find_display_list_pairs`) | identical to Step 14 output | identical | Pass | diff against `analysis/step14/memory_map.txt` |
| T-049 | 2026-11-26 | 15 | A | Unreached-code scans (straight-line decode; pointer words) | results recorded, no false claim of code | 54 weak offsets; 25 pointer-word groups (noise) | Pass | ad-hoc scripts, F-079 |
| T-050 | 2026-11-26 | 15 | A | Regression: ROM fingerprint, layout, cc65 self-test, trace + `da65` cross-check, entry-point catalogue, memory map | all PASS | all PASS | Pass | the tool commands |

**Regression rule:** T-001 is re-run at the end of every step.
