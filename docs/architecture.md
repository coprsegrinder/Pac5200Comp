# Target architecture and implementation language (Stages 71-72)

> **The design as decided before the port was written** (Step 37). It was carried out; the risks of section 5 were met by the hardware models and the timing shadow. What is there now: `source-guide.md`.

Tool: `tools/architecture.py` (`--check` 7 properties, `--mutations` 2, `--doc` the module tables, `--probe` the toolchain). Decisions: `docs/decisions/ADR-0006-target-architecture.md` and `ADR-0007-implementation-language.md`. Findings F-303 to F-309, tests T-232 to T-240. This is the start of Phase VIII; no port code is written yet (Stage 74 creates the structure).

## 1. What the earlier phases say about the target
| Fact | Where | Consequence for the design |
|---|---|---|
| One main-loop pass per frame, after the firmware's vertical blank and the game's vertical-blank handler; four or five display-list interrupts inside the frame | F-255, F-263 | The natural unit of the core is **one video frame** |
| The game reads four hardware registers (three collision registers and RANDOM) and writes 55; no other chip, no storage, no protocol | F-269, F-282, F-283, F-288 | The core's whole hardware interface is small: four inputs, one ordered output log |
| The whole game state lives in `$0000-$3FFF` (18 RAM areas: zero page, variables, display list, master and working screens, backups, fonts, score lines, sprite memory) | F-272, F-294, this step | The state is one **16 KB image**, the unit all differential tests already compare |
| Behaviour is checked by replay: the ROM's code in the simulator equals Altirra bit for bit over whole passes; the minimal firmware model equals Altirra on the title screen and after START | F-264, F-290 | Every core function can be tested against the ROM's own routine (the oracle) |
| 107 functions, 6,927 bytes of code; 4,281 bytes of data (fonts, maze, shapes, texts, tables, sounds, streams) | this step | Small enough to translate by hand and read |
| Display-list interrupts change fonts and colours at fixed lines, so the picture depends on register writes **with their scan line** | F-262 | The output must be an ordered register-write log with positions, not a finished picture |
| The collision registers are produced by hardware from the pictured sprites | F-269 | The platform layer must compute them; the system model of Step 35 used zeros (its main gap) |

## 2. Architecture (ADR-0006)
**Core and platform.** A deterministic **core** (no operating-system calls, no allocation, no globals, no floating point, no clock) and a **platform layer** that supplies the console: video (ANTIC and GTIA subset), audio (POKEY subset), input and the ROM file.

```
platform layer (Windows)        core (portable)
  keyboard, pad  ----------->   Input { key, pots }
  video model  --collisions-->  HardwareReads { M1PL, M2PL, M2PF, RANDOM }
  audio model  <--------------  Output { ordered register writes with scan line }
  window, sound device          State { 16 KB RAM image }   <-- read access for the renderer
  ROM file (user's own)  ---->  Rom { 16 KB image, SHA-256 checked }
```
- **`step_frame(State&, const Input&, HardwareReads&, Output&)`** runs one frame: the firmware's vertical-blank contract (frame counter, pots), the game's vertical-blank handler, the main-loop pass, the display-list handlers (their writes logged at their scan lines), and the key handler for each key event. This is exactly the machine of `tools/system.py`, which already reproduces Altirra on the recorded runs (F-290).
- **State as a RAM image.** The state is one `struct Ram` of 16,384 bytes whose named fields lie at their original addresses (`static_assert` on size and offsets), loaded and saved with `memcpy`. Reason: every test the project has compares RAM images with Altirra; a core that keeps the image can be compared after every pass with no translation layer. Later modernisation (Phase XII) may change the representation behind the same interface.
- **Reads of hardware are the only inputs** besides the keypad and the pots. The collision registers and RANDOM are provided by the platform layer through `HardwareReads`; in tests they are replayed from the traced runs, so the core can be tested with exact inputs.
- **Resources stay the user's** (ADR-0001's open point). The core receives the ROM image (hash-checked) and reads its tables through typed accessors (the maze master, fonts, shapes, texts, music, speed and schedule tables) and runs the original decoders for the compressed streams. The repository contains no ROM-derived byte: only offsets and structure. The 4,281 bytes of data are read at run time.
- **Functions are translated one by one** into readable C++ (Stage 77), each checked against the ROM routine in `tools/sim6502.py` on random inputs, as the models of Steps 33-34 were; the frame-level check is `tools/system.py`'s comparison with Altirra.

## 3. Proposed modules (the evidence)
The partition is by **ownership in the call graph**: each module has roots (named from the findings), a function reached from the roots of two or more modules is `common`. The keyboard handler's jump to the restart is a transfer of control, not a call. The result is layered: **no call goes from a lower module to a higher one** (check A-2), so the modules can be written and tested bottom-up. The roles of `common` and of the small leaf routines are still partly unnamed; the partition is a proposal that Stage 74 refines (for example by splitting `common` into video, decoding and score helpers).

| Module | Functions | Bytes | Roots |
|---|---|---|---|
| `interrupts` | 6 | 307 | `$751C`, `$854F`, `$85A2`, `$85CB`, `$85D1`, `$85E5` |
| `main` | 3 | 1009 | `$8497` |
| `boot` | 3 | 280 | `$8386`, `$8391` |
| `frontend` | 3 | 274 | `$8719`, `$9786` |
| `intermission` | 10 | 750 | `$7200` |
| `session` | 12 | 588 | `$8DBB`, `$8E07`, `$8E18`, `$8E34`, `$8A33`, `$8B23`, `$8B45`, `$8D2C` |
| `death` | 1 | 176 | `$8E56` |
| `player` | 4 | 866 | `$7000`, `$9224`, `$917C`, `$8D75` |
| `ghosts` | 20 | 1242 | `$9972`, `$985B`, `$9921`, `$9A06`, `$96AB`, `$96FC`, `$9538`, `$95A8`, `$94F7` |
| `sound` | 7 | 494 | `$73E3`, `$8BB9`, `$8BEC`, `$8C28`, `$8F5F`, `$90C8` |
| `common` | 38 | 941 | (shared by two or more modules) |

