# External interface and communication (Stages 67-68)

Tools: `tools/interface.py` (`--check` 8 properties, `--mutations` 1, `--doc` the register tables in Section 1.3), `tools/system.py` (the cartridge's own code run with a minimal model of the firmware and compared with Altirra; `--mutations` 2), `tools/altirra_keys.py` (real window keystrokes for the key check). Findings F-282 to F-290, tests T-212 to T-221.

## 1. External interface reconstruction (Stage 67)

This is the contract a port must honour: everything the cartridge takes from, or gives to, the console.

### 1.1 Summary
- **Chips used:** GTIA (graphics, collisions), ANTIC (display list, DMA, character base, interrupts) and POKEY (four audio channels, `AUDCTL`, keyboard interrupt enable, `SKCTL`, random numbers). **Not used:** PIA, serial bus, cassette, timers, `POTGO`, console switches, trigger buttons (F-282).
- **Registers read (4):** `M2PF` `$C002`, `M1PL` `$C009`, `M2PL` `$C00A` (collisions) and `RANDOM` `$E80A`. Nothing else is read from hardware: no `TRIG`, `CONSOL`, `POT`, `KBCODE`, `VCOUNT` (F-269, F-282).
- **Registers written:** 55 reachable by static stores, 35 seen written in the traced runs, none seen outside the static set (F-283).
- **Firmware services used:** the reset hand-over, the vertical-blank routine that calls the game's deferred handler, the interrupt dispatch for display-list and keyboard interrupts, the pot read into `$11-$18`, the shadow-to-hardware copies and the key translation (F-284).

### 1.2 What the console must provide to the cartridge
| Item | Where | Written by | Read by | Evidence |
|---|---|---|---|---|
| Hand-over at `$8386` (entry vector `$BFFE`) | cartridge | firmware | game | F-060, F-253 |
| Frame counter `RTCLOK` | `$01/$02` | firmware, each vertical blank | firmware, game | F-063 |
| Vertical-blank call `JMP (VVBLKD)` after the shadow copies; skipped while `CRITIC` `$03` is non-zero | `$0204` | game installs `$85D1` | firmware | F-063, F-087 |
| Display-list interrupt call through `VDSLST`; the game moves the vector between handlers | `$0206` | game | firmware (NMI dispatch) | F-061 |
| Keyboard call through `VKEYPD` with the translated key in A | `$020A` | game installs `$85E5` | firmware | F-087, F-268 |
| Pot values of the sticks | `$11-$18` | firmware (reads POT0-7, restarts the scan) | game stick decode `$7000` | F-067, F-266 |
| Shadows copied to hardware each frame: `SDLST` `$05/$06`, `SDMCTL` `$07`, colours `$08-$10` | `$05-$10` | game | firmware | F-063 |
| `POKMSK` `$00` (shadow of IRQEN) and `ATRACT` `$04` | `$00`, `$04` | game | firmware | F-063 |
| RAM vector block `$0200-$020B` (six vectors) | RAM | firmware at reset; the game replaces three | firmware | F-061 |
| Cartridge window `$4000-$BFFF`, read-only | - | - | game | `docs/memory-map.md` |

The cartridge accesses **only** these locations of zero page below `$20` and of the vector page `$0200-$02FF`; the check finds no read or write outside the table (F-285).

### 1.3 Registers written (static stores against the traced runs)
| Chip | Register | Address | Static stores | Observed writes | Values observed |
|---|---|---|---|---|---|
| GTIA | HPOSP0 | `$C000` | 5 | 4272 | $00, $52, $53, $54, $55, $56, $57, $58 ... |
| GTIA | HPOSP1 | `$C001` | 6 | 4272 | $00, $3A, $3B, $3C, $3D, $3E, $3F, $40 ... |
| GTIA | HPOSP2 | `$C002` | 6 | 4272 | $00, $52, $53, $54, $55, $56, $57, $58 ... |
| GTIA | HPOSP3 | `$C003` | 6 | 4272 | $00, $7C, $7D, $7E, $7F, $80, $81, $82 ... |
| GTIA | HPOSM0 | `$C004` | 9 | 4265 | $00, $58, $59, $5A, $5B, $5C, $5D, $5E ... |
| GTIA | HPOSM1 | `$C005` | 9 | 4265 | $00, $56, $57, $58, $59, $5A, $5B, $5C ... |
| GTIA | HPOSM2 | `$C006` | 9 | 4265 | $00, $54, $55, $56, $57, $58, $59, $5A ... |
| GTIA | HPOSM3 | `$C007` | 10 | 4265 | $00, $52, $53, $54, $55, $56, $57, $58 ... |
| GTIA | SIZEP0 | `$C008` | 8 | 0 | not observed |
| GTIA | SIZEP1 | `$C009` | 8 | 0 | not observed |
| GTIA | SIZEP2 | `$C00A` | 8 | 0 | not observed |
| GTIA | SIZEP3 | `$C00B` | 8 | 0 | not observed |
| GTIA | SIZEM | `$C00C` | 8 | 0 | not observed |
| GTIA | GRAFP0 | `$C00D` | 8 | 0 | not observed |
| GTIA | GRAFP1 | `$C00E` | 8 | 0 | not observed |
| GTIA | GRAFP2 | `$C00F` | 8 | 0 | not observed |
| GTIA | GRAFP3 | `$C010` | 3 | 0 | not observed |
| GTIA | GRAFM | `$C011` | 2 | 0 | not observed |
| GTIA | COLPM0 | `$C012` | 3 | 3455 | $00 |
| GTIA | COLPM1 | `$C013` | 4 | 3455 | $00 |
| GTIA | COLPM2 | `$C014` | 2 | 3455 | $00 |
| GTIA | COLPM3 | `$C015` | 2 | 0 | not observed |
| GTIA | COLPF0 | `$C016` | 3 | 3455 | $DA |
| GTIA | COLPF1 | `$C017` | 6 | 13962 | $00, $44, $FF |
| GTIA | COLPF2 | `$C018` | 4 | 5259 | $3A |
| GTIA | COLPF3 | `$C019` | 5 | 6910 | $00, $2A |
| GTIA | COLBK | `$C01A` | 1 | 0 | not observed |
| GTIA | PRIOR | `$C01B` | 4 | 4 | $11 |
| GTIA | VDELAY | `$C01C` | 1 | 0 | not observed |
| GTIA | GRACTL | `$C01D` | 2 | 6 | $03 |
| GTIA | HITCLR | `$C01E` | 4 | 1747 | $02, $30 |
| GTIA | CONSOL_W | `$C01F` | 2 | 6 | $04 |
| ANTIC | DLISTL | `$D402` | 5 | 15 | $01, $5F, $DF |
| ANTIC | DLISTH | `$D403` | 5 | 15 | $86, $9E, $9F |
| ANTIC | HSCROL | `$D404` | 2 | 0 | not observed |
| ANTIC | PMBASE | `$D407` | 1 | 6 | $20 |
| ANTIC | CHBASE | `$D409` | 6 | 23033 | $00, $18, $23, $28, $2F, $30, $34, $F8 |
| ANTIC | WSYNC | `$D40A` | 5 | 19405 | $00, $23, $28, $2A, $2F, $30, $34, $3A ... |
| ANTIC | NMIEN | `$D40E` | 4 | 12 | $00, $C0 |
| POKEY | AUDF1 | `$E800` | 11 | 2153 | $00, $2D, $2F, $32, $35, $39, $3C, $3D ... |
| POKEY | AUDC1 | `$E801` | 9 | 2280 | $00, $A0, $A4, $A8, $AA |
| POKEY | AUDF2 | `$E802` | 7 | 4676 | $00, $1D, $26, $28, $2A, $2C, $2E, $30 ... |
| POKEY | AUDC2 | `$E803` | 7 | 4676 | $00, $A0, $A3, $A4, $A8 |
| POKEY | AUDF3 | `$E804` | 3 | 58 | $00 |
| POKEY | AUDC3 | `$E805` | 3 | 58 | $00 |
| POKEY | AUDF4 | `$E806` | 5 | 58 | $00 |
| POKEY | AUDC4 | `$E807` | 4 | 58 | $00 |
| POKEY | AUDCTL | `$E808` | 4 | 0 | not observed |
| POKEY | STIMER | `$E809` | 2 | 0 | not observed |
| POKEY | SKREST | `$E80A` | 2 | 0 | not observed |
| POKEY | POTGO | `$E80B` | 2 | 0 | not observed |
| POKEY | $E80C | `$E80C` | 2 | 0 | not observed |
| POKEY | SEROUT | `$E80D` | 2 | 0 | not observed |
| POKEY | IRQEN | `$E80E` | 5 | 5 | $40 |
| POKEY | SKCTL | `$E80F` | 3 | 5 | $02 |

| Register read | Address | Static reads |
|---|---|---|
| M2PF | `$C002` | 1 |
| M1PL | `$C009` | 1 |
| M2PL | `$C00A` | 1 |
| RANDOM | `$E80A` | 1 |

Notes: the static count is the number of store instructions that can reach the register (an indexed store counts the 16 registers above its base, so the counts are upper bounds; the POKEY check in `interface.py` therefore uses absolute stores only and requires the indexed bases to be `$E800`). A register with "not observed" is statically possible but was never seen written in the traced runs (the runs are the title screen, play, two players, a level, board clears, the intermission and the scripted pellet).

### 1.4 Controller interface
- The game uses the analogue stick only, through the firmware's pot values in `$11-$14`. The system model uses `$72` for port 1 centred and `$E4` for the others (a controller not centred), the values seen in the recorded runs (F-266, F-286).
- The fire buttons and console keys are never read (F-269). START, PAUSE and RESET are keypad keys on the 5200 (F-287).
- The keypad reaches the game as a **translated key** in A at every call of `VKEYPD`. The firmware translates `KBCODE` bits 4..1 with a 16-entry table: 1 to 9 are themselves, `0` is 0, `*` is `$0A`, `#` is `$0B`, START `$0C`, PAUSE `$0D`, RESET `$0E`, `$FF` is no key; bit 0 and bit 5 are ignored. The game acts on `$0A-$0E` only (F-268, F-287).

## 2. Communication and data exchange (Stage 68)

### 2.1 No protocols
The cartridge contains **no communication protocol**: it writes no serial register (`SEROUT`), reads none (`SERIN`), uses no PIA or cassette port, and has no code that stores to or loads from any medium (F-288, from F-269 and the register list). The high score lives in console RAM only (the cartridge has no non-volatile storage; this follows from the absence of any such access).

### 2.2 Data exchanged inside the console
| Exchange | Variable | Format | Direction | Evidence |
|---|---|---|---|---|
| Frame pacing | `FrameWait` `$4A` | main code stores `$FF`, the vertical-blank handler clears it; the main loop polls | main loop and interrupt | F-089, F-255 |
| Interrupt count within a frame | `DliStep` `$20` | cleared at the vertical blank, advanced by each display-list interrupt; selects font, colours and the next vector | interrupt to interrupt | F-087 |
| Key debounce | `VblCount` `$4B` | saturating byte; the key handler needs 10 or more and clears it | interrupt to key handler | F-268 |
| Key | `KeyCode` `$F1`, `KeyEvents` `$F3` | last translated key; event counter | key handler to main loop | F-087 |
| Menu and state flags | `TitleState` `$21`, `TwoPlayerFlag`, `GameLevel`, `PauseFlag` `$79` | single bytes written by the key handler, read by the main loop | key handler to main loop | F-272 |
| Stick | `$11-$14` | 0 to `$FF`; below `$40` one direction, from `$A0` the other | firmware to game | F-266 |
| Collisions | `M1PL`, `M2PL`, `M2PF` | read in `GameStep` only | GTIA to game | F-269 |
| Display and sprites | display lists `$9EDF`, `$9F01`; player-missile memory | built by the main loop and read by ANTIC and GTIA by DMA | game to hardware | F-261, F-265 |
| Sound | POKEY audio registers | written by the sound routine each pass | game to hardware | F-263 |
| Random numbers | `RANDOM` `$E80A` | one read per ghost-target update | POKEY to game | F-269 |

A START or RESET key jumps out of the keyboard interrupt to the start-up path with the stack reset (`$8497`, `$8391`), abandoning the interrupted main-loop pass (F-272, F-289).

### 2.3 Whole-machine check with a minimal firmware
`tools/system.py` runs the cartridge's own code with a model of the contract in Section 1.2 and nothing else: it sets the hand-over state, ticks `RTCLOK`, writes the pot values, calls the vertical-blank handler and the display-list handlers in each frame, calls the key handler with the translated key, and runs the main loop between. Compared with Altirra it reproduces RAM exactly (outside the 15 handler addresses and the firmware-owned bytes) on the title screen after 35, 79 and 935 passes, and after START in the game after 196 and 496 passes (player moving, ghosts released, dots eaten). The model's collision registers always read 0, so it covers no death, pellet or level end (F-290).

## 3. Evidence and limits
- Real window keystrokes (`tools/altirra_keys.py`, scenario `realkeys`): 12 distinct (A, KBCODE) pairs from calls of the key handler, none differing from the firmware's translation; the keys that reached the handler were `0`, `1`, `2`, `5`, `6` and RESET. The other keypad positions come from the firmware's own routine run in the simulator (`$FD02`) with each KBCODE. Window keystrokes are unreliable (focus, lost events), so they are used only for this check (F-287).
- The firmware image `5200.rom` stays local; `tools/interface.py` skips the key checks when it is absent.
- Not verified: other firmware revisions (the translation and pot values come from one image and Altirra's emulation, not from a real console); keyboard repeat and bounce timing; collisions in the system model.
