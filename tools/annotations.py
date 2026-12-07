#!/usr/bin/env python3
"""Stage 30: names and comments for the reconstructed source (the annotation layer used by tools/gen_disasm.py).

Every name here is INFERRED by analysis (docs/symbols.md); none comes from the original source. Hardware register names and the
console's zero-page/RAM-vector names follow cc65's Atari 5200 headers (class B documentation); game-specific names rest on the
evidence cited next to them (finding numbers refer to docs/findings-log.md).

Run `python -I tools/annotations.py --check` to validate the tables, `--doc` to print the markdown symbol table (docs/symbols.md).
"""
import re
import sys

# ---------------------------------------------------------------- hardware registers (cc65 _gtia.h, _antic.h, _pokey.h)
GTIA_W = ["HPOSP0", "HPOSP1", "HPOSP2", "HPOSP3", "HPOSM0", "HPOSM1", "HPOSM2", "HPOSM3", "SIZEP0", "SIZEP1", "SIZEP2", "SIZEP3",
          "SIZEM", "GRAFP0", "GRAFP1", "GRAFP2", "GRAFP3", "GRAFM", "COLPM0", "COLPM1", "COLPM2", "COLPM3", "COLPF0", "COLPF1",
          "COLPF2", "COLPF3", "COLBK", "PRIOR", "VDELAY", "GRACTL", "HITCLR", "CONSOL_W"]
GTIA_R = ["M0PF", "M1PF", "M2PF", "M3PF", "P0PF", "P1PF", "P2PF", "P3PF", "M0PL", "M1PL", "M2PL", "M3PL", "P0PL", "P1PL", "P2PL",
          "P3PL", "TRIG0", "TRIG1", "TRIG2", "TRIG3", "PAL", None, None, None, None, None, None, None, None, None, None, "CONSOL_R"]
ANTIC_W = {0: "DMACTL", 1: "CHACTL", 2: "DLISTL", 3: "DLISTH", 4: "HSCROL", 5: "VSCROL", 7: "PMBASE", 9: "CHBASE", 10: "WSYNC",
           14: "NMIEN", 15: "NMIRES"}
ANTIC_R = {11: "VCOUNT", 12: "PENH", 13: "PENV", 15: "NMIST"}
POKEY_W = {0: "AUDF1", 1: "AUDC1", 2: "AUDF2", 3: "AUDC2", 4: "AUDF3", 5: "AUDC3", 6: "AUDF4", 7: "AUDC4", 8: "AUDCTL", 9: "STIMER",
           10: "SKREST", 11: "POTGO", 13: "SEROUT", 14: "IRQEN", 15: "SKCTL"}
POKEY_R = {0: "POT0", 1: "POT1", 2: "POT2", 3: "POT3", 4: "POT4", 5: "POT5", 6: "POT6", 7: "POT7", 8: "ALLPOT", 9: "KBCODE",
           10: "RANDOM", 13: "SERIN", 14: "IRQST", 15: "SKSTAT"}


def hw_name(addr, is_write):
    """Name of a hardware register for the given access kind, or None."""
    if 0xC000 <= addr <= 0xC01F:
        n = (GTIA_W if is_write else GTIA_R)[addr - 0xC000]
        return n
    if 0xD400 <= addr <= 0xD40F:
        return (ANTIC_W if is_write else ANTIC_R).get(addr - 0xD400)
    if 0xE800 <= addr <= 0xE80F:
        return (POKEY_W if is_write else POKEY_R).get(addr - 0xE800)
    return None


def hw_equates():
    """(name, value) pairs for every hardware register name (both access kinds)."""
    out = []
    for i, n in enumerate(GTIA_W):
        out.append((n, 0xC000 + i))
    for i, n in enumerate(GTIA_R):
        if n and n != "CONSOL_R":
            out.append((n, 0xC000 + i))
    out.append(("CONSOL_R", 0xC01F))
    for off, n in sorted(ANTIC_W.items()):
        out.append((n, 0xD400 + off))
    for off, n in sorted(ANTIC_R.items()):
        if n != "NMIST":
            out.append((n, 0xD400 + off))
    out.append(("NMIST", 0xD40F))
    for off, n in sorted(POKEY_W.items()):
        out.append((n, 0xE800 + off))
    for off, n in sorted(POKEY_R.items()):
        out.append((n, 0xE800 + off))
    return out


