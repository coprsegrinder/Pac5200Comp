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

**Regression rule:** T-001 is re-run at the end of every step.
