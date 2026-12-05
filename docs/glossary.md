# Glossary (plain language)

Terms are added as they first appear. Plain-language meaning first, technical detail second.

| Term | Meaning |
|---|---|
| ROM | A file holding the game exactly as it was stored on the cartridge chip. It can be read but not changed by the game. |
| Checksum / hash (CRC32, MD5, SHA-1, SHA-256) | A short fingerprint computed from a file. If even one byte changes, the fingerprint changes. Used to prove a file is the one we expect. |
| Disassembly | Turning the ROM's machine code back into readable instructions (assembly language), one line per instruction. |
| Decompilation / reconstruction | Rebuilding readable source code that does what the original does. |
| Bit-exact rebuild | Re-creating the ROM from our source and getting a file with the identical fingerprint. The strongest proof our source is correct. |
| Emulator | A program that imitates the original machine so the ROM can run on a PC. Used for observation and comparison only; the final Windows program will not need one. |
| Differential testing | Running the original (in an emulator) and our version with the same inputs and comparing results. |
| Address | A numbered position in the machine's memory, written in hexadecimal with `$` (e.g. `$8000`). |
| Hexadecimal | Base-16 numbers using 0-9 and A-F; the usual way to write memory addresses and bytes. |
| Header | A small block of information at a fixed place that describes the rest (e.g. title, start address). |
| ADR | "Architecture decision record": a short document recording a decision and why it was made. |
| Finding | A recorded fact or hypothesis about the ROM, with a status and evidence. |
| Stage / Step | A *stage* is one of the 100 items in the methodology. A *step* is one small approved unit of work; one stage may need several steps. |
| Raw image | A file that is just the bytes of the chip, with no extra descriptive header around it. |
| Mirroring | The same memory chip appearing at more than one address range. Reading `$A000` gives the same byte as `$8000` when the chip is mirrored. |
| Entry vector | A 2-byte address stored in the cartridge telling the console where to start running the game. |
| Screen code | The numbering ANTIC (the graphics chip) uses for characters on a text screen; it differs from ASCII. |
| ANTIC / GTIA / POKEY | The platform's custom chips: ANTIC runs the display list, GTIA does colour and sprites, POKEY does sound and input. |
| Opcode | The number in a program that selects an instruction (e.g. `A9` = load a constant into register A). |
| NMOS 6502 / 65C02 | Two generations of the same processor family. The older NMOS 6502 has some quirks and unofficial instructions that the newer 65C02 changed. |
| Undocumented opcode | An instruction number the manufacturer did not list but that the chip still executes. Some games use them. |
| Decimal mode (SED/CLD) | A processor mode where addition works on decimal digits (BCD); often used for scores. |
| Tracing (recursive descent) | Finding code by starting at the entry point and following every jump, call and branch, so data is not mistaken for code. |
| Interrupt handler | Code the console runs automatically at fixed moments (e.g. each screen refresh), not called by the game's main code. |
| Shadow register | A copy of a hardware register kept in ordinary RAM; the firmware copies it to the real register at a safe moment (usually each screen refresh). |
| Display list | A small program for ANTIC that says what kind of graphics to draw on each band of the screen. |
| DLI / VBI / NMI / IRQ | Interrupts: DLI = display-list interrupt (at a chosen screen line), VBI = vertical-blank interrupt (once per frame), NMI = non-maskable interrupt (ANTIC raises DLI and VBI this way), IRQ = ordinary interrupt (POKEY keyboard, timers). |
| WSYNC | Writing this ANTIC register pauses the CPU until the end of the current screen line; used for exact-timing effects. |
| Player/missile graphics | Hardware sprites handled by GTIA. |
| Zero page | The first 256 bytes of memory (`$0000-$00FF`). The 6502 has shorter, faster instructions for it. |
| Page boundary | A multiple of 256 (`$xx00`). Crossing one costs the 6502 an extra cycle in some instructions. |
| Easter egg | A hidden feature put in a game on purpose, here a hidden credit message. |
| Padding / fill | Unused bytes filled with a constant value (00 or FF) to keep other data at fixed addresses. |
| Long-branch idiom | A short conditional branch jumping over a 3-byte `JMP` because 6502 branches only reach about 128 bytes. |
| RAM vector | A 2-byte address stored in RAM that the firmware's interrupt code jumps through; the game changes it to run its own code. |
| Dispatch | The firmware code that decides which handler to run when an interrupt happens. |
| Attract mode | Slowly cycling screen colours the console starts after a long time without input, to protect old TVs. |
| Potentiometer (POT) | The analog input of the 5200's joystick: its position is measured as a number. |
| Clean-room | Re-implementing behaviour from a description without copying the original code. |
| Screen memory | RAM holding the character codes that ANTIC turns into the picture, one byte per character. |
| LMS | "Load Memory Scan": a display-list instruction giving the address of the screen memory for the next line. |
| Character set (font) | The 8-byte shapes of every character; changing it changes how the same screen codes look. |
| Player/missile (P/M) memory | RAM where the shapes of the hardware sprites are stored. |
| Double buffer / backup buffer | A second copy of data kept to save and restore it. |
| Region database | A local file listing every part of the ROM with its class (code, data, fill ...) and the evidence for it. |
| Mirror (cartridge) | See "Mirroring"; the database always uses the first (canonical) address of each byte. |
| Unclassified | A ROM region whose purpose is not yet understood; not the same as unused. |
| Straight-line decode | Reading bytes as consecutive instructions without following jumps, used to judge whether data could be code. |
| Compression / decompressor | Storing data in fewer bytes (here with repeat counts and a dictionary of common patterns) and a small program that expands it again when the game starts. |
| Dictionary (here) | A table of 63 common byte patterns; the compressed data refers to patterns by number. |
| Run-length encoding | A compression method that stores "this value, N times" instead of N copies. |
| Glyph | The 8-byte picture of one character in a character set. |
| Leaf routine | A subroutine that calls no other subroutine. |
| Call graph | Which routine calls which. |
| Bit-exact | Identical byte for byte. Our rebuilt ROM must have exactly the same bytes (and checksum) as the original. |
| Assembler / linker (ca65, ld65) | Programs that turn assembly text into machine code and place it at the right addresses. |
| Label | A name for an address in the source, such as `L7200`. |
| Program address | The address at which the game itself refers to a byte (here: file offset + `$6000`). |
| Alias (address) | Another address that shows the same chip content (here `$4000-$5FFF` and `$A000-$BFFF`). |
| Gate | A check that must pass before a step counts as complete. |
| Verification (independent) | Checking a result with a different method or tool than the one that produced it. |
| Loop bound | The number a counting loop starts from; it tells how many table entries the loop reads. |
| Pointer table | A table of addresses; each entry says where a block of data begins. |
| Shape record | A block of bytes describing the picture of a sprite frame. |
| Fall-through | Execution running on from one instruction into the next; into data it would be a bug. |
| Annotation | Adding names and comments to the disassembly without changing the code. |
| Equate | A name defined for a fixed number (an address or a constant) in the assembler source. |
| Inferred name | A name chosen by the analysis, not found in the original program; it can be wrong and is revised when evidence improves. |
| Basic block | A straight run of instructions with one way in (the first) and one way out (the last). |
| Control-flow graph (CFG) | Basic blocks as boxes and arrows for every possible jump between them. |
| Back edge / natural loop | An arrow that jumps back to an earlier block that it can only reach through; it makes a loop. |
| Irreducible flow | A loop that can be entered at more than one place: typical of hand-written assembly. |
| Cyclomatic complexity | A number counting the independent paths through a routine (edges - blocks + 2). |
| Dominator | A block that every path to another block must pass through. |
| Function (here) | One block of code with a single entry that the analysis treats as a unit; every instruction belongs to exactly one. |
| Tail call | Jumping (not calling) into another function so that its return goes straight back to our caller. |
| Tail function | A part of the code that several routines jump into (a shared ending), treated as a function of its own. |
| Main loop | The loop that runs once per picture frame and drives the whole game. |
| Polling loop | A loop that keeps reading a value until it changes (e.g. waiting for the next frame). |
| Parameter | A value a routine needs from its caller, here a register, a flag or a memory location. |
| Return value | A result a routine leaves for its caller, here in a register or a flag. |
| Liveness | A value is "live" at a point if some later instruction will still read it. |
| Calling convention | The agreement between a routine and its callers about where arguments and results are. |
| Re-entrancy | A routine being entered again (for example by an interrupt) while it is already running. |
| Soundness (of an analysis) | The analysis never misses a real dependency (it may report extra ones). |
| Simulator | A small program that executes the 6502 instructions so that individual routines can be tested. |
| State machine | A program part whose behaviour depends on a state variable that changes with events (here: keys). |
| Frame pipeline | The sequence of routines the game runs once per picture. |
| Call cone | Everything a routine can reach by calls. |
| Debounce | Ignoring a key press that follows the previous one too quickly. |
| Mutation test | Deliberately breaking something to check that the tests notice. |
| Persistent variable | A variable whose value is kept from one main-loop pass to the next (or shared with an interrupt handler). |
| Scratch variable | A memory byte used only as a temporary inside one function: written before it is read and not needed after the function returns. |
| Zero-page table | A zero-page address used as the base of indexed accesses (`LDA $34,X`): an array whose elements are separate bytes. |
| Carry chain | A multi-byte addition or subtraction in which the carry from one byte is added into the next (`ADC` without `CLC`). |
| Interrupt frame | The bytes pushed on the stack when an interrupt is taken (return address and status by the CPU, plus registers saved by the firmware or the handler). |
| Static allocation | Memory whose address and size are fixed in the program; nothing is claimed or freed at run time. |
| Word table | A table of 16-bit addresses (low byte first), here used to find data blocks or sprite frames. |
| Abandoned frame | A stack frame that is never returned from: the code jumps away and the stack pointer is reloaded. |
| Structure of arrays | One array per field of a record, all indexed by the object number (opposite of an array of records). |
| Value-set analysis | A static analysis that computes the set of values a register or variable can have at each instruction. |
| Index domain | The set of values an index register can have at one indexed access; it bounds the array. |
| Sprite object | One of the five moving things on the screen; here object i is hardware player i. |
| Junction grid | The maze reduced to a 10 x 10 grid of points with the directions allowed at each. |
| Scatter / chase | Two ghost behaviours: go to a home corner, or go after the player. |
| Leading-zero suppression | Showing a blank instead of a zero digit at the left end of a number. |
| Equivalent mutant | A deliberately broken copy of the code that behaves exactly like the original, so no test can detect it. |
| Tracepoint | A non-stopping debugger breakpoint that prints a line each time it is reached (`bt`, `bta`). |
| Path recording | Altirra's record of every instruction the CPU executed; its dump is the executed-code set. |
| Sentinel file | A file the last debugger command writes so the driver knows the run is finished. |
| Key injection | Delivering a key to the game by calling its keyboard handler from the debugger at a chosen frame (deterministic input). |
| Heat map | The emulator's record of which addresses the CPU read and wrote during a run. |
| Reference watch | A harmless memory-write tracepoint that every key-injection run must contain, because without one Altirra starts the injected game half-initialised. |
| Round | One life of the player: from a round start (lives decremented) to the next death. |
| Board | One maze with its 260 dots; clearing it starts the next board (and, after the second, an intermission). |
| Intermission | The cut scene with music that plays after the second cleared board (phase 3 of the board-cleared sequence). |
| Scripted poke | A debugger write that sets one game variable to reach a state, labelled as such in every result. |
| Pass | One run of the main loop from the frame wait to the jump back (one per frame). |
| Hand-over | The moment the firmware jumps to the cartridge's `Start` after its boot banner (frame 260). |
| Replay | Running the ROM's own code in the simulator from an observed machine state and comparing the result with the emulator. |
| DLI | Display-list interrupt: an interrupt ANTIC raises at the last scan line of a flagged display-list entry; the game uses it to change the font and colours down the screen. |
| Junction mask | The set of directions open at a maze junction point, returned by JunctionDirections. |
| Request | The direction the stick asks for (`$8A`), as opposed to the direction the player moves in (`ActorDir[4]`). |
| Frightened | A ghost's state after a power pellet (mode bit 7): it flees, can be eaten and moves slowly. |
| Scatter / chase | The two ghost behaviours the schedule alternates: go to the home corner, or go after the player. |
| Speed accumulator | The per-object counter whose carry gives an extra step (positive speed) or a skipped pass (negative speed). |
| Round parameters | Seven per-board values loaded from the level table at each round start (speeds). |
| Translated key | The value the firmware passes in A to the game's key handler for a keypad key: 0-9, `$0A` (`*`), `$0B` (`#`), `$0C` START, `$0D` PAUSE, `$0E` RESET, `$FF` no key. |
| Firmware contract | Everything the cartridge needs from the console: the hand-over, the frame counter, the interrupt dispatch, the pot values, the shadow copies and the key translation. |
| Maze master | The 23 x 40 glyph-code image of the maze (decompressed to `$0800`); the working screen `$0C00` is a copy in which eaten dots are cleared. |
| Screen code | The Atari internal character code used in the screen buffers (`$00` space, `$10-$19` digits, `$21-$3A` letters, bit 7 inverse video). |
| Core | The deterministic, portable part of the reimplementation: no operating-system calls, no allocation, one `step_frame` per video frame, state in a 16 KB RAM image. |
| Platform layer | The part of the port that supplies the console to the core: video and audio models, input, the ROM file and the window. |
| Oracle | The reference a reimplemented function or frame is compared with: the ROM's own code in the simulator, and Altirra. |
| Preset | A named CMake configuration (`gcc-debug`, `clang-release`, ...) in `CMakePresets.json`. |
| Skeleton | The compiling core of Step 38: final structure and interfaces, no translated game function yet. |
| Oracle vector | One recorded run of a ROM routine in the simulator (inputs, outputs, every write); a C++ translation must reproduce it exactly. |
| Equivalent mutation | A deliberate change of the code that does not change behaviour, so no test can catch it. |
| Chase / scatter | The two phases of the ghost schedule (`phase_flag` 1 and 0): in the chase phase each ghost aims at its own target rule, in the scatter phase at its corner. |
| Pot | One of the analogue stick axes the firmware copies to `$11-$18`; a value below `$40` or from `$A0` is a push (F-331). |
| Register log | The ordered list of hardware register writes (address, value, scan line) that the core appends to `Output` instead of writing hardware; the platform layer replays it. |
| Eyes | A ghost that was eaten (mode bit 6): it returns to the house as a pair of eyes. |
| Player/missile memory | The RAM pages `$2300-$27FF` that GTIA reads the sprite images from: page `$23` the missiles (the player's collision sensors) and the player image, `$24-$27` the four ghosts. |
| Round | One life's play through the maze: it starts with `RoundSetup` (`$8DBB`) and ends with the death sequence or the cleared board. |
| House wait | The number of passes a ghost waits in the house before it leaves (`$A9-$AB`, from a table by level). |
| Resumable frame step | A blocking ROM loop (it waits for the vertical blank inside one call) split at its wait points so that each frame runs one pass of it and returns (ADR-0009). |
| Strobe register | A hardware register whose write has an effect regardless of the value, such as HITCLR (clears the collision registers). |
| Wait point | A place where the ROM polls `FrameWait` until the vertical-blank handler clears it; the port returns there and resumes on the next frame (ADR-0009). |
| Chain (oracle) | A sequence of vectors in which each continues from the ROM's RAM of the previous one, used for routines that run over many frames. |
| Key action | What a key event asks of the frame driver beyond RAM changes: start a new game (`$8497`) or restart everything (`$8391`). |
| Main pass | One run of the main loop's body after the vertical-blank handler has cleared `FrameWait`: the title step or the game step. |
| Coverage table | `docs/function-coverage.md`: each of the 107 functions of the ROM against the C++ function and the vector case that checks it. |
| Hardware model | The platform-side objects that give the core its four hardware reads: `pm::hw::Gtia` (collisions), `pm::hw::Pokey` (RANDOM) and `pm::hw::Hardware` (both, per frame). |
| Poly17 | POKEY's 17-bit polynomial counter, clocked once per machine cycle; RANDOM shows its bits 9 to 16. |
| Divider | One of POKEY's four down-counters that, loaded with AUDF + 1, counts the prescaler's ticks and "fires" at zero; the fires toggle the channel's output. |
| Prescaler | POKEY's clock divider: a 64 kHz tick every 28 machine cycles (15 kHz: every 114). |
| Pure tone | AUDC bits 7-5 = 101: the channel's output toggles at every fire (a square wave); the only mode the game uses. |
| Half colour clock | The unit of the model's picture: 2 per colour clock, 336 per line; the width of a hires pixel. |
| Fine scrolling (HSCROL) | ANTIC's horizontal shift of a display-list line by 0-15 colour clocks, with a wider row fetched; used by the intermission. |
| Frame (video model) | 240 scan lines x 336 half clocks of colour values (`pm::hw::Frame`). |
| Frame driver (`Machine`) | The platform-side object that runs one video frame of the whole machine: firmware vertical blank, the game's handler and pass, display-list interrupts, picture and sound. |
| Mid-pass frame | A frame of the original in which a pass was still running at the vertical blank; its RAM is a half-done state the machine never shows. |
| Console font | The 128 glyphs at `$F800` of the 5200 firmware that the status line is drawn with; built into the port from the user's 5200.rom at build time. |
| `pacman5200` | The port's program: SDL2 window, sound and input around `Machine`. |
| Sound-clocked frames | The program runs a frame whenever less than two frames of sound are queued, so picture and sound cannot drift apart. |
| Timing shadow | A cycle-exact 6502 and a small model of the 5200's processor side (`pm::hw::Shadow`) that runs the original program (cartridge and firmware) beside the core to know when things happen: the cycle of every RANDOM read, whether a pass starts in a frame. `docs/timing-shadow.md`. |
| Window | The part of the shadow's run that belongs to one video frame: from the start of scan line 248 to the start of line 248 of the next frame. |
| Hand-over | The moment the console's firmware jumps to the cartridge's start address (`$8386`): frame 260, line 251. |
| Halted cycle | A machine cycle on which ANTIC owns the bus and the processor waits (display-list, screen, player and missile fetches, refresh) or WSYNC holds it. |
| `bx -n` | An Altirra breakpoint whose commands run without stopping the machine; the captures use it so that they do not delay the scripted key and pokes (F-423). |
| Modernization | The later section of the plan for changes that never replace the original behaviour (D6 CRT filter, D7 fullscreen, settings, recording). |
| Layers | The machine's picture in parts: the playfield alone, and where each sprite is with its colour (`pm::hw::Layers`). |
| Interpolator | Draws pictures between two frames of the machine with the sprites part of the way from where they were; the game does not change (`docs/smooth-motion.md`). |
| FPS Native / Unlocked | The Graphics Options setting: one picture for every update of the game (59.92 a second) or one for every refresh of the display with smoothed sprite motion. |
| Reference (modernization) | The user's Atari 8-bit port PacAtari8Comp, whose modernization features are brought into this project (`docs/modernization-plan.md`). |
| Settings file | `save/settings.ini` in the program's folder: the display mode and the FPS option, kept between runs (`docs/saved-settings.md`). |
| Sound stage | The master volume and mute applied to the samples handed to the speaker, after the game's own sound (`docs/sound-page.md`). |
| Output filter | The Sound page's Off / Soft / Warm: Off the plain samples of the chip model, Soft the chip at four times the rate low-passed at 20 kHz, Warm Soft plus a small speaker's tone (`docs/sound-page.md`). |
| Device in use | The kind of input used last (keyboard, Xbox pad, DualShock 4, DualSense, or another pad): the Controls page opens on it (`docs/controls-page.md`). |
| Place (of a pad) | One of the two positions a gamepad can take: place 1 is player 1's stick, place 2 player 2's (`pads.hpp`). |
| Hold-off | A button or direction held while the menu closes does nothing in the game until it is let go. |
| Rumble | The two motors in a pad: a big low one and a small high one (`haptics.hpp`, `docs/vibration.md`). |
| Light bar | The coloured light of a DualShock 4 or DualSense (`docs/light-bar.md`). |
| Starter | Who pressed the START of the game being played (keyboard or pad); that one is player 1 (`pads.hpp` `route`). |
| Achievement | A goal earned by playing, found by watching the game's state (`docs/achievements.md`). |
| Seal (HMAC-SHA-256) | A check number over a file made with a key; a file changed by hand no longer matches it. |
