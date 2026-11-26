# Operating environment and hardware dependencies (Stages 15 and 16)

Evidence: the reached code (`tools/trace_opcodes.py`), the register-usage report (`tools/hardware_usage.py`, 3,369 reached instructions, 57.4% of the non-erased bytes),
the firmware (`5200.rom`, statically read), and register names from cc65's Atari 5200 headers (class B documentation; no hardware manual consulted).
**Everything below describes the reached code only.** Code not yet reached (42.6% of non-erased bytes) may use more hardware; the lists will be completed with the full disassembly (Phase III) and execution traces (Phase VI).
Run: `python -I tools/hardware_usage.py`. Raw output is kept locally in `analysis/step11/` (derived material).

## 1. Operating environment (Stage 15)
- **Execution model:** bare-metal cartridge. There is no operating system to call: the game never calls or jumps into the firmware and never reads `$F800-$FFFF` (F-039). It runs after the firmware has started the machine and displayed its start-up banner, and it relies on the firmware for **interrupt dispatch** (the firmware jumps through RAM vectors that the game fills in).
- **Start-up chain (confirmed from firmware and cartridge code):** reset -> firmware initialisation -> firmware reads the cartridge header, shows the title/year banner (unless year byte 2 is `$FF`) -> jumps through the entry vector `$BFFE` -> game start-up at `$8386`.
- **Game start-up actions (read from the code at `$8386-$83D3`, F-042):** disable interrupts (`SEI`), zero six bytes at `$2039-$203E`, disable NMIs (`ANTIC NMIEN = 0`), clear decimal mode, call a setup routine at `$8650`, then install two handlers in the console's RAM vectors:
  deferred vertical-blank vector `VVBLKD` (`$0204`) = `$85D1`, keyboard-continuation vector `VKEYPD` (`$020A`) = `$85E5`.
  Then: POKEY `SKCTL = $02` (keyboard scanning on), shadow `SDMCTL = $3E`, GTIA `GRACTL = $03` (players + missiles on), ANTIC `PMBASE = $20` (player/missile memory at `$2000`), GTIA `CONSOL = $04`, ANTIC `NMIEN = $C0` (display-list and vertical-blank interrupts on), shadow `POKMSK = $40` with POKEY `IRQEN = $40` ("other key" interrupt), `CLI`, and a RAM-clearing loop over `$1800-$31xx`.
  The meaning of each constant is from cc65 headers; the intent (e.g. which key class `$40` selects) is to be confirmed in Stage 61.
- **Interrupts used (F-043):** NMI: vertical blank (`VVBLKD` handler `$85D1`) and display-list interrupts (`VDSLST` is rewritten 4 times with the addresses `$751C`, `$854F`, `$85A2`, i.e. the display-list interrupt routine changes per screen). IRQ: "other key" (keyboard continuation handler `$85E5`). Roles come from cc65's names for the RAM vectors (`_atari5200os.h`) and are consistent with the firmware's jumps through `$0200/$0202/$0206`; dynamic proof pending (Stage 53).
- **Video standard:** reached code never reads the PAL/NTSC flag (`$C014`), so NTSC behaviour is the working assumption (Hypothesis).
- **Firmware dependency conclusion (hypothesis, strong):** the game needs the firmware for boot, the banner and interrupt dispatch. Whether the firmware's vertical-blank routine also supplies services (e.g. copying colour/DMA shadow values to hardware, updating paddle/controller shadow values) is **not yet established**: the game writes shadow values (`SDMCTL`, `SDLSTL/H`, `COLOR0-3`, `PCOLR0`, `POKMSK`) and reads zero-page `$11`/`$12` (named `PADDL0/1` in the cc65 header, 11 and 8 reads), but the firmware code that copies them or writes them has not been located (the part of the firmware traced so far is only start-up and dispatch; the firmware's own use of `$11-$18` in the traced part is scratch use in a start-up routine, not paddle handling).