| From \ to | interrupts | main | boot | frontend | intermission | session | death | player | ghosts | sound | common |
|---|---|---|---|---|---|---|---|---|---|---|---|
| interrupts |  |  |  |  |  |  |  |  |  |  |  |
| main |  |  |  | 1 | 1 | 7 | 1 | 3 | 9 | 5 | 15 |
| boot |  |  |  |  |  |  |  |  |  |  | 5 |
| frontend |  |  |  |  |  |  |  |  |  |  | 2 |
| intermission |  |  |  |  |  | 1 |  |  |  | 1 | 2 |
| session |  |  |  |  |  |  |  | 1 | 1 |  | 11 |
| death |  |  |  |  |  |  |  |  |  | 1 | 1 |
| player |  |  |  |  |  |  |  |  |  |  | 10 |
| ghosts |  |  |  |  |  |  |  |  |  |  | 13 |
| sound |  |  |  |  |  |  |  |  |  |  | 5 |
| common |  |  |  |  |  |  |  |  |  |  |  |

- `interrupts`: $751C $854F $85A2 $85CB $85D1 $85E5
- `main`: $8497 $87D3 $8D6A
- `boot`: $8386 $8391 $8712
- `frontend`: $8665 $8719 $9786
- `intermission`: $7200 $7411 $741D $744A $744B $746A $746D $7470 $74AC $74F7
- `session`: $8A33 $8B23 $8B45 $8B54 $8D2C $8DBB $8E07 $8E18 $8E34 $8E44 $9117 $98CD
- `death`: $8E56
- `player`: $7000 $8D75 $917C $9224
- `ghosts`: $903F $94F7 $9538 $95A8 $9633 $964E $9667 $966D $9671 $9677 $967B $96AB $96DC $96FC $97B4 $985B $9921 $9972 $99B1 $9A06
- `sound`: $73E3 $8BB9 $8BEC $8C28 $8F5F $8FEA $90C8
- `common`: $8650 $8696 $86A6 $86B2 $86CC $8700 $8702 $8708 $8709 $8CB1 $8D36 $8D63 $8D66 $8D93 $8D99 $8DAB $8DB1 $8DBA $8F5E $903B $905C $90EE $90F1 $90F2 $90FD $9104 $9122 $9140 $915E $920F $9218 $935C $93CF $9502 $9534 $98E3 $99D6 $99E2

Reading the matrix: `main` (the main loop with `GameStep`, `$87D3`) is the orchestrator and calls every game module; `interrupts` call nothing in other modules (they only touch shared variables: the interface variables of F-148); all game modules call down into `common`; nothing in `common` calls up.

## 4. Language and toolchain (ADR-0007)
| Candidate | Installed here | Verdict |
|---|---|---|
| **C++17**, restricted subset (structs, namespaces, `constexpr`, `static_assert`, no exceptions, RTTI, heap or virtual calls in the core) | g++ 14.2 and clang 19.1 (WinLibs), CMake 3.30, Ninja | **Chosen**: portable to the later Windows executable with no new download; `static_assert` and `constexpr` enforce the layout and table sizes at compile time |
| C11 | same compilers | Possible; no namespaces or `constexpr`, layout checks by macros: less readable for Stage 77 |
| Rust | not installed | Needs a download and approval; not needed for a small deterministic core |
| C# | .NET runtimes 3.1, 8.0, 10.0 only, **no SDK** (the plan's "SDK present" is out of date) | Needs a download |
| Java 15 | installed | Packaging a native Windows executable is heavier; no benefit |
| Python | 3.14 | The project's tooling and test oracle; too slow and not the product |

Flags for the core: `-std=c++17 -Wall -Wextra -Werror -pedantic`, later also `-fno-exceptions -fno-rtti`. The probe (check A-7) compiled and ran a test containing the RAM-image struct, `static_assert` on offsets, `memcpy` loading and a `constexpr` table with **both** compilers. It also found a rule: an **anonymous struct inside a union** (the obvious way to give a byte view and named fields) is rejected by clang with `-Werror -pedantic` (`-Wnested-anon-types`); the image is therefore a plain struct, copied with `memcpy`, never a union (F-308).

## 5. Risks and open points
1. **Collisions** must be computed by the platform's video model (sprite and playfield overlap, cleared by `HITCLR` at the right moment); no model exists yet, and the Step 35 comparison stopped before a death. A collision model is the largest piece of new work for equivalence (Stages 76, 86).
2. **RANDOM** is read once per ghost-target update (F-269); the port needs the POKEY polynomial counter or an injected sequence; bit-exact play from the same start needs the counter's state. Not examined yet.
3. **Timing inside the frame** (display-list interrupt positions, `WSYNC`) matters only for the picture; the log with scan lines carries it (F-262, F-263).
4. **Audio** needs a POKEY subset (four channels, pure tone and distortion 5, high-pass and 9-bit poly through `AUDCTL`); no audio capture exists to check it against (F-302).
5. **ROM at run time:** the executable will need the user's ROM file next to it; an alternative (a pack file produced by a tool from the ROM) is possible later without changing the core. To be confirmed at Phase XI.
6. **Windows front end** (window, rendering API, audio device, controller) is deferred to Phase XI; the core API does not depend on it.

## 6. Verification
`python -I tools/architecture.py` (7 properties), `--mutations` (2). See the test log T-232 to T-240.
