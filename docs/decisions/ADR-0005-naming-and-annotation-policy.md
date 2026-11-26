# ADR-0005: Naming and annotation policy

- **Status:** Accepted with Step 19 (user approval of the step); names may be revised as evidence improves.
- **Context:** The ROM has no symbols. The reconstruction needs readable names, but a wrong name misleads. Stage 30 adds the first annotations.
- **Decisions:**
  1. **Every name is inferred.** No name comes from the original source. The generated source says so in its header, and `docs/symbols.md` lists every name with its evidence.
  2. **Evidence rule.** A name is added only when direct evidence supports it: the platform's documented register names (cc65 headers), the firmware's own behaviour, a decoded data format, or an unambiguous use in the code (e.g. a flag that main code sets and an interrupt clears). Weak guesses stay as address labels (`L7200`). Unknown zero-page variables stay numeric until a later stage (41-43) has evidence.
  3. **Style.** Hardware and console names keep their cc65 spelling (UPPER_CASE). Game-specific names are `CamelCase` (code, data) with area names for RAM (`ScreenBuf`, `RamFontA`). Strings are named after their text (`Str_High_Score`). Unnamed addresses keep `Lxxxx` (program address).
  4. **No semantic claims beyond the evidence.** Names describe what is shown (e.g. `DliHandler_854F` for a handler whose purpose is not yet analysed), not intended meaning.
  5. **Renaming.** A name that proves wrong is renamed in `tools/annotations.py`; the finding that corrects it is added to the log and the old log entries stay unchanged.
  6. **Comments.** Generated, not hand-edited: region headers carry class, offsets, status and evidence; constants stored to hardware registers are decoded (e.g. `NMIEN: display-list interrupt+vertical-blank interrupt`); display-list entries, strings and sound records carry their decoding. Bytes never change: the bit-exact gate must pass.
  7. **Where the names live.** `tools/annotations.py` (committed: names are the project's own analysis, not ROM content) and the generator `tools/gen_disasm.py`; the generated source stays local (ADR-0001).
- **Consequences:** The source gets more readable step by step without any risk to the bit-exact result; the symbol table doubles as documentation.