# ---------------------------------------------------------------- console zero page and RAM vectors (cc65 _atari5200os.h; behaviour
# confirmed by the firmware's own use, F-063/F-065)
OS_ZP = {0x00: ("POKMSK", 1, "shadow of IRQEN (firmware keeps it in step)"),
         0x01: ("RTCLOK_HI", 1, "frame counter, high byte (firmware VBI routine, F-063)"),
         0x02: ("RTCLOK_LO", 1, "frame counter, low byte; the firmware's boot banner waits for it to reach $FF (F-065)"),
         0x03: ("CRITIC", 1, "critical-section flag: firmware skips the game's VBI handler while non-zero (F-063)"),
         0x04: ("ATRACT", 1, "attract-mode counter (firmware VBI routine)"),
         0x05: ("SDLSTL", 1, "shadow of DLISTL, copied to ANTIC every frame (F-063)"),
         0x06: ("SDLSTH", 1, "shadow of DLISTH"),
         0x07: ("SDMCTL", 1, "shadow of DMACTL"),
         0x08: ("PCOLR0", 1, "shadow of COLPM0"), 0x09: ("PCOLR1", 1, "shadow of COLPM1"),
         0x0A: ("PCOLR2", 1, "shadow of COLPM2"), 0x0B: ("PCOLR3", 1, "shadow of COLPM3"),
         0x0C: ("COLOR0", 1, "shadow of COLPF0"), 0x0D: ("COLOR1", 1, "shadow of COLPF1"), 0x0E: ("COLOR2", 1, "shadow of COLPF2"),
         0x0F: ("COLOR3", 1, "shadow of COLPF3"), 0x10: ("COLOR4", 1, "shadow of COLBK"),
         0x11: ("PADDL0", 1, "POT0 value read by the firmware each frame (F-063)"), 0x12: ("PADDL1", 1, "POT1 value"),
         0x13: ("PADDL2", 1, "POT2"), 0x14: ("PADDL3", 1, "POT3"), 0x15: ("PADDL4", 1, "POT4"), 0x16: ("PADDL5", 1, "POT5"),
         0x17: ("PADDL6", 1, "POT6"), 0x18: ("PADDL7", 1, "POT7")}
OS_VECTORS = {0x0200: "VINTER", 0x0202: "VVBLKI", 0x0204: "VVBLKD", 0x0206: "VDSLST", 0x0208: "VKEYBD", 0x020A: "VKEYPD",
              0x020C: "VBRKKY", 0x020E: "VBREAK", 0x0210: "VSERIN", 0x0212: "VSEROR", 0x0214: "VSEROC", 0x0216: "VTIMR1",
              0x0218: "VTIMR2", 0x021A: "VTIMR4"}

