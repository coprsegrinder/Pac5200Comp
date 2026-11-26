# ADR-0004: Conventions of the reconstructed source

- **Status:** Accepted with Step 17 (user approval of the step); open to revision if later evidence requires it.
- **Context:** The reassemblable source must rebuild the exact ROM (the bit-exact gate). Earlier documents (Steps 9-16) described the ROM as "two 8 KB chips" with canonical addresses `$4000-$5FFF` and `$8000-$9FFF`. While generating the disassembly it became clear that the program itself addresses the image only through `$6000-$9FFF`: of its absolute references into cartridge space, 244 are in `$8000-$9FFF`, 57 in `$6000-$7FFF`, and none in the aliases `$4000-$5FFF` or `$A000-$BFFF` (F-097). Code of the first 8 KB executes at `$7000-$7FFF` addresses.
- **Decisions:**
  1. **Program addresses.** The source uses the program's own linear address window: file offset + `$6000` (`$6000-$9FFF`), in a single 16 KB segment (`ROM`, ld65 memory area at `$6000`).
  2. **Alias rule.** Documents written before Step 17 give first-8-KB addresses as `$4000-$5FFF`; add `$2000` to get the program address (second 8 KB: identical). New documents state program addresses (and the old alias in brackets when it helps). The memory-model description in `docs/rom-layout.md` is refined, not replaced.
  3. **Labels.** Named after their program address (`L7200`, `L8386`). Inferred names replace them in Stage 30 and later, each marked `inferred`.
  4. **Instruction forms.** Mnemonics in lower case; the `a:` prefix forces absolute mode where the original uses an absolute-mode instruction with a zero-page operand (six `,Y` instructions, which have no zero-page form anyway). The assembler otherwise chooses zero-page forms (the original always did, F-053).
  5. **Data and fills.** Data as `.byte` rows of 16; runs of 00/FF as `.res n, value`; both split at labels. Each region begins with a comment giving class, file offsets, program and document addresses, status and evidence.
  6. **Derived material.** The source and its build output live in the git-ignored `src/reconstruction/` and `build/` (ADR-0001). The committed deliverables are the generator (`tools/gen_disasm.py`), the gate (`tools/build_reconstruction.py`) and the documentation. The gate must pass at the end of every step.
- **Consequences:** No `+$2000` expressions are needed (zero such operands exist). The source reads like the original program. Documentation needs the alias rule in section 2 until older documents are revised.
- **Verification:** The reassembled file is byte-identical to the ROM (T-057); the gate rejects modified sources (T-058).
