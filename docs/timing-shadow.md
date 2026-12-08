# The timing shadow (Step 56, Stage 78-80)

User decision of Step 56 for D1 (RANDOM): *"We need it exact"*, taken as *"Timing shadow: a small 6502 core runs the ROM for timing"* (ADR-0011).

## 1. What the problem was
RANDOM is POKEY's 17-bit polynomial counter, stepped once per machine cycle. The value the game reads depends on the **cycle** of the read. The core makes the game (RAM, registers, sound, picture) but has no notion of time inside a frame, so Steps 49-53 read RANDOM at a fixed cycle of the frame (`kReadCycle`, F-403). The original reads it where the path of the pass puts it (tens of cycles of spread), and the time of the pass itself depends on how often ANTIC takes the bus from the processor. The first value the model got wrong was in frame 2,559 of the scripted run (F-403).

## 2. The design
The **shadow** (`pm::hw::Shadow`, `src/port/hw/src/shadow.cpp`) runs the *original program* (the cartridge image through `Tables`, and the console firmware, 2 KB) on a cycle-exact 6502 (`pm::hw::Cpu6502`, `cpu6502.cpp`, `cpu_table.inc`) inside a small model of what the processor sees. It makes **time**; the core still makes the game. They meet in `Machine::run_frame` (section 5).