# ---------------------------------------------------------------- game zero-page variables (inferred; evidence in the comment)
GAME_ZP = {0x3A: ("PelletMask", 2, "power pellets left for each player: bit 0 top left, 1 top right, 2 bottom left, 3 bottom right; 15 at the start of a board (F-277)"),
           0x4E: ("StepToggle", 5, "per object: alternates each horizontal step so that the horizontal axis moves every second step (F-273)"),
           0x87: ("EatPause", 1, "passes the player waits after eating: 1 after a dot, 3 after a pellet (F-277)"),
           0x8A: ("RequestedDir", 1, "the direction the stick asks for: 0, 1 up, 2 down, 4 left, 8 right (F-266)"),
           0x8C: ("GhostFreeze", 1, "non-zero freezes the ghosts (set by the death sequence) (F-273)"),
           0x8E: ("SpeedAccum", 5, "per object: speed accumulator of `SpeedStep` (F-273)"),
           0xB4: ("GhostWishV", 4, "per ghost: the vertical side wished by `SteerGhost` (0, 1 up, 2 down) (F-274)"),
           0xB8: ("GhostWishH", 4, "per ghost: the horizontal side wished by `SteerGhost` (0, 4 left, 8 right) (F-274)"),
           0xC6: ("EatenGhost", 1, "the ghost eaten last (F-277)"),
           0xC7: ("EatenCount", 1, "ghosts eaten since the last pellet minus one ($FF after a pellet); selects 200, 400, 800, 1600 (F-277)"),
           0xCB: ("DeathPhase", 1, "phase 0-6 of the death sequence (F-271)"),
           0xCC: ("DeathDelay", 1, "passes the first phase of the death sequence waits (`$60` at the start) (F-271)"),
           0xDB: ("FrightenedTime", 1, "seconds of fright left after a pellet (from the table at `$9C27` by level; 0 = none) (F-277)"),
           0xDF: ("FrightenedTick", 1, "passes left in the current second of the fright (`$3C` = 60) (F-277)"),
           0xE0: ("ScheduleTick", 1, "passes counted towards a second of the scatter/chase schedule (F-275)"),
           0xE1: ("ScheduleSecond", 1, "seconds of the scatter/chase schedule (negative = not running) (F-275)"),
           0xE2: ("GhostSpeedStage", 1, "index 2, 3 or 4 into RoundParams: the ghost speed by dots eaten (F-276)"),
           0xE5: ("StepsLeft", 1, "steps left in this pass of the object being moved (F-273)"),
           0xE7: ("PhaseFlag", 1, "0 scatter (ghosts go to their corners), 1 chase (F-275)"),
           0xEA: ("StickFlags", 4, "stick decode: `$EA` up, `$EB` down, `$EC` right, `$ED` left ($FF = deflected) (F-266)"),
           0xEE: ("PrevRequest", 1, "the previous request: breaks a tie of the stick axes (F-266)"),
           0x2E: ("BoardCleared", 1, "set to 1 by the 260th dot ($928D), cleared when the next board starts ($8CA4) (F-241)"),
           0x2F: ("ClearPhase", 1, "phase 1-4 of the board-cleared sequence; phase 3 lasts about 600 frames in the second cleared board (intermission, F-242)"),
           0x38: ("LevelCount", 2, "boards cleared by each player; incremented at the board change ($8C9A) (F-241)"),
           0x3C: ("DotsEatenLo", 2, "dots eaten by each player, low byte; with DotsEatenHi a 16-bit count, the board is cleared at 260 ($0104) (F-241)"),
           0x3E: ("DotsEatenHi", 2, "dots eaten by each player, high byte"),
           0x57: ("RoundParams", 7, "seven per-board parameters loaded at every round start from LevelParams column k (index k*4 + LevelClass) (F-243)"),
           0xE6: ("LevelClass", 1, "row of LevelParams used for the round parameters: 0 for boards 0 and 1, 2 for level setting 4 (F-243)"),
           0x20: ("DliStep", 1, "display-list interrupt counter within a frame; cleared by the VBI handler (F-087, $85A2)"),
           0x32: ("DecodeTemp", 1, "temporary of the stream decoders (run count / flag byte), $842A and $86CC"),
           0x44: ("InPtr", 2, "stream decoder input pointer (low, high); set from immediates before each stream (F-084)"),
           0x46: ("OutPtr", 2, "stream decoder output pointer"),
           0x4A: ("FrameWait", 1, "main code sets it to $FF and waits for the VBI handler to clear it: frame pacing (F-089)"),
           0x4B: ("VblCount", 1, "saturating counter incremented by the VBI handler; the keyboard handler needs 10 (F-087)"),
           0x53: ("DliColour2", 1, "value the display-list handler stores in COLPF2 ($85A2)"),
           0x54: ("DliColour1", 1, "value the display-list handler stores in COLPF1 ($85A2)"),
           0x21: ("TitleState", 1, "0 = game running, non-zero = title/menu; start-up sets 1, the menu advances it to 2, START clears it (F-150, F-157)"),
           0x22: ("TwoPlayerFlag", 1, "0/1, toggled only by the 1-2 player key in the menu; read where the game chooses one- or two-player set-up (F-151, F-157)"),
           0x23: ("GameLevel", 1, "game-level setting stepped 1,2,4,6,8,10,12,0 by the level key in the menu (F-152, F-157)"),
           0x2D: ("PlayerSwitchDelay", 1, "general delay counter: loaded with $30 when a player switch starts (48 frames, 64 at level 4) and also used by the start jingle (F-158, F-244)"),
           0x33: ("CurrentPlayer", 1, "0 or 1: set to 0 after restoring the playfield from BackupA and to 1 after BackupB; index into per-player tables (F-158)"),
           0x34: ("PlayerLives", 2, "lives of each player: set to 3 at the start of a game ($8E07), incremented by the extra-life rule of AddScore (F-196)"),
           0x36: ("ExtraLifeAwarded", 2, "per-player flag set by AddScore when the 10,000-point extra life is given (F-196)"),
           0x72: ("ScoreAdd", 6, "six digits (0-9) to be added to the current player's score by AddScore, cleared afterwards (F-196)"),
           0x6D: ("ActorDir", 5, "direction bits of each sprite object: bit 0 up, 1 down, 2 left, 3 right (the ghost-target routine offsets the player's position by $18 according to these bits) (F-197)"),
           0xA0: ("GhostTargetX", 4, "horizontal target position of each ghost, set by UpdateGhostTargets (F-197)"),
           0xA4: ("GhostTargetY", 4, "vertical target position of each ghost, set by UpdateGhostTargets (F-197)"),
           0xAC: ("GhostMode", 4, "mode of each ghost: $82 = go to the player's position, $02 = normal (home corner or personality target) (F-197)"),
           0x63: ("ActorY", 5, "vertical position of the five sprite objects (index 0-4): the low byte of the pointer into player memory page $24+i where the object's image is copied ($9767-$9771) (F-185)"),
           0x68: ("ActorX", 5, "horizontal position of the five sprite objects: stored to HPOSP0+i ($9767) (F-185)"),
           0x79: ("PauseFlag", 1, "toggled with EOR #$FF by the pause key; non-zero makes the main loop silence the sound and skip the game pass (F-153, F-157)"),
           0xDE: ("PassCounter", 1, "counts main-loop passes ($8536) and sound ticks ($740E); tested with masks $03/$07/$0F for periodic actions (F-159)"),
           0xF1: ("KeyCode", 1, "last key code, stored by the keyboard handler (F-087)"),
           0xF3: ("KeyEvents", 1, "incremented on every accepted key event")}

