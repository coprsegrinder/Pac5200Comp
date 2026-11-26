# Findings log

Status values: **Confirmed**, **Hypothesis**, **Disproven**, **Temporary**.

| ID | Date | Status | Finding | Evidence |
|---|---|---|---|---|
| F-001 | 2026-11-26 | Confirmed | `Pac-Man.a52` is 16,384 bytes | file listing |
| F-002 | 2026-11-26 | Confirmed | SHA-256 `5097B4763EEFD8650781698E36B68BC0C9AE0863916312E6FA4364E4DA104080`; SHA-1 `EE4B3C6F08AA9FDFAB532EEC98136306B6923F75`; MD5 `F1A4D62D9BA965335FA13354A6264623` | `Get-FileHash` |
| F-003 | 2026-11-26 | Confirmed | First 4,096 bytes are all `FF` | byte dump |
| F-004 | 2026-11-26 | Hypothesis | The last bytes form a cartridge header (zeros, then `pacman` padded with `@`, then `58 52 86 83`) | tail dump; unverified against platform documentation |
| F-005 | 2026-11-26 | Hypothesis | The file has no container header (raw 16 KB image) | size is exactly 16 KB; to be verified in Stage 11 |
| F-006 | 2026-11-26 | Confirmed | CRC32 of the ROM is `8873EF51` (also computed independently in Python with `zlib`) | `tools/verify_rom.py` |
| F-007 | 2026-11-26 | Confirmed | Hash values are stable: PowerShell `Get-FileHash` and Python `hashlib` give identical MD5/SHA-1/SHA-256 | Step 2 |
| F-008 | 2026-11-26 | Confirmed | CRC32 `8873EF51` is listed as "Pacman (Atari) (U)", year 1982, Atari, note `A13MIRRORING` in MAME's `a5200.hsi` hash list (MAME 0.228 source as packaged by Debian, CC0 licence) | https://sources.debian.org/src/mame/0.228%2Bdfsg.1-1/hash/a5200.hsi (line 282) |
| F-009 | 2026-11-26 | Confirmed | The same list has a separate, different-CRC entry "Pacman (Atari) (U) [a1] [o1]" (`e7952627`, marked `bad address line 0x2000`). Our ROM is not that variant | same file, line ~671 |
| F-010 | 2026-11-26 | Not verified | SHA-1 and SHA-256 were NOT matched to any external database. The MAME list holds CRC32 only; no No-Intro DAT was obtained. A CRC32 match is moderate evidence only (32-bit, accidental collisions possible) | web searches returned no SHA-1 listing |
| F-011 | 2026-11-26 | Hypothesis | The `A13MIRRORING` note suggests the 16 KB image is handled with address-line mirroring in MAME. This may relate to the 4 KB `FF` block at the start. To be examined in Stages 15-20 | MAME note only; not analysed |
| F-012 | 2026-11-26 | Not verified | Other listings mention several Atari revisions (10/5/82 demo, 6/23/83 final). Which revision this ROM is has not been established | atariprotos.com listing; not confirmed against ROM contents |
| F-013 | 2026-11-26 | Hypothesis | The platform is the Atari 5200 (evidence: `.a52` extension, MAME 5200 database match F-008, folder name, trailing header-like structure F-004). Not yet confirmed by code analysis | `docs/references.md` section 3 |
| F-014 | 2026-11-26 | Confirmed | No full public disassembly of this game was found; no supporting manuals or other revisions are in the project | web searches, `docs/file-inventory.md` |
| F-015 | 2026-11-26 | Not verified | External sources mention revision differences and bugs of the 5200 version (e.g. 5th-key ghost flashing, key bug). Treat as test hints only | `docs/references.md` section 2 |
| F-016 | 2026-11-26 | Not verified | The cartridge header format for the 5200 could not be confirmed from search results; sources describe the Atari 400/800 header | `docs/references.md` section 1 |
| F-017 | 2026-11-26 | Not verified | Candidate tools (cc65, Altirra, MAME, atari800, Ghidra) and their reported properties are listed in `docs/tooling-assessment.md`; none verified or installed | web search results |
| F-018 | 2026-11-26 | Confirmed | Machine has Java 15 only (too old for current Ghidra per search results), Python 3.14, WinLibs GCC/Clang/CMake/Ninja; no assembler, disassembler or emulator | Step 0 inspection |
| F-019 | 2026-11-26 | Confirmed | `5200.rom` supplied by the user: 2,048 bytes, SHA-256 `06B250F1...A6AF`, CRC32 `4248D3E3`, MD5 `281F20EA4320404EC820FB7EC0693B38`, SHA-1 `6AD7A1E8C9FAD486FBEC9498CB48BF5BC3ADC530` | hashes computed in Step 7 |
| F-020 | 2026-11-26 | Confirmed (CRC32, MD5) / Not verified (SHA-1) | CRC32 and MD5 match published values for the original (non-Rev. A) 4-port 5200 BIOS ("5200.rom") per the Altirra firmware-detection list as quoted in an AtariAge thread (https://forums.atariage.com/topic/246939-altirra-270-released/page/9/) and a reference table seen in search; the SHA-1 was not found in any source | web search, Step 7 |
| F-021 | 2026-11-26 | Confirmed | With Altirra 4.40 and its built-in replacement 5200 firmware, the game ROM starts and shows the title screen ("1UP / HIGH SCORE / PAC-MAN / 1 PLAYER GAME / PRESS 1-2 PLAYER ... PRESS START TO PLAY GAME") | window capture, local-only evidence `analysis/evidence/step8-*.png` |
| F-022 | 2026-11-26 | Confirmed (as seen in Altirra) | In Altirra's debugger the ROM is mapped at `$8000-$BFFF`; memory `$BFFA-$BFFF` reads `40 40 58 52 86 83`, identical to the last 6 bytes of the ROM file. If the 5200 reads `$BFFE-$BFFF` as start vector this gives `$8386` (little-endian). This supports F-004 and F-013 but is emulator behaviour, not primary documentation | debugger `db bffa l6` |
| F-023 | 2026-11-26 | Confirmed | Setting `"Kernel path"` in Altirra's profile does not load a firmware file; Altirra requires firmware to be registered via its Firmware Images dialog | test: `db f800 l20` showed all `FF` and a black screen |
| F-024 | 2026-11-26 | Hypothesis | With the 5200 firmware not loaded, the CPU reset vector read was `$FFFC` and the screen stayed black: consistent with the cartridge not being started without firmware, i.e. the game depends on the firmware to start | one observation, not analysed |
| F-025 | 2026-11-26 | Confirmed | With the user's `5200.rom` registered, Altirra's emulated memory at `$F800-$F80F` and `$FFF0-$FFFF` matches the file's bytes (so the firmware occupies `$F800-$FFFF`, 2 KB) | debugger vs. file bytes |
| F-026 | 2026-11-26 | Confirmed | The game starts to the same title screen with the real firmware as with Altirra's replacement. With no firmware loaded it did not start (F-023/F-024), so a working firmware is required | window captures |
| F-027 | 2026-11-26 | Confirmed | `Pac-Man.a52` is a raw 16,384-byte image with no container header (no `CART` magic; size exactly 2^14) | `tools/analyze_rom_layout.py`; resolves F-005 |
| F-028 | 2026-11-26 | Confirmed | Last 24 bytes = cartridge header: 20-byte title (decodes to `PACMAN`) at `$BFE8`, 2-byte year (`58 52` -> "82") at `$BFFC`, entry vector `$8386` at `$BFFE`. Firmware reads exactly these locations; matches cc65 documentation | firmware reading (`analysis/step9/`), cc65 `atari5200.html`; resolves F-004 |
| F-029 | 2026-11-26 | Confirmed (emulator-observed) | The image behaves as two 8 KB chips: file `0x0000-0x1FFF` at `$4000-$5FFF` (mirror `$6000-$7FFF`), file `0x2000-0x3FFF` at `$8000-$9FFF` (mirror `$A000-$BFFF`). Entry `$8386` = file `0x2386`. A linear mapping at `$8000` would put the entry inside FF data | Altirra debugger dumps; not from a hardware manual |
| F-030 | 2026-11-26 | Confirmed | File `0x0000-0x0FFF` is FF (unused); zero runs at `0x11A3-0x11FF`, `0x193A-0x1C0E`, `0x3F58-0x3FE7` | analysis tool |
| F-031 | 2026-11-26 | Confirmed | Entry code at file `0x2386` begins with plausible 6502 code that writes `$D40E` (ANTIC NMI enable) | bytes read; instructions decoded by `da65` |
| F-032 | 2026-11-26 | Confirmed | Firmware (`5200.rom`) logic at `$FD28`/`$FE6B`: tests `$BFFD` for `$FF` (diagnostic cart, direct jump through `$BFFE`), otherwise copies title/year to screen memory and jumps through `$BFFE` | `da65` disassembly of the firmware, local only |
| F-033 | 2026-11-26 | Hypothesis | MAME's `A13MIRRORING` note describes this chip mirroring (unverified against MAME source) | consistency only |
