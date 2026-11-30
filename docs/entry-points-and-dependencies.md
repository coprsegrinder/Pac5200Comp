# Libraries, dependencies, entry points and execution metadata (Stages 18 and 19)

Evidence: `python -I tools/entry_points.py --firmware 5200.rom` (catalogue), the reached-code analysis (3,369 instructions, 57.4% of non-erased bytes), a static reading of the firmware (`5200.rom`, derived material kept locally in `analysis/step13/`), and one dynamic observation in Altirra 4.40 (a breakpoint at the game's first vertical-blank handler call).
This document describes firmware **behaviour**; it does not reproduce firmware code (the firmware is copyrighted and stays local).

## 1. Libraries and dependencies (Stage 18)
- **No linked libraries.** The cartridge is a single self-contained 16 KB image: no import/export tables, no relocation data, no shared-library structure exist in this kind of image, and the reached code never calls firmware routines (F-039, F-059). It contains 80 distinct internal subroutines (`JSR` targets); the most-called are `$90F2` (8 calls), `$8709` (6), `$8702`, `$98E3` (4 each). Their purpose is not yet analysed.
- **External dependencies (F-059):**
  1. **The console firmware (BIOS)**: used for reset/boot, the banner, interrupt dispatch and several services listed in section 3.
  2. **Hardware:** GTIA, ANTIC, POKEY, 16 KB RAM, the controllers (`docs/hardware-dependencies.md`).
- No other files, drivers or data are needed.

## 2. Entry points and vectors (Stage 19)
### Cartridge
| Address | What | How it is reached |
|---|---|---|
| `$8386` (file `0x2386`) | Game start-up | firmware jumps through the entry vector at `$BFFE` |
| `$85D1` | Deferred vertical-blank handler (once per frame) | stored in `VVBLKD` (`$0204`) by the game; called by the firmware's vertical-blank routine |
| `$85E5` | Keyboard continuation handler | stored in `VKEYPD` (`$020A`); called by the firmware's keyboard interrupt routine with the translated key code in `A` |
| `$751C` (mirror of `$551C`), `$854F`, `$85A2` | Display-list interrupt handlers | stored in `VDSLST` (`$0206`), changed by the game (4 store sites) |
Vector names follow cc65's `_atari5200os.h` (class B documentation), and the role of each handler follows from the firmware's dispatch code described below.

### Firmware (read from `5200.rom`)
| Item | Address | Behaviour |
|---|---|---|
| Hardware vectors `$FFFA-$FFFF` | NMI `$FCA2`, RESET `$FD23`, IRQ `$FC00` | (F-060) |
| NMI handler | `$FCA2` | reads and acknowledges the ANTIC interrupt status; if the display-list-interrupt bit is set it jumps through `VDSLST` (`$0206`); else if the vertical-blank bit is set it jumps through `VVBLKI` (`$0202`); else returns (F-061) |
| Default RAM vectors (12 bytes copied from `$FE95` to `$0200` at reset) | `VINTER=$FC03`, `VVBLKI=$FCB8`, `VVBLKD=$FCB2`, `VDSLST=$FEA1`, `VKEYBD=$FD02`, `VKEYPD=$FCB2` | confirmed at run time in Altirra (RAM `$0200-$020B` = `03 FC B8 FC D1 85 A1 FE 02 FD E5 85` at the game's first VBI: defaults, except `$0204` and `$020A` set by the game) (F-062) |
| IRQ handler | `$FC03` | decodes the POKEY interrupt status and masks, then jumps through the matching RAM vector (serial, timers, keyboard, break, BRK) |

## 3. Services the game receives from the firmware (F-063 to F-066)
**Vertical blank (the firmware's `VVBLKI` default, `$FCB8`), every frame, then it calls the game's `VVBLKD` handler:**
1. Increments the frame counter (zero page `$02`, carry into `$04` and `$01`).
2. If the "critical section" flag (`$03`) is non-zero it returns at once (the game's handler is skipped for that frame).
3. Copies the shadow display-list pointer (`$05/$06`) to ANTIC `DLISTL/H` and the shadow `SDMCTL` (`$07`) to ANTIC `DMACTL`.
4. Copies the nine colour shadows (`$08-$10`) to the GTIA colour registers (`COLPM0-3`, `COLPF0-3`, `COLBK`), with an "attract mode" colour rotation once the attract counter (`$04`) reaches `$80`.
5. Reads the eight POKEY potentiometers into zero page `$11-$18` and restarts the next scan (`POTGO`).
6. Jumps through `VVBLKD` (`$0204`): the game's handler `$85D1`.
This answers the Step 11 question: **the game's reads of `$11/$12` are the firmware's potentiometer shadows `PADDL0/1`** (analog stick X/Y of the first controller). Observed values at the first VBI in Altirra (no input): `$11=$72`, `$12=$72`, `$13-$18=$E4` (no controller). The game's writes to `SDMCTL`, `SDLSTL/H`, `COLOR0-3`, `PCOLR0` are therefore not direct hardware writes: they take effect through step 3 and 4. (F-048 resolved.)
**Keyboard / controller keys:** the firmware's keyboard routine (`VKEYBD` default `$FD02`) reads POKEY `KBCODE`, takes bits 4..1 as an index into a 16-byte translation table in the firmware (at `$FD13`), puts the result in `A` and jumps through `VKEYPD`: the game's handler `$85E5` receives the translated key in `A` (X and Y are saved on the stack). The table's contents are firmware data and will have to be reconstructed from behaviour for the port, not copied.
**Reset (RESET `$FD23`):** disable interrupts, clear decimal mode, stack pointer `$FF`; read `$BFFD` and, if `$FF`, jump straight to the game; otherwise clear the GTIA, ANTIC and POKEY register blocks and all of zero page; point ANTIC `CHBASE` at the firmware's own character set (`$F800`); copy the default vectors; clear RAM and build the banner screen (display list, text from the cartridge header); enable ANTIC interrupts (`NMIEN=$C0`) and POKEY keyboard scanning (`SKCTL=$02`); **wait until the frame counter low byte reaches `$FF` (about 255 frames, roughly 4.3 seconds at 60 Hz)**; jump through the entry vector (F-065).

## 4. State the game starts from (derived; not yet observed)
Interrupts enabled in ANTIC (`NMIEN=$C0`); POKEY keyboard scanning on; zero page and the RAM that the firmware clears are zero except the frame counter (about `$FF`); stack pointer `$FF`; decimal flag clear. The game itself starts with `SEI`, clears NMIEN, and re-initialises (F-042).
**Not verified dynamically:** a breakpoint at `$8386` set through Altirra's start-up commands never triggered although the game ran (F-069); the likely cause is that these commands run after the machine has already passed that point, so the entry state was derived from the firmware reading, not observed. The first-VBI snapshot (section 2) was observed.

## 5. Consequences for the Windows port (preliminary; for Phase XI)
The port cannot use or embed the firmware. It must re-implement, from the behavioural description above, the **firmware services the game relies on**: boot/entry state, the vertical-blank service (frame counter, shadow-register copies, attract colours, potentiometer reads), the keyboard translation and interrupt dispatch (including `CRITIC` semantics), and the reset-time clearing of RAM. These behaviours must be reproduced exactly (ADR-0002); correctness will be checked by differential testing against Altirra running the real firmware.

## 6. Open questions
1. The 16-entry keyboard translation table and how fire buttons/keypad map to it (observe with Altirra, Stage 63).
2. The purpose of the most-called subroutines; names pending.
3. Whether unreached code installs further vectors (e.g. `VVBLKI`).
4. The entry state of RAM and registers (needs a working breakpoint at `$8386`, e.g. via the debugger's reset-time commands, Stage 53).

**Update (Step 28):** the entry state is now observed: the first cartridge instruction is `SEI` at `$8386` (path recording), seen in frame 260; a breakpoint on `$8386` itself never fires, which explains F-069 (F-203). See `docs/dynamic-analysis.md`.