| Part | What it models | Where it comes from |
|---|---|---|
| Processor | the documented NMOS 6502, every bus cycle (`read`, `write`, `dummy_read` of the chip's dummy cycles), the page-wrap bug of `JMP (ind)`, decimal mode, the 7 cycles of an NMI, no interrupt poll in a taken branch to the same page | the chip's published behaviour; checked by the checkpoints |
| Memory | the 16 KB of RAM, the cartridge (`Tables`), the firmware at `$F800`, the registers the program reads: pots, RANDOM, VCOUNT, NMIST, the collision registers (from the shadow's own `Gtia`, drawn at scan line 248) | the program's reads |
| ANTIC | the display list, the interrupt bits, DMA that **halts** the processor: missiles, display-list instruction, player DMA, the address bytes of LMS/jump, memory refresh (cycles 25, 29, ..., 57), the screen and character fetches by kind of line (`dma_patterns.inc`), WSYNC | measured in Altirra (section 3) |
| Interrupts | the vertical-blank NMI at scan line 248, the display-list NMI at the last line of an instruction with the bit, NMIEN/NMIRES/NMIST | measured |

Calibrated parameters (found by comparing checkpoint times with Altirra's, F-420): the vertical-blank NMI is raised at cycle 8 of line 248, a display-list NMI at cycle 8 of the instruction's last line; an NMI raised 2 cycles or more before an instruction ends is taken after it (3 for a taken branch to the same page); WSYNC halts from 2 cycles after the write until cycle 105 of the line; the processor is halted on **every** bus cycle ANTIC owns, writes too (the 5200's SALLY); there is no player/missile DMA outside the display lines (8-247).

## 3. The DMA patterns (`dma_patterns.inc`, `tools/gen_dma_patterns.py`)
Altirra's `.dmamap` (with its ANTIC visualization on, `tools/altirra_dma.py`) shows which of the 114 cycles of a line ANTIC owns. `gen_dma_patterns.py` turns the maps of the title screen, the maze and the test cartridges into the tables: mode 2/4 rows (first line, other lines), modes 6/7, and rows with fine scrolling (first line with or without LMS, other lines) by HSCROL.

**Scrolled rows are different** (F-421): the processor's halting there is not the map as drawn. Test cartridges `hscroll0` to `hscroll15` (`make_test_carts.py`: a processor that only spins in `JMP *` under such rows, `tools/capture_hscroll.py`) show that HSCROL values come in pairs with the same halting (0/1, 2/3, ...), and that the halted cycles are the map's shifted by one cycle (earlier or later by value) with the first cycles after a DMA run lost. The generator infers each mask (`solve` in `gen_dma_patterns.py`: every pass of the jump is where Altirra put it; between two passes exactly the cycles of the jump are free; the shifted map decides what the passes leave open). All 16 cartridges are reproduced pass for pass (8,000 passes each). The game's own wait loop (`LDA $4A / BNE`, the intermission) does not follow the cartridges' masks for HSCROL 0-3, the values the game uses: for those four the masks are inferred from the game's run itself (`timing_e.log`, 592 frames of passes, `game_segments`). The difference between the two is not explained (an instruction effect is the likeliest) and is left as it is: the tables for HSCROL 4-15 come from the cartridges and are used by no scene of the game.

## 4. The firmware runs too (F-422)
`Machine::power_on()` starts the shadow at the reset vector (`$FFFC` of the firmware) in the RAM pattern Altirra has at power-on (four bytes `$FF`, four `$00`) with the pots at `$E4`, two frames after the clock's zero, and runs the console's start-up until the processor reaches the cartridge's start address (`$8386`): the hand-over lands in frame 260, line 251, as in Altirra, and the **RAM it leaves equals Altirra's image outside the stack page (0 bytes differ; one byte of the stack, `$01FE`, a return address, does)**. That RAM is the core's start. The captured entry image (`analysis/step28/entry`) is no longer needed, and the program no longer starts from a zero RAM: the cartridge's start-up needs the firmware's RAM (from zeros it never reaches its main loop).

## 5. In the machine (`Machine::run_frame`)
- One **window** of the shadow per video frame: from the start of scan line 248 of one frame to the start of line 248 of the next: the vertical blank of frame F, the pass it starts, the reads of RANDOM in it (the ghost-target routine reads at line 42 of the *next* frame, so a window holds the whole life of its pass). The window ends before the next NMI, where the next frame's pots are given.
- Inputs: the pots (`set_pots`), and the key: START is delivered the way the captures did it (at the deferred handler `$85D1` of its frame the processor is sent to the key handler `$85E5` with the key code in A). RESET jumps to the cartridge's own start-up (`$8391`), and the shadow follows it like any other key (Step 78; earlier it stopped following there). Keys are ignored until the original has started its first pass.
- Outputs: **RANDOM** (the value the original read at `$9A47`, given to the core's pass), and **whether a pass started** (`$850F` seen): the core runs a pass only in the frames the original did (`pass_due`), and the core's start of a game (done in one frame by the core, in three by the original) waits for the original's first pass (`start_pending_`).
- Without the firmware's code (a `Machine` made without it, in tests; the program itself requires `5200.rom`) the shadow cannot run: `shadow_on_` is false and RANDOM is the model of the frame number as before.

## 6. Results
| Check | Result |
|---|---|
| The shadow against Altirra's run from frame 301 to 2,700 with the two scripted board clears and the whole intermission (`test_shadow`) | **2,326,434 of 2,326,434 checkpoints** (address and cycle) equal |
| RANDOM values the original read (the ghost-target routine, 18 reads) | **18 of 18** equal |
| The firmware's start-up from the reset vector | hand-over in frame 260, line 251; RAM equal outside the stack page |
| The machine from power-on against the frames Altirra showed (`test_machine`, `tools/capture_frames.py`) | run with two board clears and the intermission: **2,332 frames, each the state of Altirra's frame of the same number** (to frame 2,603); play: **2,432 frames** (to 2,703) and 796,320 picture cells equal |
| The core's RAM and the shadow's RAM, 900 frames from power-on, stack page and `VblCount` apart | equal in every frame |
| Test cartridges `hscroll0`-`15` | 8,000 passes each at the same cycle (HSCROL 0-3 with the masks of the game) |

Earlier comparisons of Steps 52-53 matched the machine's states to Altirra's *in order, with gaps*, because the machine had no time of its own. They are now **frame by frame**. They also showed a flaw in the earlier captures (F-423): the debugger breakpoints at `$85D1` that stopped the machine delayed the START key and the scripted pokes by several frames; the captures were redone with breakpoints that do not stop (`bx -n`) and the references (`frames_play.txt`, `frames_clear2.txt`) are the new ones.

## 7. What it does not do
- It is a model of the processor's side of the 5200 **for this game**: no IRQ (the keyboard), no serial, no POKEY timers, no ANTIC modes the game does not use, collisions only as the shadow's `Gtia` draws them. START arrives by the captures' trick, not through the keyboard interrupt.
- The core still does the start of a game in one frame (the original in three): those frames are not compared, and a pass that straddles two frames shows in the original's RAM at the vertical blank but not in the core's.
- The timing of everything else (sound, picture writes) stays as measured in Steps 50-53; only the passes follow the shadow.
- Cost: one shadow run per frame (about 29,868 cycles of a 6502 and the DMA bookkeeping): the machine takes 1.85 ms a frame on average, 3.3 ms at most (1.75 ms before the shadow, F-412), measured with `pacman5200 --headless --stats` while the mutation tests ran.

## 8. Reproducing
```
python -I tools/capture_timing.py e 2700 clear2       # the checkpoints and the RANDOM reads (analysis/step56/timing_e.log)
python -I tools/capture_frames.py clear2 2603 clear2  # the references frame by frame (and `play 2703` for the run without clears)
python -I tools/capture_hscroll.py 0 1 2 ... 15       # the test cartridges' passes; altirra_dma.py: the DMA maps
python -I tools/gen_dma_patterns.py [--check]         # dma_patterns.inc
ctest --preset gcc-release -R "shadow|machine"
```