# ---------------------------------------------------------------- RAM areas (inferred roles; evidence: docs/memory-map.md)
RAM_AREAS = [(0x0480, 0x40, "DlRam", "RAM display list, filled from the ROM template (F-071)"),
             (0x0800, 0x400, "TitleMaster", "title-screen master copy, unpacked by decoder A (F-084)"),
             (0x0C00, 0x400, "ScreenBuf", "working screen buffer (23 x 40 bytes used), copied from/to the backups (F-073)"),
             (0x1000, 0x400, "BackupA", "backup of ScreenBuf (F-073)"),
             (0x1400, 0x400, "BackupB", "second backup of ScreenBuf (F-073)"),
             (0x1800, 0x400, "RamFontA", "RAM character set, base $1800 (F-084)"),
             (0x1C00, 0x200, "GameScreen", "text screen of the game display list, 20 columns (F-071)"),
             (0x2000, 0x300, "ScoreLine", "score line screen memory (40 bytes at $2000); the rest of the first player/missile pages"),
             (0x2300, 0x100, "PmMissiles", "missile memory (PMBASE=$20, single-line resolution)"),
             (0x2400, 0x100, "PmPlayer0", "player 0 memory"), (0x2500, 0x100, "PmPlayer1", "player 1 memory"),
             (0x2600, 0x100, "PmPlayer2", "player 2 memory"), (0x2700, 0x100, "PmPlayer3", "player 3 memory"),
             (0x3000, 0x400, "RamFontB", "RAM character set, base $3000, unpacked by decoder B (F-084)"),
             (0x0400, 0x20, "Block0400", "32 bytes cleared at every game start ($84A8) and used during play (F-214)"),
             (0x3400, 0x900, "RamGfxC", "RAM area $3400-$3CFF written while screens are built: glyph-like pieces of 6 bytes, role open (F-215)")]

