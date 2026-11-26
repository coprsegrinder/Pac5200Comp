# CPU and instruction set (Stages 13 and 14)

Method: `tools/trace_opcodes.py` traces the program from its entry point, decodes every reached instruction with its own table of the
151 documented NMOS 6502 opcodes, and reports anything outside that table. An independent decoder (`da65` in `6502` mode) re-decodes
the same bytes as a cross-check. Run: `python -I tools/trace_opcodes.py --crosscheck --firmware 5200.rom`.

## Result (Confirmed for the code reached so far)
- **The program uses the documented NMOS 6502 instruction set and nothing else.** In 3,369 reached instructions (6,927 bytes = 42.3% of the file, 57.4% of its non-erased bytes; revised from 3,360 / 6,907 in Step 11, see F-049) there are
  95 distinct opcodes (of the 151 documented), 49 mnemonics, **no undocumented opcodes, no 65C02-only opcodes, no BRK, no overlapping instructions, no flow into erased data** (F-034).
- `da65` agrees on every one of the 13 contiguous code spans: same instruction count, no `.byte` fallback (F-035). The tool also flags planted
  65C02/undocumented opcodes in test copies (T-022).
- The firmware (`5200.rom`) shows the same: 199 instructions reached from its three vectors (limited by indirect jumps), documented NMOS opcodes only (F-037).
- **Conclusion:** the processor is a MOS 6502-family part (NMOS, not a 65C02). Public sources say the platform uses a MOS 6502C at 1.79 MHz (not a 65C02), 16 KB RAM,
  with ANTIC, GTIA and POKEY chips (F-040: https://en.wikipedia.org/wiki/Atari_5200, https://giantbomb.com/wiki/Platforms/Atari_5200; class C sources, consistent with the evidence, no hardware manual consulted).

## What "reached" means, and the limits
The tracer follows jumps, calls and branches. It starts at the entry vector `$8386` and at handler addresses that the reached code stores into the console's RAM vector area
`$0200-$021F` (rule: `LDA #imm` then `STA abs` pairs). Those addresses are `$751C` (mirror of `$551C`), `$854F`, `$85A2`, `$85D1`, `$85E5` (F-036, extended by F-043: `$85D1` was added in Step 11).
The firmware dispatches through those RAM vectors (`JMP ($0200)`, `JMP ($0202)`, `JMP ($0206)` at `$FC00`, `$FCAC`, `$FCAF`), which supports, but does not yet prove,
that they are handler addresses (proof: dynamic tracing, Stage 53).
Not reached: about 42.6% of non-erased bytes. That is data (tables, graphics, text) and any code reached only through computed addresses or handlers not detected by the rule.
So the statement above is **proven for the reached code only**; the full-file claim will be settled by the complete disassembly (Stages 27-29) and by execution traces (Stage 53).

## Observations relevant to later stages
- **Decimal mode is used** (`SED` at `$9360`, followed by `ADC`; F-038). The NMOS 6502 has well-known quirks in decimal arithmetic (flag results). A faithful port must reproduce NMOS decimal behaviour (risk R-1, to be handled in Stage 76).
- **Hardware use:** reached code accesses `$C000-$C0FF` (42 times, the graphics chip GTIA's range), `$D400-$D4FF` (27, ANTIC) and `$E800-$E8FF` (42, POKEY); the full per-register list is in `docs/hardware-dependencies.md` (F-041). This matches the platform's documented hardware layout and strongly supports the platform hypothesis (F-013).
- **No use of firmware subroutines:** reached code makes no `JSR`/`JMP` into the firmware area and does not read `$F800-$FFFF` (F-039). The firmware's role seen so far: start-up, title banner, and interrupt dispatch via the RAM vectors.
- 56 of the 151 documented opcodes never appear in reached code; that is normal.

## Open questions
- Is any code outside the reached set using undocumented opcodes? (Disassembly + dynamic trace.)
- Does the game switch decimal mode off safely before interrupts that use ADC/SBC? (Control-flow analysis, Phase IV.)
