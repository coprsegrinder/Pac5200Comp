# ADR-0013: The private repository and what a release may hold

- **Status:** Accepted (user decisions of Step 81, 2026-12-08)
- **Context:** Phase XIII. Before the first push every commit was searched for bytes of the cartridge and the firmware (`tools/check_publish.py`). No ROM file was in any of them; short runs of bytes were quoted in three documents and two tools, and the screenshot of the game (K-010) was in the commits of Steps 59 to 78. Separately, the built program holds the whole firmware (K-001).
- **Decisions:**
  1. The repository is `coprsegrinder/Pac5200Comp`, private (ADR-0001 decision 4 is unchanged).
  2. The history was rewritten before the first push: the quoted bytes and the screenshot are in no commit. The two tools compare SHA-256 digests where they held the bytes.
  3. The program will read `5200.rom` when it starts, as it reads `Pac-Man.a52`, and the build will embed no firmware byte. This replaces ADR-0010 decision 2 and ADR-0011 decision 2; carried out in Step 82: the file is taken from the folder of the cartridge image or from `--firmware`, only its known SHA-256 is accepted, and a missing or wrong file is said in a message box.
- **Consequences:** Commit names from Step 8 onwards changed; the documents that name a commit give the new name. The history as it was is in `archive/history-before-step-81.bundle` (local only), and the archive of Step 80 is named after the old commit `7530d90`. `check_publish.py` is run before every push.
- **Alternatives considered:** push the history as it was; push one new commit without history (both rejected by the user).
- **At the closing (Step 85):** the release package stays local and is not published. The history from before Step 81 is kept as a bundle in the local `archive/` folder, never pushed. The local copies of what the repository holds or can rebuild are removed from the owner's project folder; the ROM files, the analysis, the downloaded tools and the archive stay there.