# ---------------------------------------------------------------- code names (program addresses; inferred)
CODE_NAMES = {
    0x7000: ("MovePlayer", "Reads the stick (requested direction), applies the direction rules at junctions and takes the player's steps for this pass (F-266, F-267, F-273)."),
    0x98E3: ("StepObject", "One step of object X in its direction: vertical every call, horizontal every second call; frozen ghosts stay (F-273)."),
    0x99D6: ("SpeedStep", "Speed accumulator: adds a table value for the speed RoundParams[Y]; on a carry one extra step (positive speed) or a skipped pass (negative speed) (F-273)."),
    0x9972: ("MoveGhost", "Moves ghost X in this pass: speed by house / frightened / stage, steering at junctions, steps (F-273, F-274)."),
    0x97B4: ("SteerGhost", "Chooses a ghost's direction at a junction: no reversing, wished sides of the target, larger distance first, frightened ghosts flee (F-274)."),
    0x985B: ("UpdatePhase", "Scatter/chase schedule: ScheduleTick, ScheduleSecond, PhaseFlag; reverses the active ghosts at each chase start (F-275)."),
    0x9921: ("UpdateGhostStage", "Ghost speed stage from the dots eaten and the level (F-276)."),
    0x9224: ("EatDot", "Eats the dot or power pellet under the player: cell cleared, score, counters, frightened ghosts (F-277)."),
    0x8DBB: ("RoundSetup", "Round start: clears the sprite memory and `$5E-$FF`, loads RoundParams from LevelParams (row LevelClass) and the ghost modes (F-243, F-250)."),
    0x8E07: ("NewGameSetup", "New game: lives 3 for both players, LevelCount from GameLevel, redraws the maze and sets the per-player counters (F-250)."),
    0x8E34: ("InitPlayerBoard", "Per-player board counters for the player in X: `$3A` = 15, `$48` = 0, DotsEaten = 0, silence (F-250)."),
    0x8E56: ("DeathAnimationStep", "One step of the death sequence (phases `$CB` 1-6): moves the four player sprites off screen, steps the sound registers AUDF1/AUDC1 up and down (F-232, F-250)."),
    0x8719: ("TitleStep", "Main-loop step while TitleState is not 0: dispatches on the state 1-4 (start-up screen, title menu, game-over screens) (F-250)."),
    0x87D3: ("GameStep", "Main-loop step while TitleState is 0: the start jingle, player and ghost movement, collisions and the board-clear sequence (the largest routine, 1,255 bytes; F-250)."),
    0x7200: ("IntermissionSetup", "Builds the intermission screen: runs in the board-cleared sequence of the second cleared board, followed by the sound sequencer and the animation routines (F-242)."),
    0x8386: ("Start", "Game start-up: sets vectors and video, unpacks the streams, builds the screens and runs the game (F-042, F-087)."),
    0x85D1: ("VBlankHandler", "Deferred vertical-blank handler installed in VVBLKD: clears DliStep and FrameWait, selects the firmware font, counts frames in VblCount (F-087)."),
    0x85E5: ("KeyboardHandler", "Keyboard continuation handler installed in VKEYPD: debounces with VblCount, stores the key in KeyCode, dispatches on key codes $0A-$0E (F-087)."),
    0x85CB: ("InterruptExit", "Shared exit: pulls Y, X, A (pushed by the firmware or the handler) and returns from the interrupt."),
    0x751C: ("DliPlayfieldColours", "Display-list interrupt handler: selects the ROM font (CHBASE=$7C) and loads four playfield colours from PlayfieldColours (F-087)."),
    0x854F: ("DliHandler_854F", "Display-list interrupt handler (purpose not yet analysed)."),
    0x85A2: ("DliFontSwitch", "Display-list interrupt handler: first call sets font $18 and the colours DliColour2/DliColour1, later calls take the font from ChBaseTable (F-087)."),
    0x842A: ("DecoderA", "Decoder A loop: literal / run / packed-triple stream, input InPtr, output OutPtr, ends at $FF (F-084)."),
    0x86CC: ("DecoderB", "Decoder B: dictionary and run-length stream, ends at $FF (F-084)."),
    0x850B: ("MainLoop", "Main game loop (found in Step 21): waits for the frame flag, re-arms it, resets the stack pointer, selects the firmware font, then calls the game logic routines (F-089, F-123)."),
    0x7228: ("WaitFrame_7228", "Polling loop: waits until the VBI handler clears FrameWait (F-089, F-122)."),
    0x72A9: ("WaitFrame_72A9", "Polling loop: waits until the VBI handler clears FrameWait (F-089, F-122)."),
    0x73A6: ("WaitFrame_73A6", "Polling loop: waits until the VBI handler clears FrameWait (F-089, F-122)."),
    0x73B4: ("WaitFrame_73B4", "Polling loop: waits until the VBI handler clears FrameWait (F-089, F-122)."),
    0x84CF: ("WaitFrame_84CF", "Polling loop: waits until the VBI handler clears FrameWait (F-089, F-122)."),
    0x90F2: ("SilenceSound", "Writes 0 to the eight POKEY audio registers AUDF1..AUDC4 (found in Step 23); the main loop calls it every frame while the game is paused (F-143)."),
    0x9122: ("CopyMasterToScreen", "Copies the 1 KB TitleMaster to ScreenBuf; confirmed by running it in the simulator (F-143)."),
    0x9140: ("SaveScreenToBackupA", "Copies ScreenBuf to BackupA (1 KB); confirmed by the simulator (F-143)."),
    0x915E: ("SaveScreenToBackupB", "Copies ScreenBuf to BackupB (1 KB); confirmed by the simulator (F-143)."),
    0x90FD: ("ClearSpriteMemory", "Clears all five player/missile pages $2300-$27FF and returns A = 0, X = 0; confirmed by running it in the simulator (found in Step 25); called first by the screen set-up $8DBB before it clears zero page $5E-$FF."),
    0x9104: ("FillSpritePages", "Stores A into the five player/missile pages from index X up to the end of the page (A = fill value, X = start index) (found in Step 25)."),
    0x935C: ("AddScore", "Adds the six digits ScoreAdd to the current player's score in the score line (decimal mode, leading zeros blanked) and gives an extra life (PlayerLives + 1, once) when the 10,000s digit appears; verified against a model in the simulator (F-196)."),
    0x8B23: ("UpdateHighScore", "Compares the six-digit score at ScoreLine+X with the high score digit by digit and copies it over the high score if it is larger; verified in the simulator (F-196)."),
    0x73E3: ("SoundSequencerStep", "Counts calls in PassCounter; every fifth call writes the next SoundRecords entry to AUDF1/AUDC1/AUDF2/AUDC2 and advances the record index (F-198)."),
    0x9A06: ("UpdateGhostTargets", "On every second pass computes the target position of one ghost (index = PassCounter / 2 mod 4): the player's position, a home corner, an offset ahead of the player, a reflection of the ghost's position, or a random position; verified in the simulator (F-197)."),
    0x93CF: ("JunctionDirections", "Looks up the direction mask of the maze junction grid at the position of sprite object X (rows from GridY, columns from GridX); returns 0 off the grid; ghosts in mode 2 are restricted by a bit-7 flag; verified in the simulator (F-199)."),
    0x8650: ("SetDisplayListBlank", "Points the display-list registers and their shadows at DisplayListBlank (screen off) (F-071)."),
    0x8700: ("StreamReadAdvance", "Decoder primitive: A = next input byte, then advance InPtr."),
    0x8702: ("StreamAdvance", "Decoder primitive: advance InPtr."),
    0x8709: ("StreamStore", "Decoder primitive: store A through OutPtr and advance OutPtr."),
    0x8712: ("StreamHighNibble", "Decoder primitive: A = high nibble of the next input byte."),
}