## 2. Memory map seen by the game (Stage 16; cc65 headers, consistent with the observed accesses)
| Range | Content | Used by reached code |
|---|---|---|
| `$0000-$3FFF` | 16 KB RAM (zero page, stack, console variables, RAM vectors at `$0200-$021A`, game data) | zero page: 164 distinct addresses (`$00-$F3`); `$0220-$3FFF`: 122 distinct absolute addresses in `$0400-$3300`; RAM vectors: `$0204`, `$0206`, `$020A` written |
| `$4000-$BFFF` | cartridge (two mirrored 8 KB chips, F-029) | yes |
| `$C000-$C0FF` | GTIA (graphics/colour/sprites/collisions/triggers/console) | 21 registers, see below |
| `$D400-$D4FF` | ANTIC (display processor) | 7 registers |
| `$E800-$E8FF` | POKEY (sound, random numbers, keyboard, potentiometers, interrupts) | 12 registers |
| `$F800-$FFFF` | firmware | none accessed directly |
No accesses were found to any other address (F-044).

## 3. Hardware dependencies (Stage 16), reached code
**Graphics (ANTIC + GTIA):**
- ANTIC: `DLISTL/H` (display list pointer, written at 5 sites: several display lists), `CHBASE` (character-set base, 5 sites: several character sets), `HSCROL` (fine horizontal scroll, 2), `WSYNC` (5 writes: halts the CPU until the end of the scan line, so the code is **timing-sensitive**), `NMIEN` (4), `PMBASE` (1). `DMACTL` is set through its shadow `SDMCTL`. No reads of ANTIC registers.
- GTIA: player/missile positions `HPOSP0/1`, `HPOSM0-3` (several indexed), colours `COLPF0-3`, `COLPM0-3`, priority `PRIOR`, `GRACTL`, `HITCLR` (3, clears collisions), `CONSOL` (1 write). Reads: collision registers (`M1PL`, `M2PF`, `M2PL` at one site each): the game uses hardware collision detection.
**Sound (POKEY):** `AUDF1-4`, `AUDC1-4` (all four channels), `AUDCTL` (2), `SKCTL` (1), `IRQEN` (3). 
**Random numbers:** one read of POKEY `RANDOM` (`$9A47`). The game's randomness (e.g. ghost behaviour) may depend on the hardware's noise generator, so an exact port must reproduce POKEY's random-number sequence and its timing (risk R-2).
**Input:** no direct reads of the controller registers (`POT0-7`, `TRIG0-3`, `KBCODE`, `SKSTAT`) in the reached code. The game gets input through (a) the keyboard-continuation handler `$85E5`, entered by firmware via `VKEYPD`, and (b) zero-page values (`$11/$12`, possibly paddle/stick shadows). How the firmware presents controller state is still to be determined (Stages 57 and 63); the console's 4-port multiplexing (the `CONSOL` write) belongs to this question. Keypad keys (Start, Pause, Reset), analog stick and fire buttons are the physical inputs the Windows port will need to supply.
**Timing:** `WSYNC` writes plus display-list interrupts mean exact scan-line timing matters (risk R-3).
**Not used (reached code):** serial port, light pen (`PENH/V`), `VCOUNT`, `GRAFP*`/`GRAFM` direct writes, PAL flag, firmware routines.

## 4. Requirements for the native Windows version (preliminary, Phase XI input)
Video: ANTIC/GTIA behaviour including display-list interrupts, player/missile graphics with collision detection, horizontal fine scroll, per-scanline colour/state changes. Sound: four POKEY channels with the polynomial/high-pass modes used (`AUDCTL`). Input: analog stick as the 5200 controller, fire buttons, keypad/console keys. Timing: 1.79 MHz 6502 with scan-line accuracy, NTSC frame timing, plus the firmware's interrupt behaviour. CPU: NMOS 6502 including decimal mode (risk R-1).

## 5. Open questions
1. What the firmware's vertical-blank and keyboard routines do for the game (shadow copying, controller values) -> dynamic trace, Stage 53; static reading of the rest of the firmware.
2. Exact meaning of `CONSOL = $04` and of `GRACTL = $03` use in this game.
3. Whether unreached code uses further hardware (serial, TRIG, etc.).
4. PAL/NTSC: confirm the game is NTSC-only.
