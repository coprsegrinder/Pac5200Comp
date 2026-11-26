# Step 5 report: Workspace conventions and documentation scaffolding (Stage 9, remainder)

- **Step completed:** Project conventions, step-report template, test log, glossary, `.gitattributes`.
- **Approach:** Wrote the documents; tested that the line-ending rule removes git warnings; back-filled tests T-001..T-004 from Steps 1-3.
- **Findings:** `core.autocrlf=true` on this machine caused CRLF warnings. `.gitattributes` (`* text=auto eol=lf`) resolves them. ROM-like files are marked binary.
- **Files affected:** Created `.gitattributes`, `docs/conventions.md`, `docs/glossary.md`, `docs/test-log.md`, `docs/templates/step-report.md`, this report. Updated `docs/file-inventory.md`, `docs/progress.md`.
- **Verification:** `git add` produced no line-ending warnings; ROM fingerprint check passes (T-005); tree clean after commit.
- **Results:** Passed.
- **Outstanding issues:** None new.
- **Proposed next step:** Step 6 (Stage 10, part 1): assess which analysis tools are needed and propose specific choices (no installs) for approval.
