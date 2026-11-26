# Project conventions

## Workflow
One step at a time. Each step ends with a report (template: `docs/templates/step-report.md`) saved as
`docs/step-reports/step-NNN.md`, a commit, and a stop until the user approves. Steps are numbered consecutively
(Step N), independent of the 100 stage numbers; each step names the stage(s) it serves.

## Status vocabulary (findings, tests, claims)
- **Confirmed**: backed by evidence recorded in the log.
- **Hypothesis**: plausible, not yet verified.
- **Not verified**: reported by an external source or not yet checked.
- **Disproven**: shown wrong. Keep the entry; never delete it.
- **Temporary**: a stopgap that must be replaced; state by what.
Original-ROM facts are never stated as Confirmed without evidence (hash, dump, trace, or documentation).

## IDs
Findings `F-nnn` (`docs/findings-log.md`), decisions `ADR-nnnn` (`docs/decisions/`), tests `T-nnn`
(`docs/test-log.md`), known issues `K-nnn` (`docs/known-issues.md`, created when first needed).
IDs are never reused.

## Commits
One commit per verified step, message `Step N: <summary>`. Attribution line as configured. Identity:
`coprsegrinder` (no-reply address, repo-local). No push or release without explicit approval; the repository stays private.

## Copyright (ADR-0001)
Never commit the ROM or anything derived from it (disassembly, extracted assets, traces). Those live in the ignored
folders `analysis/`, `src/reconstruction/`, `assets/`, `extracted/`, `traces/`. Before every commit, check
`git status` and the staged file list.

## Addresses
The program sees the ROM at `$6000-$9FFF` (file offset + `$6000`). Documents written before Step 17 give the first 8 KB as `$4000-$5FFF` (a hardware alias): add `$2000` to get the program address (second 8 KB identical). New documents and the reconstruction use program addresses. See ADR-0004 and F-097.

## The bit-exact gate
After every step: `python -I tools/build_reconstruction.py` must print `RESULT: PASS (byte-identical)`.

## Code and tools
- Tools in `tools/`, Python 3, run with `python -I` (isolated mode). Deterministic output; exit code 0 = pass.
- Tools must take ROM paths as arguments and default to the project-root ROM; they never modify the ROM.
- Addresses are written in hexadecimal with a `$` prefix in prose (e.g. `$8000`), uppercase digits.
- Names given to code and data in the reconstruction are *inferred*. Each is marked `inferred` until supported by evidence.
- Text files use UTF-8 and LF line endings (`.gitattributes`).

## Naming
Documents: lowercase-with-hyphens. Step reports: `step-NNN.md`. ADRs: `ADR-NNNN-short-title.md`.

## Where things go
See `README.md` layout table. Temporary files go to the session scratchpad, never into the project.
