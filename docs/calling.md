# Function calls, parameters and return values (Stages 36, 37 and 38)

Tools: `python -I tools/calling.py` (analysis and report; `--show ADDR` prints one signature; `--validate` runs the dynamic soundness test), `tools/effects.py` (what each instruction reads and writes) and `tools/sim6502.py` (a small 6502 simulator). Inputs: the function partition of Step 21 (`docs/functions-and-loops.md`). The per-function table `calling.csv` is derived material and stays local; a one-line **signature comment** is generated above every function in the reconstructed source. Addresses are program addresses (ADR-0004). Static analysis of the reached code (107 functions).

## 1. Method
- **Effects model** (`tools/effects.py`): for every documented 6502 instruction the registers (A, X, Y), flags (C, Z, N, V) and memory it reads, must-writes (exact addresses, which kill earlier values) and may-writes (indexed arrays, pointers, hardware). D, I and the stack are not modelled.
- **Parameters** of a function = what it needs from its caller: registers, flags and memory locations that are read before being written on some path, plus whatever is needed to compute the results its callers use. Computed by backward liveness over each function's graph with call summaries (calls use the callee's needs and kills; jumps and fall-through into another function use that function's needs). Values that merely pass through untouched are not parameters.
- **Return values** of a function = registers and flags that the function (or its callees) may change **and** that some caller uses afterwards before overwriting them (whole-program liveness; context-insensitive, so a result used by only one of several callers counts as a result: an upper bound). Registers it never changes are *preserved*.
- **Memory:** exact RAM addresses (`$0033`), zero-page and RAM arrays (indexed access), data through zero-page pointers (`(InPtr),Y`) and hardware registers are tracked separately; names follow `docs/symbols.md`.

## 2. Calls (Stage 36)
| | |
|---|---|
| Call sites | 135, to 80 distinct functions (115 distinct caller/callee pairs) |
| Fan-in | at most 5 callers per function; 53 functions are called from one function only |
| Fan-out | at most 28 callees (`$87D3`); 79 of 107 functions call nothing (leaf functions) |
| Recursion | **none** (no cycle through `JSR` calls) |
| Loops through several function entries | 2 cycles over 5 functions (`$9667`, `$966D`, `$9671`, `$9677`, `$967B`): jumps between entries of the `$9633-$99B1` family, a state machine built from jumps |
| Most-called | `$90F2` (8 calls; a sound helper: no inputs, returns A and Y, writes `AUDF1`), `StreamStore` `$8709` (6), `$98E3` (4), `StreamAdvance` `$8702` (4), `$93CF`, `$744B`, `$741D`, `$8DBB` (3 each) |
**Execution contexts (F-132, F-133).** The vertical-blank handler and the three display-list handlers make no calls. The **keyboard handler** proper (22 blocks, 107 bytes) makes no calls either: it stores the key, decides, and then *jumps* to the restart points `$8391` or `$8497` or to the shared exit `$85CB`. So a key event is handled by abandoning the interrupted main-flow code and restarting at a fixed point in start-up (the stack pointer is reset by `TXS` on that path and in every main-loop pass, which discards the interrupted frames; Hypothesis, to be confirmed by tracing in Phase VI). The main flow reaches 101 functions; **no function is reachable both from the main flow and from the keyboard handler's own code**, so there is no function-level re-entrancy. Data shared with the handlers (the frame flag, `DliStep`, `VblCount`, the colour variables, `KeyCode`) remains to be analysed in Phase V.

