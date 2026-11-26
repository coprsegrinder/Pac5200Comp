# Code entry points and the call graph (Stage 25)

Tool: `python -I tools/subroutines.py [--csv path]` (the CSV with all 86 routines is derived material and stays local in `analysis/step16/`). Static view of the reached code only. Addresses in the cartridge mirrors (`$7000`, `$7200`, `$751C`) are the canonical `$5000`, `$5200`, `$551C`.
Earlier documents list the vectors (`docs/entry-points-and-dependencies.md`); this document adds what each entry does and the subroutine catalogue.

## 1. Roots (entry points called by the hardware/firmware) (F-087)
| Entry | Role | Size | What it does (read from the code) |
|---|---|---|---|
| `$8386` | start-up, then the main flow | 206 instructions / 457 bytes in its own body; its call tree reaches all 80 subroutines | disables interrupts, sets up vectors and video, clears RAM, unpacks the three compressed streams (F-084), builds the screens, then runs the game |
| `$85D1` | deferred vertical-blank handler (`VVBLKD`) | 15 instr / 26 bytes, no calls | clears the flags `$20` and `$4A`, selects the firmware font (`CHBASE=$F8`), increments a saturating counter in `$4B`, then leaves through the shared pop-and-RTI code at `$85CB` (the firmware's VBI routine had pushed A, X, Y). **Frame synchronisation:** main code sets `$4A=$FF` and busy-waits until this handler clears it (seen at `$5224-$522A`) |
| `$551C` (as `$751C`) | display-list interrupt handler `VDSLST` | 22 instr / 50 bytes | selects the ROM font (`CHBASE=$7C`) and loads four playfield colours from the table at file `0x1922` into the GTIA colour registers |
| `$854F` | display-list interrupt handler | 43 instr / 83 bytes | (screen-band colour/font changes; to be read in Stage 31) |
| `$85A2` | display-list interrupt handler | 25 instr / 47 bytes | uses `$20` as a step counter: the first interrupt of a frame sets font `$18` and colours from `$53/$54` after a `WSYNC`; later ones take the font from the table at `0x3DBE` (`$F8`, `$30`, `$F8`, `$30`) |
| `$85E5` | keyboard handler `VKEYPD` | 259 instr / 559 bytes | debounce: leaves unless the VBI counter `$4B` has reached 10; stores the key code (received in A) in `$F1`, counts in `$F3`, then dispatches on key codes `$0A-$0E` (probably the non-digit keys of the keypad and console; unverified); one path jumps back into the start-up code (`$8391`, a restart). Because of that jump its call tree also contains everything reachable from start-up |
The display-list handlers call no subroutines (they are timing-critical, F-046). The vertical-blank handler is the only link between the firmware's frame routine and the main flow, apart from the flag it clears.

## 2. Subroutines (F-088)
- **80 distinct subroutines** (`JSR` targets); **49 are leaf routines** (call nothing); the deepest call chain is 7 subroutines (8 from `$8386`).
- Every subroutine is reachable from the start-up root, and (through the restart jump) from the keyboard handler: there is no subroutine that only a handler uses. The tracing found no routine that is reached only through an indirect jump (there are none in the reached code, F-054).
- **Most-called:** `$90F2` (8 calls, 11 bytes, touches a hardware register), `$8709` (6, 9 bytes), `$98E3` (4, 62 bytes), `$8702` (4, 7 bytes), `$93CF`, `$744B` (172 bytes), `$741D`, `$8DBB`, `$8DAB`, `$8D93`, `$935C` (3 calls each).
- **Four of the most-called routines are the decoder primitives** (F-084): `$8700` read next input byte and advance, `$8702` advance the input pointer, `$8709` store a byte through the output pointer and advance it, `$8712` read the high nibble.
- **Largest routines (bytes in own body):** `$87D3` (1,255 bytes, 617 instructions, 30 calls: the biggest single routine; to be read in Stage 31), the keyboard handler (559), `$5200` (483: the screen set-up that builds the RAM display list, F-071), start-up `$8386` (457), `$5000` (419), `$8A33` (345; contains the playfield restore copies at `$8A47-$8A83`), `$9667`, `$9224`.
- Shared tails: some routines jump into the middle of others (page-aligned entry points such as `$8700`, `$8702` are consecutive entry points of one routine group), which is normal for hand-written 6502 code and is handled by the disassembly (Stage 35).

## 3. Execution order (static summary)
Reset (firmware, ~255 frames of banner) -> `$8386` start-up (disable interrupts, install `VVBLKD`/`VKEYPD`, hardware set-up, unpack streams 1-3, copy and clear RAM, enable interrupts) -> main flow, paced by the `$4A` flag cleared in the vertical-blank handler, with display-list interrupts changing fonts and colours down the screen and the keyboard handler delivering key codes.
The precise structure of the main flow (state machine, levels, ghost logic) is the subject of Phase IV and the later reconstruction.

## 4. Open questions
1. The role of the subroutine `$87D3` (1,255 bytes) and of the other large routines.
2. Which routine is the "main loop"; the dispatch on the key codes `$0A-$0E` (needs the keyboard table values, F-068).
3. Names for all 86 routines (Stages 35 to 40).
