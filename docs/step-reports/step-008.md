# Step 8 report: Altirra installation (Stage 10, part 3): PARTIALLY COMPLETE

- **Step completed:** Altirra 4.40 downloaded, hash-recorded, installed locally, verified to run the game and its debugger. Registering the user-supplied firmware is NOT complete.
- **Approach:** Official download from virtualdub.org; zip safety check; extracted to the ignored `tools/external/altirra/`; launched with `/portable`; window captured with a window-only capture (not full-screen); debugger driven with `/debug` and `/debugcmd`.
- **Findings:** F-021 to F-024. Notable: ROM mapped at `$8000-$BFFF` with `$BFFA-$BFFF = 40 40 58 52 86 83`; without firmware the game does not start.
- **Incident:** My first screenshot captured the user's entire desktop instead of just Altirra. It contained personal browser content. I deleted that file immediately and switched to a window-only capture script. Nothing was stored or sent anywhere.
- **Files affected:** Updated `docs/tooling.md`, findings, test log, inventory, progress. Created this report. Local only (ignored): `tools/external/altirra/` (including generated `Altirra.ini`), `analysis/evidence/` (2 captures).
- **Verification:** T-010, T-011, T-013 pass; T-012 records the failed `Kernel path` method.
- **Results:** Game verified to run on Altirra's replacement firmware; real firmware not yet active.
- **Outstanding issues:** Register `5200.rom` in Altirra's Firmware Images dialog. Automating that dialog failed (its controls are not exposed to automation). Options in the chat report.