## 3. Parameters (Stage 37)
- **Register parameters:** 44 of 107 functions need at least one register from the caller; 63 need none. Needs: `X` alone 24, `A` alone 4, `Y` alone 4, `A,X` 6, `A,X,Y` 4, `A,Y` 1, `X,Y` 1. **No function consumes a flag** (carry etc.) as an input (F-134).
- **Global inputs:** 72 functions read zero-page or RAM variables set elsewhere; 17 are pure register functions. The most widely needed variables are `$0033` (23 functions), `$008C` (19), `$00DE` (14), `$0067` and `$006C` (11 each), `$0071` and parts of the missile page (10 each). They are the first candidates for naming in Stage 41.
- **Pointers and arrays:** 24 functions take data through zero-page pointers or indexed arrays (the stream decoders use `InPtr`/`OutPtr`).
- **How arguments are prepared (F-140, Hypothesis):** there is no uniform calling convention. Only 23 of the 135 call sites load an immediate into A, X or Y within two instructions before the call (11 `LDX #`, 11 `LDA #`, 1 `LDY #`); of the 40 call sites to X-taking functions, 10 load X that way. Typically X selects a record or object (for example the main loop calls `$8B23` with X = `$2A` and `$47`) and the rest of the data travels in zero page.

## 4. Return values (Stage 38)
- **Results in registers:** 77 functions return nothing in a register that a caller uses; 20 return X, 4 return A, 2 return A and X, 1 returns A and Y, 2 return a result in N and Y, 1 returns a result in Z (`$93CF`, a yes/no result). **No function returns a result in the carry flag** (F-135).
- **Preserved registers (never changed, including by callees):** A, X and Y in 15 functions; X alone 14, Y alone 13, X and Y 7, A and Y 1; 57 functions change all three.
- **Side effects:** 37 functions write hardware registers; most results are delivered as changes to memory, not in registers.
- **Known routines agree with their signatures (F-136):** `StreamReadAdvance` `$8700` needs Y, reads `InPtr` and `(InPtr),Y`, returns A, writes `InPtr`; `StreamAdvance` `$8702` only changes `InPtr`; `StreamStore` `$8709` needs A and Y and writes through `OutPtr`; `StreamHighNibble` `$8712` needs Y and returns A (clobbering only C, N, Z). These match the code and the decoder description (F-084).

## 5. Verification
1. **Dynamic soundness test** (`python -I tools/calling.py --validate`, T-094): the 6502 simulator runs each function (100 eligible: all except the 6 roots and the one function using decimal mode) with random registers, flags and RAM, perturbs each input one at a time and records which perturbations change the observable results. **93 functions were simulated** (7 skipped because they loop forever on a frame flag in every trial); **536 dynamic dependencies were observed and every one lies inside the static inputs; every observed change of a register, flag or RAM byte lies inside the static outputs/writes** (F-137). Hardware reads count as an input (`hw`) that must be accounted for by a static hardware or pointer read.
2. **The test has teeth** (T-095): three deliberately weakened claims (Y removed from the inputs of `$8700`, its memory inputs removed, claiming it changes no register) are each detected.
3. **It found a real bug** (T-093): the first version ignored the needs of a function entered by *falling through* from the previous function (not only by jumping); the simulator exposed this at `$9633` and the analysis was fixed (F-138).
4. **The simulator itself is tested** (T-092): running the ROM's own decoder routines in the simulator reproduces all three streams exactly as my independent Python decoders did (808, 160 and 920 bytes, 12,902, 2,626 and 10,084 simulated instructions), and 4,000 random binary `ADC`/`SBC` operations agree with Python arithmetic (F-139).
5. **Source comments:** 107 generated signature comments (one per function) were added; the bit-exact gate still passes (T-096).

## 6. Limits and open questions
1. The analysis is context-insensitive and static: a parameter is "needed" if any path needs it; a result is a result if any caller uses it. The dynamic test checks that nothing is missed, not that nothing is superfluous (the static sets can be larger than the true ones).
2. The one function using decimal mode and the six roots are not simulated; hardware behaviour is modelled only as a random value, so hardware-dependent results are checked for being accounted for, not for their meaning.
3. Memory parameters are exact addresses or arrays; their meaning (what `$0033` or `$008C` hold) is Stage 41 and Phase V. Data shared with interrupt handlers needs the interrupt scheduling model (Phase VI).
4. The calling conventions are descriptive, not a design of the original programmers; the reconstruction keeps the original conventions.
