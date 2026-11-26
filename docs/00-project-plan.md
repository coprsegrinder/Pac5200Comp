# Project plan (approved baseline, 2026-11-26)

## Materials at start
- `Pac-Man.a52`, 16,384 bytes. Hashes in `findings-log.md` (F-002).
- `Decompilation steps.txt`: 100 stages in 10 phases (master checklist).

## Environment at start
Git 2.56, GitHub CLI (logged in as `coprsegrinder`), Python 3.14, GCC/Clang/CMake/Ninja (WinLibs), .NET SDK,
Java 15, VS Code, winget. Not present: disassembler, emulator, debugger, assembler, Visual Studio `cl`.
Machine: i5-12400F, 32 GB RAM, about 200 GB free on F:.

## Evaluation of the supplied methodology
Sound generic framework. Adaptations:
1. Stages that may not apply to a small self-contained ROM (e.g. 18, 45, 59, 68) are evaluated and recorded as
   "not applicable, because X" with evidence, never skipped silently.
2. Added gate: bit-exact rebuild (reassembled ROM SHA-256 equals the original).
3. Added: emulator differential testing (original vs. port, frame-by-frame state comparison).
4. Added phases: XI native Windows port, XII modernization, XIII private repository and release.
5. Added: copyright handling (ADR-0001) and explicit archival.

## Approach
Two deliverables: (A) reassemblable annotated source that rebuilds the exact ROM (local only);
(B) portable reimplementation as the basis of the Windows executable. Architecture of B decided at Stage 71.

## Phases
I-III (1-30) definition, acquisition, platform analysis, disassembly. IV-VII (31-70) control flow, data,
dynamic analysis, resources. VIII-IX (71-90) reconstruction and testing. X (91-100) documentation and
preservation. XI native Windows port. XII modernization (plan approved first). XIII private repo and release.
Each stage is split into small steps; every step ends with a report and waits for explicit approval.

## Layout
See `README.md`.

## Testing strategy
1. Bit-exact rebuild (automated, rerun after every change). 2. Rerun all earlier tests after every step.
3. Emulator ground truth with scripted input. 4. Differential testing original vs. port.
5. Unit tests of individual routines. 6. Manual tests by the user with beginner instructions.
7. A step counts as verified only when its stated check passes, with the evidence included in the report.

## Risks
Emulator accuracy and possible need for a system firmware ROM (ask before downloading anything);
cycle-timing-critical hardware use; code and data mixed or self-modifying; hardware I/O modelling for the port;
no original symbols (all names inferred and labelled so); copyright handling.

## Documentation
`docs/`: this plan, ADRs, findings log (Confirmed/Hypothesis/Disproven/Temporary), per-step reports, progress table,
test log (to be created), glossary (to be created), known issues, changelog.