# ---------------------------------------------------------------- data names (program addresses; inferred)
DATA_NAMES = {
    0x756B: ("SetupRecordIndex", "Six end offsets (22 x (i + 1) - 1) of the SetupRecords, chosen by $04C0 in $7200 (F-195)."),
    0x7571: ("SetupRecords", "Six 22-byte screen set-up records copied to PmMissiles+0..$15 by $7200 (F-195)."),
    0x9290: ("RowAddrLo", "Low bytes of the 25 screen-row addresses $0C00 + 40 x row (F-176)."),
    0x92A9: ("RowAddrHi", "High bytes of the 25 screen-row addresses (F-176)."),
    0x9416: ("JunctionTable", "Maze junction grid: 10 rows of 16 bytes (10 used), direction masks (F-199)."),
    0x9BC6: ("GridY", "Ten vertical coordinates of the junction grid (F-199)."),
    0x9BD0: ("GridX", "Ten horizontal coordinates of the junction grid (F-199)."),
    0x9D19: ("GhostCornerTargets", "Four (x, y) pairs: the corners of the junction grid, the home target of each ghost (F-197)."),
    0x9AD4: ("LevelParams", "Per-level parameters: 7 columns of 4 rows copied to $57-$5D by $8DBB (F-195)."),
    0x754E: ("DlRamTemplate", "29-byte display list copied to DlRam ($0480) (F-071)."),
    0x865F: ("DisplayListBlank", "Blank display list (screen off) (F-071)."),
    0x9F01: ("DisplayListMaze", "Maze display list: score line and 23 mode-4 lines (4 display-list interrupts), selected at game start (`$84D5`); named DisplayListTitle before Step 33 (F-071, F-261)."),
    0x9EDF: ("DisplayListTitle", "Title, menu and game-over display list: score line, text lines in modes 6 and 7, a mode-4 line (5 display-list interrupts); named DisplayListGame before Step 33 (F-071, F-261)."),
    0x7C00: ("RomFont", "ROM character set, 92 glyphs (CHBASE=$7C) (F-083)."),
    0x7EE0: ("SoundRecords", "59 records of 4 bytes: AUDF1, AUDC1, AUDF2, AUDC2 (F-083)."),
    0x7922: ("PlayfieldColours", "24 bytes = 6 rows x 4 colours, column stride 6, read by DliPlayfieldColours (F-087)."),
    0x8003: ("PackedStream1", "Compressed stream, decoder B, 808 bytes out at RamFontB (F-084)."),
    0x81E1: ("PackedStream2", "Compressed stream, decoder A, 920 bytes out at TitleMaster (F-084)."),
    0x9DF9: ("PackedStream3", "Compressed stream, decoder B, 160 bytes out at RamFontA+8 (F-084)."),
    0x9D75: ("DecoderBDictionary", "63-entry dictionary of byte patterns used by decoder B (F-084)."),
    0x9DBE: ("ChBaseTable", "Character-set base values selected by DliFontSwitch: $18, $F8, $30, $F8, $30 (F-106)."),
    0x9E5B: ("RamFontGlyphs", "32 raw bytes = 4 glyphs copied to RamFontA+$A8 (F-073)."),
    0x756B: ("SpriteIndexTable", "Index table read by the screen set-up routine ($7200) to choose sprite data (F-082)."),
    0x75F5: ("SpriteData_75F5", "25 bytes copied to the player/missile area (F-101)."),
    0x9BA8: ("PointerTable_9BA8", "Five pointers to data blocks (F-102)."),
    0x9D03: ("PointerTable_9D03", "Four pointers to 12-byte shape records (F-102, F-103)."),
    0x760E: ("PointerTable_760E", "Ten word entries pointing to six bitmap-like blocks (F-102, F-105)."),
    0x9C11: ("PaletteInit", "8 bytes copied to the colour shadows PCOLR0.. (F-101)."),
    0x9C19: ("PaletteFour", "4 bytes copied to COLOR0-3 (F-101)."),
    0x9C83: ("FrequencyTableA", "Up to 64 POKEY frequency values for AUDF1 (F-082)."),
    0x9CC3: ("FrequencyTableB", "Up to 64 POKEY frequency values for AUDF2 (F-082)."),
}

