# Test log

Record every test. Never delete or edit a past result; add a new row for re-runs. Type: A = automated, M = manual (user).

| ID | Date | Step | Type | Test | Expected | Actual | Status | Method / evidence |
|---|---|---|---|---|---|---|---|---|
| T-001 | 2026-11-26 | 2 | A | ROM matches recorded size, CRC32, MD5, SHA-1, SHA-256 | all PASS, exit 0 | all PASS, exit 0 | Pass | `python -I tools/verify_rom.py` |
| T-002 | 2026-11-26 | 2 | A | Verifier detects a modified ROM (1 byte changed in a temp copy) | FAIL on hashes, exit 1 | FAIL on crc32/md5/sha1/sha256, exit 1 | Pass | negative test, temp copy deleted |
| T-003 | 2026-11-26 | 3 | A | Every file on disk appears in the file inventory; originals match recorded size/SHA-256 | none missing | none missing, both match | Pass | script, see step-003 |
| T-004 | 2026-11-26 | 1 | A | ROM and derived-material folders are git-ignored; no `.a52` in the git index | ignored; count 0 | ignored; count 0 | Pass | `git check-ignore`, `git ls-files` |
| T-005 | 2026-11-26 | 5 | A | ROM fingerprint regression check | all PASS | all PASS | Pass | `python -I tools/verify_rom.py` |
| T-006 | 2026-11-26 | 6 | A | ROM fingerprint regression check | all PASS | all PASS | Pass | `python -I tools/verify_rom.py` |
| T-007 | 2026-11-26 | 7 | A | Firmware `5200.rom` is git-ignored and not tracked | ignored; count 0 | ignored by `*.rom`; count 0 | Pass | `git check-ignore -v`, `git ls-files` |
| T-008 | 2026-11-26 | 7 | A | ROM fingerprint regression check | all PASS | all PASS | Pass | `python -I tools/verify_rom.py` |
| T-009 | 2026-11-26 | 7 | A | cc65 self-test: assemble, link (16 KB), disassemble, reassemble gives identical bytes | PASS, exit 0 | PASS, exit 0 | Pass | `python -I tools/selftest_cc65.py` |
| T-010 | 2026-11-26 | 8 | M/A | Game ROM starts in Altirra 4.40 (profile 5200, replacement firmware) | title screen appears | title screen appeared (captured) | Pass | window capture; user visual check not yet done |
| T-011 | 2026-11-26 | 8 | A | Altirra debugger starts from command line and executes `/debugcmd` commands | memory dump shown | dump shown in Console | Pass | `/debug /debugcmd:"db bffa l6"` |
| T-012 | 2026-11-26 | 8 | A | `5200.rom` loads via `Kernel path` in profile | firmware active | NOT loaded (`$F800` all FF, black screen) | **Fail (method rejected)** | debugger; documented as F-023; real firmware must be added through the Firmware dialog |
| T-013 | 2026-11-26 | 8 | A | ROM fingerprint regression check | all PASS | all PASS | Pass | `python -I tools/verify_rom.py` |
| T-014 | 2026-11-26 | 8 | M+A | After the user registered `5200.rom`: emulated memory `$F800-$F80F` and `$FFF0-$FFFF` equal the bytes of `5200.rom` (offsets 0x00 and 0x7F0) | identical bytes | identical (32 bytes read; not quoted here) | Pass | debugger `db f800 l20`, `db fff0 l10`; file bytes read separately |
| T-015 | 2026-11-26 | 8 | A | Game starts to the title screen with the real firmware active | title screen | title screen identical to the replacement-firmware run | Pass | window capture; user visual check not yet done |

**Regression rule:** T-001 is re-run at the end of every step.
