# Installed tools (reproducibility record)

Third-party binaries are NOT committed (`tools/external/` is git-ignored). To reproduce, download the exact file below,
check its SHA-256, and extract it to the stated folder.

## cc65 (assembler ca65, linker ld65, disassembler da65 and others)
| Item | Value |
|---|---|
| Version reported | `ca65/ld65/da65 V2.19 - Git 2fa92f9` (snapshot build, not an official numbered release) |
| Download page | https://cc65.github.io/ (links to the SourceForge snapshot area) |
| File | `cc65-snapshot-win64.zip`, 29,397,862 bytes (downloaded 2026-11-26) |
| URL used | https://sourceforge.net/projects/cc65/files/cc65-snapshot-win64.zip/download |
| SHA-256 | `f90f804b881862353e22aa640499ade3f091d442cdddd9fdc9410a3d1ccbf468` |
| Extracted to | `tools/external/cc65/` (748 zip entries, 733 files, no unsafe paths; binaries in `bin/`) |
| Licence | zlib, per the project's GitHub licence record (https://api.github.com/repos/cc65/cc65/license). The zip itself contains no licence file |
| Atari 5200 support | `cfg/atari5200.cfg` and `target/` present in the package |
| Verification | `python -I tools/selftest_cc65.py`: assemble, link to a 16 KB image, disassemble, reassemble: identical (T-009) |
| Caveat | Snapshot builds change over time: always compare against the SHA-256 above. Not an official release |

## Not yet installed
Altirra (emulator): next installation step. Python 3.14, git, GitHub CLI, GCC/Clang/CMake/Ninja pre-existed (Step 0).

## Console firmware (not a tool, local only)
`5200.rom` in the project root. See `docs/file-inventory.md`, findings F-019/F-020 and ADR-0003.