# strings get their names from their text (see string_name)

# ---------------------------------------------------------------- immediates written to registers: automatic comments
def _bits(value, table):
    on = [name for bit, name in table if value & (1 << bit)]
    return "+".join(on) if on else "none"


def imm_comment(reg, v):
    """Comment for `lda #v / sta reg`, or None."""
    if reg == "NMIEN":
        return "NMIEN: " + _bits(v, [(7, "display-list interrupt"), (6, "vertical-blank interrupt"), (5, "reset key")])
    if reg in ("DMACTL", "SDMCTL"):
        width = {0: "no playfield", 1: "narrow", 2: "normal", 3: "wide"}[v & 3]
        return "DMACTL: playfield %s, %s" % (width, _bits(v & 0x3C, [(2, "missile DMA"), (3, "player DMA"), (4, "single-line P/M"), (5, "display-list DMA")]))
    if reg == "GRACTL":
        return "GRACTL: " + _bits(v, [(0, "missiles"), (1, "players"), (2, "latch triggers")])
    if reg in ("IRQEN", "POKMSK"):
        return "IRQ enable: " + _bits(v, [(0, "timer 1"), (1, "timer 2"), (2, "timer 4"), (3, "serial out done"), (4, "serial out needed"),
                                          (5, "serial in"), (6, "other key"), (7, "break key")])
    if reg == "SKCTL":
        return "SKCTL: " + _bits(v, [(0, "debounce"), (1, "keyboard scan"), (2, "fast pot scan"), (3, "two-tone"), (7, "force break")])
    if reg == "AUDCTL":
        return "AUDCTL: " + _bits(v, [(0, "15 kHz base"), (1, "high-pass ch2"), (2, "high-pass ch1"), (3, "join 3+4"), (4, "join 1+2"),
                                      (5, "ch3 1.79 MHz"), (6, "ch1 1.79 MHz"), (7, "9-bit poly")])
    if reg in ("AUDC1", "AUDC2", "AUDC3", "AUDC4"):
        return "distortion %X, %s" % (v >> 5, "volume-only" if v & 0x10 else "volume " + str(v & 15))
    if reg == "CHBASE":
        return "character set at $%04X" % (v << 8)
    if reg == "PMBASE":
        return "player/missile memory at $%04X" % (v << 8)
    if reg in ("COLPF0", "COLPF1", "COLPF2", "COLPF3", "COLBK", "COLPM0", "COLPM1", "COLPM2", "COLPM3", "COLOR0", "COLOR1", "COLOR2",
               "COLOR3", "COLOR4", "PCOLR0", "PCOLR1", "PCOLR2", "PCOLR3"):
        return "colour hue %X luminance %d" % (v >> 4, v & 15)
    if reg == "PRIOR":
        return "priority/mode $%02X" % v
    return None


