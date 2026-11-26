# ROM file format and cartridge layout (Stages 11 and 12)

Source of facts: the ROM bytes (`tools/analyze_rom_layout.py`), the firmware's behaviour (`5200.rom`), Altirra 4.40 memory dumps,
and cc65's Atari 5200 documentation (`tools/external/cc65/html/atari5200.html`, `cfg/atari5200.cfg`). Status labels as in `docs/conventions.md`.
No hardware manual was consulted for the mapping, so memory-map statements rest on emulator and firmware evidence.

## 1. File format (Stage 11): Confirmed
- `Pac-Man.a52` is a **raw 16,384-byte image** with no container header (F-027). It does not start with a `CART` magic, and the size is exactly 2^14. Altirra loads it as-is.
- The first 4,096 bytes (file `0x0000-0x0FFF`) are all `FF` (unused/erased).
- Runs of `00` (>= 64 bytes): file `0x11A3-0x11FF`, `0x193A-0x1C0E`, `0x3F58-0x3FE7`. Purpose unknown (padding or data); to be classified in Stage 29.

## 2. How the file maps into CPU memory (Stage 12 / 20): Confirmed as observed in Altirra, not from hardware documentation
The image behaves as **two 8 KB chips** (F-029):

| File offsets | CPU addresses | Content |
|---|---|---|
| `0x0000-0x1FFF` | `$4000-$5FFF`, mirrored at `$6000-$7FFF` | first 4 KB unused (FF), code/data from file `0x1000` |
| `0x2000-0x3FFF` | `$8000-$9FFF`, mirrored at `$A000-$BFFF` | code/data, header at the end |

Evidence: Altirra memory dumps show identical bytes at `$8000` and `$A000` (file `0x2000`), file `0x1386` seen at both `$5386` and `$7386`, and `$9386` = file `0x3386`. `$4000` and `$6000` read FF (file `0x0000`). A straight linear mapping of the file at `$8000` would put the entry point inside the all-FF area, which cannot work (the game runs). The `A13MIRRORING` note in MAME's hash list for this dump is consistent with this mirroring (F-033, hypothesis, not verified).
Consequence for the reconstruction: the reassemblable source must model **two 8 KB regions**, not one 16 KB block.

## 3. Cartridge header (Stage 12): Confirmed
The last 24 bytes of the image (CPU `$BFE8-$BFFF`, file `0x3FE8-0x3FFF`) are a header (F-028):

| CPU address | Size | Field | This ROM |
|---|---|---|---|
| `$BFE8-$BFFB` | 20 bytes | Title, as screen codes for the firmware's start-up text screen | decodes to `PACMAN`, centred (7 spaces, text, 7 spaces), all colour set 1 |
| `$BFFC-$BFFD` | 2 bytes | Year (two digits, same coding); the start-up screen adds the century (per cc65 docs; not verified here) | `58 52` -> "82" |
| `$BFFE-$BFFF` | 2 bytes | Entry vector (little-endian) | `$8386` -> file offset `0x2386` |

How this was established independently of the file itself: the firmware reads exactly these locations (static reading of `5200.rom`, F-032):
- At `$FD28` it reads `$BFFD`; if the value is `$FF` it jumps straight through the vector at `$BFFE` (a "diagnostic" cartridge, matching cc65 docs). Our `$BFFD` is `$52`, so this is a normal cartridge.
- At `$FE6B` and following, for a normal cartridge it copies the 20 title bytes from `$BFE8` and the two year bytes from `$BFFC/$BFFD` into screen memory, sets up the display interrupt, waits, then jumps through `$BFFE`.
- Reset begins with interrupt-disable, decimal-clear and stack-pointer setup (`SEI`, `CLD`, `LDX #$FF`, `TXS`).

The entry point holds plausible code that writes `$D40E`, the ANTIC NMI-enable register of the platform's graphics chip. That supports both the mapping and the platform hypothesis (F-013).

## 3a. Refinement in Step 17 (F-097)
The program addresses the image only through `$6000-$9FFF`, i.e. as one linear 16 KB block (file offset + `$6000`); the table in section 2 describes the hardware aliases. `$4000-$5FFF` (first 8 KB) and `$A000-$BFFF` (last 8 KB) are never used by the program itself. For documents written before Step 17, add `$2000` to a first-8-KB address in `$4000-$5FFF` to get the program address (ADR-0004).

## 4. Updates to earlier findings
- F-004 (header hypothesis): **resolved, confirmed** by F-028.
- F-005 (raw image hypothesis): **resolved, confirmed** by F-027.
- F-011 (A13MIRRORING hypothesis): now supported by F-029, still unverified against MAME's own source.
- F-013 (platform): strengthened (firmware reads this cartridge layout; ANTIC register use at the entry point). Final confirmation in Stages 13-16.

## 5. Open items
- Exact meaning of the zero runs and of the unused `FF` area.
- Whether the game relies on the mirroring (e.g. executes from `$A000-$BFFF` addresses). Settles in disassembly (Stage 27+).
- Which cartridge revision this is (F-012).
