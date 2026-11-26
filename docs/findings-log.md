# Findings log

Status values: **Confirmed**, **Hypothesis**, **Disproven**, **Temporary**.

| ID | Date | Status | Finding | Evidence |
|---|---|---|---|---|
| F-001 | 2026-11-26 | Confirmed | `Pac-Man.a52` is 16,384 bytes | file listing |
| F-002 | 2026-11-26 | Confirmed | SHA-256 `5097B4763EEFD8650781698E36B68BC0C9AE0863916312E6FA4364E4DA104080`; SHA-1 `EE4B3C6F08AA9FDFAB532EEC98136306B6923F75`; MD5 `F1A4D62D9BA965335FA13354A6264623` | `Get-FileHash` |
| F-003 | 2026-11-26 | Confirmed | First 4,096 bytes are all `FF` | byte dump |
| F-004 | 2026-11-26 | Hypothesis | The last bytes form a cartridge header (zeros, then `pacman` padded with `@`, then `58 52 86 83`) | tail dump; unverified against platform documentation |
| F-005 | 2026-11-26 | Hypothesis | The file has no container header (raw 16 KB image) | size is exactly 16 KB; to be verified in Stage 11 |
| F-006 | 2026-11-26 | Not yet checked | Checksums not yet compared with any public known-good database | planned for Stage 7 |