# ---------------------------------------------------------------- strings
def screen_char(b):
    c = (b & 0x3F) + 0x20
    return chr(c)


def string_name(rom_bytes):
    text = "".join(screen_char(b) for b in rom_bytes).strip()
    words = re.findall(r"[A-Za-z0-9]+", text)
    return "Str_" + "_".join(w.capitalize() for w in words[:3]) if words else None


# ---------------------------------------------------------------- operand naming for non-cartridge addresses
def ram_name(addr):
    """Symbolic form of a RAM/zero-page address: 'Name' or 'Name+$nn', else None."""
    if addr in OS_ZP:
        return OS_ZP[addr][0]
    for tbl in (GAME_ZP,):
        for base, (name, size, _) in tbl.items():
            if base <= addr < base + size:
                return name if addr == base else "%s+%d" % (name, addr - base)
    if addr in OS_VECTORS:
        return OS_VECTORS[addr]
    if addr - 1 in OS_VECTORS:
        return OS_VECTORS[addr - 1] + "+1"
    for base, size, name, _ in RAM_AREAS:
        if base <= addr < base + size:
            return name if addr == base else "%s+$%X" % (name, addr - base)
    return None


def all_equates():
    """Lines `NAME = $value` for the equates block, with comments."""
    lines = ["; ---- hardware registers (cc65 headers)"]
    for n, v in hw_equates():
        lines.append("%-12s = $%04X" % (n, v))
    lines.append("")
    lines.append("; ---- console zero page and RAM vectors (cc65 _atari5200os.h; firmware behaviour confirms F-063, F-065)")
    for a, (n, size, c) in sorted(OS_ZP.items()):
        lines.append("%-12s = $%02X        ; %s" % (n, a, c))
    for a, n in sorted(OS_VECTORS.items()):
        lines.append("%-12s = $%04X" % (n, a))
    lines.append("")
    lines.append("; ---- game zero page (INFERRED names)")
    for a, (n, size, c) in sorted(GAME_ZP.items()):
        lines.append("%-12s = $%02X        ; %s" % (n, a, c))
    lines.append("")
    lines.append("; ---- RAM areas (INFERRED names)")
    for a, size, n, c in RAM_AREAS:
        lines.append("%-12s = $%04X      ; %s" % (n, a, c))
    lines.append("")
    return lines


def main(argv):
    ok = True
    names = [n for n, _ in hw_equates()] + [v[0] for v in OS_ZP.values()] + list(OS_VECTORS.values()) + [v[0] for v in GAME_ZP.values()] \
        + [v[2] for v in RAM_AREAS] + [v[0] for v in CODE_NAMES.values()] + [v[0] for v in DATA_NAMES.values()]
    # duplicates (a hardware read/write pair may share an address but never a name)
    dups = {n for n in names if names.count(n) > 1}
    print("names: %d, duplicates: %s" % (len(names), sorted(dups) or "none"))
    ok &= not dups
    bad = [n for n in names if not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", n) or n.lower() in ("a", "x", "y", "s")]
    print("illegal names:", bad or "none")
    ok &= not bad
    over = [(a, n) for a, (n, s, c) in GAME_ZP.items() if a in OS_ZP]
    print("game zero-page names overlapping console variables:", over or "none")
    ok &= not over
    if "--doc" in argv:
        print("| Name | Address | Kind | Meaning |\n|---|---|---|---|")
        for a, (n, s, c) in sorted(OS_ZP.items()):
            print("| `%s` | `$%02X` | console zero page | %s |" % (n, a, c))
        for a, (n, s, c) in sorted(GAME_ZP.items()):
            print("| `%s` | `$%02X` | game zero page, inferred | %s |" % (n, a, c))
        for a, s, n, c in RAM_AREAS:
            print("| `%s` | `$%04X` | RAM area, inferred | %s |" % (n, a, c))
        for a, (n, c) in sorted(CODE_NAMES.items()):
            print("| `%s` | `$%04X` | code, inferred | %s |" % (n, a, c))
        for a, (n, c) in sorted(DATA_NAMES.items()):
            print("| `%s` | `$%04X` | data, inferred | %s |" % (n, a, c))
    print("RESULT:", "annotation tables consistent" if ok else "PROBLEMS")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
