#!/usr/bin/env python3
"""Build and check the portable core with every configured toolchain (Stage 73-74).

  presets     configure, build (warnings are errors) and run the tests with gcc-debug, gcc-release, clang-debug, clang-release
  format      clang-format --dry-run --Werror on every port and test source (the committed ram.hpp is generated and excluded)
  layout      tools/gen_ram.py --check: the committed ram.hpp equals the one generated from the symbol table and variable database
  layers      tools/check_layers.py: modules and includes follow the layer order
  mutations   (--mutations) a wrong field offset must break the build, a drifted header must fail the layout check, a badly formatted
              file must fail the format check, a flipped ROM bit must fail the ROM test, and each of two hundred and twenty deliberate faults in the
              translated routines, decoders and table addresses must be caught by the oracle tests (Steps 39-52)

Usage: python -I tools/build_port.py [--presets a,b] [--mutations] [--clean]
"""
import glob
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PRESETS = ["gcc-debug", "gcc-release", "clang-debug", "clang-release"]
TOOLS = os.path.join(ROOT, "tools")


def run(cmd, cwd=ROOT, timeout=900):
    r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, timeout=timeout)
    return r.returncode, (r.stdout or "") + (r.stderr or "")


def sources():
    pats = ["src/port/core/src/*.cpp", "src/port/core/src/*/*.cpp", "src/port/core/include/pm/*.hpp", "src/port/core/include/pm/*/*.hpp", "tests/*.cpp", "tests/*.hpp", "src/port/hw/src/*.cpp", "src/port/hw/include/pm/hw/*.hpp"]
    out = []
    for p in pats:
        out += glob.glob(os.path.join(ROOT, p))
    return sorted(f for f in out if not f.endswith(os.path.join("pm", "ram.hpp")))


def checks(presets, clean=False):
    res = []
    for p in presets:
        if clean:
            shutil.rmtree(os.path.join(ROOT, "build", p), ignore_errors=True)
        rc, o1 = run(["cmake", "--preset", p])
        rc2, o2 = run(["cmake", "--build", "--preset", p]) if rc == 0 else (1, "")
        rc3, o3 = run(["ctest", "--preset", p]) if rc2 == 0 else (1, "")
        tail = [l for l in o3.splitlines() if "tests passed" in l or "tests failed" in l]
        res.append(("B: preset %s configures, builds with warnings as errors and passes its tests" % p, rc == 0 and rc2 == 0 and rc3 == 0,
                    (tail[0].strip() if tail else (o1 + o2 + o3)[-300:])))
    rc, o = run(["clang-format", "--dry-run", "--Werror"] + sources())
    res.append(("B: every port and test source is formatted as `.clang-format` says (LLVM, 4 spaces, 120 columns)", rc == 0, "%d files" % len(sources()) if rc == 0 else o[:300]))
    rc, o = run([sys.executable, "-I", os.path.join(TOOLS, "gen_ram.py"), "--check"])
    res.append(("B: the committed RAM layout header equals the one generated from the symbol table and the variable database", rc == 0, o.strip()[:200]))
    rc, o = run([sys.executable, "-I", os.path.join(TOOLS, "check_layers.py")])
    res.append(("B: the module directories match the layer order and no module includes a module above it", rc == 0, o.strip().splitlines()[-1][:200]))
    return res


def mutations():
    out = []
    # 1. a wrong offset in a temporary copy of the header must stop the compiler
    hdr = os.path.join(ROOT, "src", "port", "core", "include")
    text = open(os.path.join(hdr, "pm", "ram.hpp"), encoding="utf-8").read()
    bad = text.replace("offsetof(Ram, pass_counter) == 0x00DE", "offsetof(Ram, pass_counter) == 0x00DF")
    d = tempfile.mkdtemp(prefix="ram_mut_")
    os.makedirs(os.path.join(d, "pm"))
    open(os.path.join(d, "pm", "ram.hpp"), "w").write(bad)
    open(os.path.join(d, "t.cpp"), "w").write('#include "pm/ram.hpp"\nint main() { return 0; }\n')
    rc, _ = run(["g++", "-std=c++17", "-fsyntax-only", "-I", d, os.path.join(d, "t.cpp")])
    out.append(("a wrong offset in the RAM header is a compile error (static_assert)", bad != text and rc != 0))
    # 2. a hand-edited header fails the drift check
    p = os.path.join(hdr, "pm", "ram.hpp")
    saved = open(p, encoding="utf-8", newline="").read()
    try:
        open(p, "w", encoding="utf-8", newline="").write(saved.replace("uint8_t pass_counter;", "uint8_t pass_counterx;", 1))
        rc, _ = run([sys.executable, "-I", os.path.join(TOOLS, "gen_ram.py"), "--check"])
    finally:
        open(p, "w", encoding="utf-8", newline="").write(saved)
    out.append(("a hand-edited RAM header fails the layout check", rc != 0))
    # 3. an unformatted copy fails clang-format
    d2 = tempfile.mkdtemp(prefix="fmt_mut_")
    shutil.copy(os.path.join(ROOT, ".clang-format"), d2)
    open(os.path.join(d2, "x.cpp"), "w").write("int  main( ){return   0;}\n")
    rc, _ = run(["clang-format", "--dry-run", "--Werror", os.path.join(d2, "x.cpp")], cwd=d2)
    out.append(("an unformatted source fails the format check", rc != 0))
    # 4. a ROM with one flipped bit is rejected (the ROM test reads a modified copy)
    exe = os.path.join(ROOT, "build", "gcc-debug", "tests", "test_rom.exe")
    rom = os.path.join(ROOT, "Pac-Man.a52")
    if os.path.exists(exe) and os.path.exists(rom):
        data = bytearray(open(rom, "rb").read())
        data[100] ^= 1
        bad_rom = os.path.join(tempfile.mkdtemp(prefix="rom_mut_"), "x.a52")
        open(bad_rom, "wb").write(bytes(data))
        rc, o = run([exe, bad_rom])
        out.append(("a ROM with one flipped bit makes the ROM test fail", rc != 0))
    else:
        out.append(("a ROM with one flipped bit makes the ROM test fail (not run: build or ROM missing)", False))
    return out


SOURCE_MUTATIONS = [
    ("the speed accumulator tests the carry with < instead of <=", "src/common/lowlevel.cpp", "if (sum <= 0xFF) {", "if (sum < 0xFF) {", "test_lowlevel", "vectors"),
    ("StepObject moves a ghost right when it should move left", "src/common/lowlevel.cpp", "--ram.actor_x[object];", "++ram.actor_x[object];", "test_lowlevel", "vectors"),
    ("the junction restriction applies to ghosts in every mode but 2 (the equivalent change of the mask itself is not a fault: every restricted cell is $8D)", "src/common/lowlevel.cpp", "ram.ghost_mode[object] == ghost_mode::kNormal", "ram.ghost_mode[object] != ghost_mode::kNormal", "test_lowlevel", "vectors"),
    ("SteerGhost prefers the vertical axis on a tie", "src/common/lowlevel.cpp", "dx >= dy ? wish_h : wish_v", "dx > dy ? wish_h : wish_v", "test_lowlevel", "vectors"),
    ("the ghost stage threshold uses <= instead of <", "src/common/lowlevel.cpp", "if (dots < stage_low(t, level)) {", "if (dots <= stage_low(t, level)) {", "test_lowlevel", "vectors"),
    ("AddScore blanks a zero digit when the left digit is blank OR nothing carries", "src/common/lowlevel.cpp", "ram.score_line[x - 1] == 0 && carry_digit == 0", "ram.score_line[x - 1] == 0 || carry_digit == 0", "test_lowlevel", "vectors"),
    ("decoder B repeats a dictionary entry one time too few", "src/common/decode.cpp", "static_cast<std::size_t>(b >> 6) + 1;", "static_cast<std::size_t>(b >> 6);", "test_images", "images"),
    ("MoveGhost applies the tunnel speed one pixel column too far (X < $53 instead of < $52)", "src/ghosts/ghosts.cpp", "ram.actor_x[object] < kTunnelLeft", "ram.actor_x[object] <= kTunnelLeft", "test_ghosts", "vectors"),
    ("MoveGhost uses the frightened speed for a ghost that is not frightened", "src/ghosts/ghosts.cpp", "(mode & ghost_mode::kFrightenedBit) != 0", "(mode & ghost_mode::kFrightenedBit) == 0", "test_ghosts", "vectors"),
    ("the ghost-to-target loop ends only when both coordinates differ from the target (&& instead of ||)", "src/ghosts/ghosts.cpp", "ram.actor_y[object] != ram.ghost_target_y[object] ||", "ram.actor_y[object] != ram.ghost_target_y[object] &&", "test_ghosts", "vectors"),
    ("UpdatePhase counts 59 passes to a second", "src/ghosts/ghosts.cpp", "kPassesPerSecond = 0x3C;", "kPassesPerSecond = 0x3B;", "test_ghosts", "vectors"),
    ("UpdatePhase reverses ghosts of every mode, not only mode $02", "src/ghosts/ghosts.cpp", "if (ram.ghost_mode[object] == ghost_mode::kNormal) {", "if (ram.ghost_mode[object] != 0xFF) {", "test_ghosts", "vectors"),
    ("the third ghost's reflection clamps to the wrong end", "src/ghosts/ghosts.cpp", "return player < ghost ? low : high;", "return player < ghost ? high : low;", "test_ghosts", "vectors"),
    ("the fourth ghost's distance limit is $4F instead of $50", "src/ghosts/ghosts.cpp", "kFarDistance = 0x50;", "kFarDistance = 0x4F;", "test_ghosts", "vectors"),
    ("the \"random\" Y table starts one byte off", "include/pm/tables.hpp", "kRandomTargetY = 0x8386;", "kRandomTargetY = 0x8387;", "test_ghosts", "vectors"),
    ("a dot scores 2 tens instead of 1", "src/player/player.cpp", "kDotPoints = 1;", "kDotPoints = 2;", "test_player", "vectors"),
    ("the board is cleared with the 245th dot", "src/player/player.cpp", "kLastDotCount = 4;", "kLastDotCount = 5;", "test_player", "vectors"),
    ("the frightened time of a level above 18 is taken from level 17", "src/player/player.cpp", "kLastFrightenedLevel = 0x12;", "kLastFrightenedLevel = 0x11;", "test_player", "vectors"),
    ("a ghost that is already frightened (bit 6 of the mode) is frightened again", "src/player/player.cpp", "(ram.ghost_mode[object] & 0x40) != 0", "(ram.ghost_mode[object] & 0x80) != 0", "test_player", "vectors"),
    ("the stick threshold for the upper range is $A1", "src/player/player.cpp", "kPotHigh = 0xA0;", "kPotHigh = 0xA1;", "test_player", "vectors"),
    ("the diagonal margin of the stick is 4 instead of 5", "src/player/player.cpp", "kPotMargin = 5;", "kPotMargin = 4;", "test_player", "vectors"),
    ("the tie of two low pots keeps up instead of left after an up request", "src/player/player.cpp", ">= p0 ? 4 : (previous == 1 ? 4 : 1);", ">= p0 ? 4 : (previous == 1 ? 1 : 4);", "test_player", "vectors"),
    ("the player's speed index does not change with the frightened time", "src/player/player.cpp", "frightened_time != 0 ? 6 : 5", "frightened_time != 0 ? 5 : 5", "test_player", "vectors"),
    ("a turn that is not a reversal is not noted in $86", "src/player/player.cpp", "ram_at(ram, 0x86) = 2;", "ram_at(ram, 0x86) = 0;", "test_player", "vectors"),
    ("DrawLives shows nothing for two lives", "src/common/lowlevel.cpp", "} else if (lives == 2) {", "} else if (lives == 4) {", "test_lowlevel", "vectors"),
    ("AddScoreFull draws the lives when no extra life was awarded", "src/common/lowlevel.cpp", "if (add_score(ram)) {", "if (!add_score(ram)) {", "test_lowlevel", "vectors"),
    ("the power-pellet siren turns at $80 instead of $90", "src/sound/sound.cpp", "kHighest = 0x90;", "kHighest = 0x80;", "test_ghosts", "vectors"),
    ("the eyes sound wraps at $18 instead of $17", "src/sound/sound.cpp", "kLast = 0x17;", "kLast = 0x18;", "test_ghosts", "vectors"),
    ("the eating sound has seven steps", "src/sound/sound.cpp", "kSweepLength = 6;", "kSweepLength = 7;", "test_ghosts", "vectors"),
    ("the eating sound swaps the falling and rising sweeps", "src/sound/sound.cpp", "ram.var_00d4 != 0, ram.var_00d3", "ram.var_00d4 == 0, ram.var_00d3", "test_ghosts", "vectors"),
    ("SilenceSound clears seven registers", "src/sound/sound.cpp", "for (unsigned i = 8; i-- > 0;)", "for (unsigned i = 7; i-- > 0;)", "test_ghosts", "vectors"),
    ("the house door is column $7D", "src/ghosts/ghosts.cpp", "kDoorColumn = 0x7C;", "kDoorColumn = 0x7D;", "test_ghosts", "vectors"),
    ("the eyes at home are mode $45", "src/ghosts/ghosts.cpp", "kModeEyesHome = 0x44;", "kModeEyesHome = 0x45;", "test_ghosts", "vectors"),
    ("the house middle row is $75", "src/ghosts/ghosts.cpp", "kHouseRow = 0x74;", "kHouseRow = 0x75;", "test_ghosts", "vectors"),
    ("a ghost in the house turns at row $71 instead of $70", "src/ghosts/ghosts.cpp", "ram.actor_y[object] == 0x70) {", "ram.actor_y[object] == 0x71) {", "test_ghosts", "vectors"),
    ("the pellets blink every 8 passes instead of 16", "src/ghosts/ghosts.cpp", "ram.pass_counter & 0x0F;", "ram.pass_counter & 0x07;", "test_ghosts", "vectors"),
    ("the bonus appears after 81 dots", "src/ghosts/ghosts.cpp", "dots != 80 &&", "dots != 81 &&", "test_ghosts", "vectors"),
    ("the bonus is shown 193 passes too long", "src/ghosts/ghosts.cpp", "ram.var_007b = 0xC0;", "ram.var_007b = 0xC1;", "test_ghosts", "vectors"),
    ("the release test looks at the frightened bit as well", "src/ghosts/ghosts.cpp", "(ram.ghost_mode[object] & 0x7F) != 0", "(ram.ghost_mode[object] & 0xFF) != 0", "test_ghosts", "vectors"),
    ("the ghost that is home keeps five bits of its mode", "src/ghosts/ghosts.cpp", "ram.ghost_mode[object] & 0x0F)", "ram.ghost_mode[object] & 0x1F)", "test_ghosts", "vectors"),
    ("ghosts leave the house every eighth pass", "src/ghosts/ghosts.cpp", "(ram.pass_counter & 3) == 0", "(ram.pass_counter & 7) == 0", "test_ghosts", "vectors"),
    ("ghost 3 returns to X $89", "src/ghosts/ghosts.cpp", "ram.ghost_target_x[3] = 0x88;", "ram.ghost_target_x[3] = 0x89;", "test_ghosts", "vectors"),
    ("the tunnel wraps at X $CB", "src/session/session.cpp", "kWrapRight = 0xCA;", "kWrapRight = 0xCB;", "test_session", "vectors"),
    ("the left clip edge is $37", "src/session/session.cpp", "kLeftEdge = 0x38;", "kLeftEdge = 0x37;", "test_session", "vectors"),
    ("the player label blinks every 8th pass", "src/session/session.cpp", "(ram.pass_counter & 0x0F) != 0", "(ram.pass_counter & 0x07) != 0", "test_session", "vectors"),
    ("a label's middle character is wrong", "src/session/session.cpp", "ram.score_line[at + 1] = b;", "ram.score_line[at + 1] = a;", "test_session", "vectors"),
    ("an equal digit copies the high score", "src/session/session.cpp", "if (mine < high) {", "if (mine <= high) {", "test_session", "vectors"),
    ("the sprite memory page of the player in the tunnel is $FE", "src/session/session.cpp", "(object == kPlayerObject ? 0xFF : object) + 0x24", "(object == kPlayerObject ? 0xFE : object) + 0x24", "test_session", "vectors"),
    ("the player moving up uses the down image", "src/player/player.cpp", "pointer_index = 6;", "pointer_index = 8;", "test_session", "vectors"),
    ("the standing player's image is one byte off", "src/player/player.cpp", "kStillOffset = 0x0A;", "kStillOffset = 0x0B;", "test_session", "vectors"),
    ("the mouth animation restarts one frame early", "src/player/player.cpp", "if (frame == 2) {", "if (frame == 1) {", "test_session", "vectors"),
    ("the missile sensors are 3 pixels apart", "src/player/player.cpp", "sum = sum % 256 + 2 + (sum >> 8);", "sum = sum % 256 + 3 + (sum >> 8);", "test_session", "vectors"),
    ("the ghost body flashes the other way", "src/ghosts/ghosts.cpp", "pattern = ram.var_008d != 0 ? 0xAA : 0x54;", "pattern = ram.var_008d != 0 ? 0x54 : 0xAA;", "test_session", "vectors"),
    ("the frightened image is one byte off", "src/ghosts/ghosts.cpp", "kFrightenedImage = 0x28;", "kFrightenedImage = 0x29;", "test_session", "vectors"),
    ("the flash phase never returns to 0", "src/ghosts/ghosts.cpp", "ram.var_008d != 0 ? 0 : 1;", "ram.var_008d != 0 ? 1 : 1;", "test_session", "vectors"),
    ("the jingle's frequency is $19", "src/sound/sound.cpp", "write_register(out, hw::kAudf4, 0x18);", "write_register(out, hw::kAudf4, 0x19);", "test_session", "vectors"),
    ("the bonus tone falls by 5 everywhere", "src/sound/sound.cpp", "frequency > 0x78 ? 5 : 6", "frequency > 0x78 ? 5 : 5", "test_session", "vectors"),
    ("the bonus tone turns at $B5", "src/sound/sound.cpp", "frequency == 0xB4", "frequency == 0xB5", "test_session", "vectors"),
    ("the ghost-eaten sound restores colour 3 as $2B", "src/sound/sound.cpp", "ram.color3 = 0x2A;", "ram.color3 = 0x2B;", "test_session", "vectors"),
    ("the ghost-eaten sweep falls by 3", "src/sound/sound.cpp", "ram.var_00c5 = static_cast<std::uint8_t>(ram.var_00c5 - 4);", "ram.var_00c5 = static_cast<std::uint8_t>(ram.var_00c5 - 3);", "test_session", "vectors"),
    ("the sprite edge above the image is not cleared", "src/common/lowlevel.cpp", "at(0x10) = 0;", "at(0x10) = 1;", "test_session", "vectors"),
    ("the level class 1 ends at level 5", "src/session/session.cpp", "level < 4 ? 1 : (level < 0x15 ? 2 : 3)", "level < 5 ? 1 : (level < 0x15 ? 2 : 3)", "test_game", "vectors"),
    ("the level marks change colour up to level 10", "src/session/session.cpp", "(level >= 6 && level < 10) ? 0xDA : 0x44", "(level >= 6 && level < 11) ? 0xDA : 0x44", "test_game", "vectors"),
    ("the first level mark is one cell off", "src/session/session.cpp", "std::uint8_t low = 0x92;", "std::uint8_t low = 0x93;", "test_game", "vectors"),
    ("the level counter glyphs start one code late", "src/session/session.cpp", "static_cast<std::uint8_t>(0xA2 + x);", "static_cast<std::uint8_t>(0xA3 + x);", "test_game", "vectors"),
    ("the wait at a player switch is $31", "src/session/session.cpp", "kSwitchWait = 0x30;", "kSwitchWait = 0x31;", "test_game", "vectors"),
    ("the game over glyphs start one code late", "src/session/session.cpp", "static_cast<std::uint8_t>(0xAC + x);", "static_cast<std::uint8_t>(0xAD + x);", "test_game", "vectors"),
    ("a new board starts with the pellet mask $0E", "src/session/session.cpp", "ram.pellet_mask[player] = 0x0F;", "ram.pellet_mask[player] = 0x0E;", "test_game", "vectors"),
    ("the level marks of high levels read one byte early", "src/session/session.cpp", "static_cast<std::uint16_t>(0x9D39 - ram.decode_temp);", "static_cast<std::uint16_t>(0x9D3A - ram.decode_temp);", "test_game", "vectors"),
    ("the board set-up tests bit 6 of the pass counter", "src/session/session.cpp", "(ram.pass_counter & 0x80) != 0) ? 0", "(ram.pass_counter & 0x40) != 0) ? 0", "test_game", "vectors"),
    ("a round starts with ghost 0 in mode 0", "src/session/session.cpp", "ram.ghost_mode[0] = ghost_mode::kNormal;", "ram.ghost_mode[0] = 0;", "test_game", "vectors"),
    ("the death tone starts at $36", "src/death/death.cpp", "ram.var_00ce = 0x35;", "ram.var_00ce = 0x36;", "test_game", "vectors"),
    ("the death tone ends at $6E", "src/death/death.cpp", "if (ram.var_00cd == 0x6D) {", "if (ram.var_00cd == 0x6E) {", "test_game", "vectors"),
    ("the low death tone ends at $26", "src/death/death.cpp", "if (ram.var_00cd != 0x25) {", "if (ram.var_00cd != 0x26) {", "test_game", "vectors"),
    ("a death frame lasts 6 passes", "src/death/death.cpp", "ram.var_00ca = 7;", "ram.var_00ca = 6;", "test_game", "vectors"),
    ("the last death frame is 14", "src/death/death.cpp", "kLastFrame = 0x0F;", "kLastFrame = 0x0E;", "test_game", "vectors"),
    ("the frightened tick is 59 passes", "src/ghosts/ghosts.cpp", "ram.frightened_tick = 0x3C;", "ram.frightened_tick = 0x3B;", "test_game", "vectors"),
    ("the flashing colours are swapped", "src/ghosts/ghosts.cpp", "(ram.var_00da & 1) != 0 ? 0x84 : 0x0C", "(ram.var_00da & 1) != 0 ? 0x0C : 0x84", "test_game", "vectors"),
    ("a flashing phase lasts 25 passes", "src/ghosts/ghosts.cpp", "ram.var_00d9 = 0x18;", "ram.var_00d9 = 0x19;", "test_game", "vectors"),
    ("the siren's low limit is $29", "src/sound/sound.cpp", "kLow = 0x28;", "kLow = 0x29;", "test_game", "vectors"),
    ("the siren's volume is $A4", "src/sound/sound.cpp", "write_register(out, hw::kAudc2, 0xA3);", "write_register(out, hw::kAudc2, 0xA4);", "test_game", "vectors"),
    ("the palette is copied one colour off", "src/common/lowlevel.cpp", "ram_at(ram, static_cast<std::uint16_t>(0x08 + i)) = palette_colour(t, i);", "ram_at(ram, static_cast<std::uint16_t>(0x09 + i)) = palette_colour(t, i);", "test_game", "vectors"),
    ("the sprite memory clear stops one byte early", "src/common/lowlevel.cpp", "for (unsigned i = 0; i < 0x500; ++i) {", "for (unsigned i = 0; i < 0x4FF; ++i) {", "test_game", "vectors"),
    ("a ghost touches the player at 6 pixels instead of 5", "src/main_loop/main_loop.cpp", "kTouchDistance = 5;", "kTouchDistance = 6;", "test_main", "vectors"),
    ("the tunnel row of the touch test is $75", "src/main_loop/main_loop.cpp", "kTunnelRow = 0x74;", "kTunnelRow = 0x75;", "test_main", "vectors"),
    ("an eaten ghost gets mode $43", "src/main_loop/main_loop.cpp", "kModeEaten = 0x42;", "kModeEaten = 0x43;", "test_main", "vectors"),
    ("an eaten ghost's colour is $DD", "src/main_loop/main_loop.cpp", "kEatenColour = 0xDC;", "kEatenColour = 0xDD;", "test_main", "vectors"),
    ("the death waits 97 passes", "src/main_loop/main_loop.cpp", "ram.death_delay = 0x60;", "ram.death_delay = 0x61;", "test_main", "vectors"),
    ("the bonus score table is capped at level 11", "src/main_loop/main_loop.cpp", "kLastBonusLevel = 0x0C;", "kLastBonusLevel = 0x0B;", "test_main", "vectors"),
    ("the caught bonus tone starts at $79", "src/main_loop/main_loop.cpp", "ram.var_00d6 = 0x78;", "ram.var_00d6 = 0x79;", "test_main", "vectors"),
    ("the caught bonus score shows 65 passes", "src/main_loop/main_loop.cpp", "ram.var_0080 = 0x40;", "ram.var_0080 = 0x41;", "test_main", "vectors"),
    ("the second ghost eaten scores 5", "src/main_loop/main_loop.cpp", "ram.score_add[3] = 4;", "ram.score_add[3] = 5;", "test_main", "vectors"),
    ("the board flashes six times", "src/main_loop/main_loop.cpp", "ram.var_0031 = 7;", "ram.var_0031 = 6;", "test_main", "vectors"),
    ("the wait after a cleared board is 65 passes", "src/main_loop/main_loop.cpp", "ram.player_switch_delay = 0x40;", "ram.player_switch_delay = 0x41;", "test_main", "vectors"),
    ("the start sprites appear one step late", "src/main_loop/main_loop.cpp", "if (index == 0x28) {", "if (index == 0x29) {", "test_main", "vectors"),
    ("the start jingle's first volume is $A9", "src/main_loop/main_loop.cpp", "write_register(out, hw::kAudc1, 0xA8);", "write_register(out, hw::kAudc1, 0xA9);", "test_main", "vectors"),
    ("a touch needs one missile register, not both", "src/main_loop/main_loop.cpp", "(reads.m1pl & mask) != 0 && (reads.m2pl & mask) != 0", "(reads.m1pl & mask) != 0 || (reads.m2pl & mask) != 0", "test_main", "vectors"),
    ("the wall flashing colours are swapped", "src/main_loop/main_loop.cpp", "ram.color0 = (ram.var_0031 & 1) != 0 ? 0x0C : 0x86;", "ram.color0 = (ram.var_0031 & 1) != 0 ? 0x86 : 0x0C;", "test_main", "vectors"),
    ("the board-clear sequence does not ask for the intermission", "src/main_loop/main_loop.cpp", "        return StepResult::kIntermission;\n    default:", "        return StepResult::kDone;\n    default:", "test_main", "vectors"),
    ("the last scene's image address is $788E", "src/intermission/intermission.cpp", "c.work(0x14) = 0x8F;", "c.work(0x14) = 0x8E;", "test_intermission", "vectors"),
    ("the last scene ends one frame early", "src/intermission/intermission.cpp", "if (c.work(0x1E) == 0x13) {", "if (c.work(0x1E) == 0x14) {", "test_intermission", "vectors"),
    ("scene 2 stops after 8 steps", "src/intermission/intermission.cpp", "c.work(0x20) == 7", "c.work(0x20) == 8", "test_intermission", "vectors"),
    ("scene 2's second part begins one scroll step late", "src/intermission/intermission.cpp", "c.work(0x1B) == 0x13", "c.work(0x1B) == 0x12", "test_intermission", "vectors"),
    ("a scene lasts 59 sound steps", "src/intermission/intermission.cpp", "c.work(0x1E) != 0x3C", "c.work(0x1E) != 0x3B", "test_intermission", "vectors"),
    ("the last scene's sprite has 7 rows", "src/intermission/intermission.cpp", "c.work(0x0F) = 6;", "c.work(0x0F) = 7;", "test_intermission", "vectors"),
    ("the last scene's second image address is $787B", "src/intermission/intermission.cpp", "c.work(0x14) = 0x7A;", "c.work(0x14) = 0x7B;", "test_intermission", "vectors"),
    ("the playfield-colours handler address is one byte off", "src/intermission/intermission.cpp", "kPlayfieldColoursHandler = 0x751C;", "kPlayfieldColoursHandler = 0x751D;", "test_intermission", "vectors"),
    ("the odd scenes' display list is $7D", "src/intermission/intermission.cpp", "c.at(kDlRam + 0x15) = 0x7C;", "c.at(kDlRam + 0x15) = 0x7D;", "test_intermission", "vectors"),
    ("the playfield display-list interrupt is enabled with $C1", "src/intermission/intermission.cpp", "write_register(out, kNmien, 0xC0);", "write_register(out, kNmien, 0xC1);", "test_intermission", "vectors"),
    ("the movie after level 4 is after level 5", "src/intermission/intermission.cpp", "level == 4)", "level == 5)", "test_intermission", "vectors"),
    ("the movie after level 16 is after level 17", "src/intermission/intermission.cpp", "level == 12 || level == 16", "level == 12 || level == 17", "test_intermission", "vectors"),
    ("the sound sequencer starts at the sixth call", "src/sound/sound.cpp", "if (ram.pass_counter >= 4) {", "if (ram.pass_counter >= 5) {", "test_intermission", "vectors"),
    ("the fine scroll has two phases instead of four", "src/intermission/intermission.cpp", "c.work(0x1A) & 0x03;", "c.work(0x1A) & 0x01;", "test_intermission", "vectors"),
    ("the second sprite's players are 9 apart", "src/intermission/intermission.cpp", "static_cast<std::uint8_t>(position + 8)", "static_cast<std::uint8_t>(position + 9)", "test_intermission", "vectors"),
    ("the image is drawn into page $26", "src/intermission/intermission.cpp", "c.at(0x47) = 0x25;", "c.at(0x47) = 0x26;", "test_intermission", "vectors"),
    ("the blank display list is at $8700", "src/common/lowlevel.cpp", "ram_at(ram, 0x06) = 0x86;", "ram_at(ram, 0x06) = 0x87;", "test_intermission", "vectors"),
    ("a frame wraps one step late", "src/intermission/intermission.cpp", "c.work(9 + x) >= c.work(0x0B + x)", "c.work(9 + x) > c.work(0x0B + x)", "test_intermission", "vectors"),
    ("the row offset of the sprite is $29", "src/intermission/intermission.cpp", "static_cast<std::uint8_t>(0x28 - c.work(0x0F))", "static_cast<std::uint8_t>(0x29 - c.work(0x0F))", "test_intermission", "vectors"),
    ("the scroll accumulator starts at $FE", "src/intermission/intermission.cpp", "c.work(0x18) = 0xFF;", "c.work(0x18) = 0xFE;", "test_intermission", "vectors"),
    ("a key needs 11 frames since the last", "src/interrupts/interrupts.cpp", "kKeyDebounce = 10;", "kKeyDebounce = 11;", "test_front", "vectors"),
    ("the game level wraps at $0E", "src/interrupts/interrupts.cpp", "if (ram.game_level == 0x0D) {", "if (ram.game_level == 0x0E) {", "test_front", "vectors"),
    ("the game level is made even from level 4", "src/interrupts/interrupts.cpp", "if (ram.game_level >= 3) {", "if (ram.game_level >= 4) {", "test_front", "vectors"),
    ("the game screen's first interrupt selects font $31", "src/interrupts/interrupts.cpp", "write_register(out, hw::kChbase, 0x30);", "write_register(out, hw::kChbase, 0x31);", "test_front", "vectors"),
    ("the title screen's first interrupt selects font $19", "src/interrupts/interrupts.cpp", "write_register(out, hw::kChbase, 0x18);", "write_register(out, hw::kChbase, 0x19);", "test_front", "vectors"),
    ("the intermission interrupt selects font $7D", "src/interrupts/interrupts.cpp", "write_register(out, hw::kChbase, 0x7C);", "write_register(out, hw::kChbase, 0x7D);", "test_front", "vectors"),
    ("the intermission colours are read with stride 5", "src/interrupts/interrupts.cpp", "table::kPlayfieldColours + column * 6 + scene", "table::kPlayfieldColours + column * 5 + scene", "test_front", "vectors"),
    ("the vertical blank selects font $F9", "src/interrupts/interrupts.cpp", "write_register(out, hw::kChbase, 0xF8);", "write_register(out, hw::kChbase, 0xF9);", "test_front", "vectors"),
    ("the pause flag toggles with $7F", "src/interrupts/interrupts.cpp", "ram.pause_flag ^ 0xFF", "ram.pause_flag ^ 0x7F", "test_front", "vectors"),
    ("the one-player label glyph is $13", "src/frontend/frontend.cpp", "screen(ram, 0x91) = 0x12;", "screen(ram, 0x91) = 0x13;", "test_front", "vectors"),
    ("the menu's first mark is $27", "src/frontend/frontend.cpp", "screen(ram, 0x8D) = 0x26;", "screen(ram, 0x8D) = 0x27;", "test_front", "vectors"),
    ("the second player's score marker is $11", "src/frontend/frontend.cpp", "ram.score_line[0x4B] = 0x10;", "ram.score_line[0x4B] = 0x11;", "test_front", "vectors"),
    ("the 1-2 text is one cell right", "src/frontend/frontend.cpp", "table::kTextPress12, 16, 0x7A);", "table::kTextPress12, 16, 0x7B);", "test_front", "vectors"),
    ("a wrong credit key restarts the count at 1", "src/frontend/frontend.cpp", "ram.key_events = 0;", "ram.key_events = 1;", "test_front", "vectors"),
    ("the credit screen shows after the 5th key", "src/frontend/frontend.cpp", "if (events == 6) {", "if (events == 5) {", "test_front", "vectors"),
    ("the title display list is $DE", "src/frontend/frontend.cpp", "ram_at(ram, 0x05) = 0xDF; // SDLSTL", "ram_at(ram, 0x05) = 0xDE; // SDLSTL", "test_front", "vectors"),
    ("the pass sets COLPF1 to $FE", "src/main_loop/main_loop.cpp", "write_register(out, hw::kColpf1, 0xFF);", "write_register(out, hw::kColpf1, 0xFE);", "test_front", "vectors"),
    ("the attract counter is set when the start screen shows", "src/main_loop/main_loop.cpp", "if (ram.var_0028 == 0) {", "if (ram.var_0028 != 0) {", "test_front", "vectors"),
    ("a new game starts the title run with 3", "src/main_loop/main_loop.cpp", "ram.var_0024 = 2;", "ram.var_0024 = 3;", "test_front", "vectors"),
    ("a new game's priority is $12", "src/main_loop/main_loop.cpp", "write_register(out, hw::kPrior, 0x11);", "write_register(out, hw::kPrior, 0x12);", "test_front", "vectors"),
    ("a new game's interrupt vector is $854E", "src/main_loop/main_loop.cpp", "ram_at(ram, 0x0206) = 0x4F;", "ram_at(ram, 0x0206) = 0x4E;", "test_front", "vectors"),
    ("a new game's display list is $9E01", "src/main_loop/main_loop.cpp", "ram_at(ram, 0x06) = 0x9F; // SDLSTH", "ram_at(ram, 0x06) = 0x9E; // SDLSTH", "test_front", "vectors"),
    ("the interrupt mask shadow is $41", "src/boot/boot.cpp", "ram.pokmsk = 0x40;", "ram.pokmsk = 0x41;", "test_front", "vectors"),
    ("IRQEN is $41", "src/boot/boot.cpp", "write_register(out, kIrqen, 0x40);", "write_register(out, kIrqen, 0x41);", "test_front", "vectors"),
    ("the DMA shadow is $3F", "src/boot/boot.cpp", "ram_at(ram, 0x07) = 0x3E;", "ram_at(ram, 0x07) = 0x3F;", "test_front", "vectors"),
    ("the player/missile memory is at $2100", "src/boot/boot.cpp", "write_register(out, hw::kPmbase, 0x20);", "write_register(out, hw::kPmbase, 0x21);", "test_front", "vectors"),
    ("the high score's last digit is cleared", "src/boot/boot.cpp", "if (x < 0x39 || x >= 0x3F) {", "if (x < 0x39 || x >= 0x3E) {", "test_front", "vectors"),
    ("the pass counter shadow is one off", "src/boot/boot.cpp", "ram.pass_counter - 1)", "ram.pass_counter + 1)", "test_front", "vectors"),
    ("the zero page is cleared from $21", "src/boot/boot.cpp", "for (unsigned x = 0x20; x < 0x100; ++x) {", "for (unsigned x = 0x21; x < 0x100; ++x) {", "test_front", "vectors"),
    ("decoder B leaves DecodeTemp 2", "src/boot/boot.cpp", "ram.decode_temp = decoder_a ? 0xFF : 0x03;", "ram.decode_temp = decoder_a ? 0xFF : 0x02;", "test_front", "vectors"),
    ("decoder B's end pointer is one past the terminator", "src/common/decode.cpp", "*end = static_cast<std::uint16_t>(p - 1);", "*end = p;", "test_front", "vectors"),
    ("the vertical-blank vector is $85D2", "src/boot/boot.cpp", "ram_at(ram, 0x0204) = 0xD1;", "ram_at(ram, 0x0204) = 0xD2;", "test_front", "vectors"),
    ("a cold start clears the wrong high-score bytes", "src/boot/boot.cpp", "ram.score_line[0x39 + x] = 0;", "ram.score_line[0x3A + x] = 0;", "test_front", "vectors"),
    ("the raw glyphs go one byte off", "src/boot/boot.cpp", "kRawGlyphsTarget = 0x18A8;", "kRawGlyphsTarget = 0x18A9;", "test_front", "vectors"),
    ("the title state is set to 2", "src/boot/boot.cpp", "++ram.title_state;", "ram.title_state += 2;", "test_front", "vectors"),
    ("the playfield starts at colour clock $31", "hw/src/gtia.cpp", "kPlayfieldLeft = 0x30;", "kPlayfieldLeft = 0x31;", "test_hw", "captures"),
    ("a missile's left clock is taken from the wrong bit", "hw/src/gtia.cpp", "if ((bits & 2) != 0) {", "if ((bits & 1) != 0) {", "test_hw", "captures"),
    ("a missile's right clock is two clocks from its position", "hw/src/gtia.cpp", "hposm_[n] + 1] = true;", "hposm_[n] + 2] = true;", "test_hw", "captures"),
    ("the missile memory starts one byte early", "hw/src/gtia.cpp", "base + 0x300 + s", "base + 0x2FF + s", "test_hw", "captures"),
    ("the players are 128 bytes apart in memory", "hw/src/gtia.cpp", "base + 0x400 + 0x100 * k + s", "base + 0x400 + 0x80 * k + s", "test_hw", "captures"),
    ("a glyph with bit 7 collides with PF2 instead of PF3", "hw/src/gtia.cpp", "(code & 0x80) != 0 ? 8 : 4", "(code & 0x80) != 0 ? 4 : 8", "test_hw", "captures"),
    ("pixel value 2 sets PF2", "hw/src/gtia.cpp", "m2pf_ = static_cast<std::uint8_t>(m2pf_ | 2);", "m2pf_ = static_cast<std::uint8_t>(m2pf_ | 4);", "test_hw", "captures"),
    ("HITCLR leaves M2PF alone", "hw/src/gtia.cpp", "m1pl_ = m2pl_ = m2pf_ = 0;", "m1pl_ = m2pl_ = 0;", "test_hw", "captures"),
    ("the collisions are computed with DMA off", "hw/src/gtia.cpp", "!= 0x0C) {", "== 0x0C) {", "test_hw", "captures"),
    ("a blank-line instruction skips one line too many", "hw/src/antic.cpp", "scan += ((instruction >> 4) & 7) + 1;", "scan += ((instruction >> 4) & 7) + 2;", "test_hw", "captures"),
    ("POKEY's feedback taps bit 0 and bit 4", "hw/src/pokey.cpp", "(s ^ (s >> 5)) & 1u", "(s ^ (s >> 4)) & 1u", "test_hw", "captures"),
    ("RANDOM shows bits 8 to 15", "hw/include/pm/hw/pokey.hpp", "state_ >> 9", "state_ >> 8", "test_hw", "captures"),
    ("a frame has 113 cycles a line", "hw/include/pm/hw/pokey.hpp", "kCyclesPerFrame = 262 * 114;", "kCyclesPerFrame = 262 * 113;", "test_hw", "captures"),
    ("the frame counter advances by two", "hw/src/hardware.cpp", "++frame_;", "frame_ += 2;", "test_hw", "captures"),
    ("the 64 kHz prescaler has another phase", "hw/include/pm/hw/audio.hpp", "kPrescalerPhase = 22;", "kPrescalerPhase = 23;", "test_audio", "captures"),
    ("the prescaler divides by 27", "hw/src/audio.cpp", "kPrescaler64 = 28;", "kPrescaler64 = 27;", "test_audio", "captures"),
    ("the 15 kHz prescaler divides by 113", "hw/src/audio.cpp", "kPrescaler15 = 114;", "kPrescaler15 = 113;", "test_audio", "captures"),
    ("the machine-clock divider adds 2 to AUDF", "hw/src/audio.cpp", "? 3u : 0u", "? 2u : 0u", "test_audio", "captures"),
    ("the 16-bit divider at the machine clock adds 6", "hw/src/audio.cpp", "? 7 : 1", "? 6 : 1", "test_audio", "captures"),
    ("a pure tone does not toggle", "hw/src/audio.cpp", "out_[channel] = !out_[channel];", "out_[channel] = true;", "test_audio", "captures"),
    ("the 5-bit polynomial gates when bit 7 is set", "hw/src/audio.cpp", "(audc & 0x80) != 0 || (poly5_ & 1) != 0", "(audc & 0x80) == 0 || (poly5_ & 1) != 0", "test_audio", "captures"),
    ("the 4-bit polynomial feeds back from bit 2", "hw/src/audio.cpp", "(poly4_ ^ (poly4_ >> 1)) & 1u", "(poly4_ ^ (poly4_ >> 2)) & 1u", "test_audio", "captures"),
    ("the 9-bit polynomial has no feedback tap", "hw/src/audio.cpp", "(poly9_ ^ (poly9_ >> 5)) & 1u", "poly9_ & 1u", "test_audio", "captures"),
    ("the 17-bit polynomial feeds back from bit 4", "hw/src/audio.cpp", "(poly17_ ^ (poly17_ >> 5)) & 1u", "(poly17_ ^ (poly17_ >> 4)) & 1u", "test_audio", "captures"),
    ("the high-pass latch takes channel 2", "hw/src/audio.cpp", "hp_[0] = out_[0];", "hp_[0] = out_[1];", "test_audio", "captures"),
    ("forced volume applies when the bit is clear", "hw/src/audio.cpp", "(audc_[k] & 0x10) != 0 || high", "(audc_[k] & 0x10) == 0 || high", "test_audio", "captures"),
    ("a write is applied at the cycle of its scan line times 28", "hw/src/audio.cpp", "scan_line) * kPrescaler15;", "scan_line) * kPrescaler64;", "test_audio", "captures"),
    ("the speed table address is one byte off", "include/pm/tables.hpp", "kSpeed = 0x99FD;", "kSpeed = 0x99FE;", "test_tables", "tables"),
    # Step 51: the video model against Altirra's pictures (and the synthetic tests of what the game does not show)
    ("the playfield starts one colour clock late", "hw/src/video.cpp", "kPlayfieldLeft = 2 * 0x30;", "kPlayfieldLeft = 2 * 0x31;", "test_video", "scenes"),
    ("the playfield ends one colour clock early", "hw/src/video.cpp", "kPlayfieldRight = 2 * 0xD0;", "kPlayfieldRight = 2 * 0xCF;", "test_video", "scenes"),
    ("mode 4 ignores bit 7 of the character", "hw/src/video.cpp", "value == 3 && (code & 0x80) != 0 ? 3 : value - 1", "value == 3 ? 2 : value - 1", "test_video", "scenes"),
    ("hires text takes the luminance of playfield 2", "hw/src/video.cpp", "(gtia_[kColpf0 + 1] & 0x0F)", "(gtia_[kColpf0 + 2] & 0x0F)", "test_video", "scenes"),
    ("mode 7 does not double its lines", "hw/src/video.cpp", "info.glyph_line / 2u : info.glyph_line", "info.glyph_line : info.glyph_line", "test_video", "scenes"),
    ("mode 6 takes the colour from bits 5-4", "hw/src/video.cpp", "const unsigned which = code >> 6;", "const unsigned which = (code >> 4) & 3u;", "test_video", "scenes"),
    ("CHACTL bit 1 does not invert", "hw/src/video.cpp", "(((antic_[kChactl] & 2) != 0) ? on ^ 1u : on)", "on", "test_video", "scenes"),
    ("CHACTL bit 0 does not blank", "hw/src/video.cpp", "(antic_[kChactl] & 1) != 0 ? 0 :", "false ? 0 :", "test_video", "scenes"),
    ("a player of double width is as wide as a normal one", "hw/src/video.cpp", "(bits & 3) == 1 ? 2 : 1", "(bits & 3) == 1 ? 1 : 1", "test_video", "scenes"),
    ("a quadruple player is double", "hw/src/video.cpp", "(bits & 3) == 3 ? 4 :", "(bits & 3) == 3 ? 2 :", "test_video", "scenes"),
    ("a missile takes its pair of bits the wrong way round", "hw/src/video.cpp", "== 0 ? 1u : 0u", "== 0 ? 0u : 1u", "test_video", "scenes"),
    ("priority 4 puts the players in front", "hw/src/video.cpp", "{PF0, PF1, PF2, PF3, P0, P1, P2, P3, BK},", "{P0, P1, P2, P3, PF0, PF1, PF2, PF3, BK},", "test_video", "scenes"),
    ("player 1 is in front of player 0", "hw/src/video.cpp", "{P0, P1, P2, P3, PF0, PF1, PF2, PF3, BK},", "{P1, P0, P2, P3, PF0, PF1, PF2, PF3, BK},", "test_video", "scenes"),
    ("the fifth-player bit does nothing", "hw/src/video.cpp", "if ((gtia_[kPrior] & 0x10) != 0) {", "if (false) {", "test_video", "scenes"),
    ("player DMA ignores GRACTL", "hw/src/video.cpp", "(antic_[kDmactl] & 8) != 0 && (gtia_[kGractl] & 2) != 0", "(antic_[kDmactl] & 8) != 0", "test_video", "scenes"),
    ("double-line resolution uses the scan line as the index", "hw/src/video.cpp", "single ? line : line / 2", "line", "test_video", "scenes"),
    ("the player memory is 128 bytes per player", "hw/src/video.cpp", "0x400u + 0x100u * k", "0x400u + 0x80u * k", "test_video", "scenes"),
    ("the screen address does not wrap at 4 KB", "hw/src/video.cpp", "(info.row_address & 0xF000u) | ((info.row_address + index) & 0xFFFu)", "(info.row_address + index)", "test_video", "scenes"),
    ("a register write takes effect one cycle late", "hw/include/pm/hw/video.hpp", "kWriteLatency = 4;", "kWriteLatency = 8;", "test_video", "scenes"),
    ("the picture starts one colour clock to the right", "hw/include/pm/hw/video.hpp", "kPictureLeft = 88;", "kPictureLeft = 90;", "test_video", "scenes"),
    ("a blank-lines instruction is one line short", "hw/src/antic.cpp", "scan += ((instruction >> 4) & 7) + 1;", "scan += ((instruction >> 4) & 7);", "test_video", "scenes"),
    ("a mode-2 row is 20 bytes", "hw/src/antic.cpp", "default:\n        return 40;", "default:\n        return 20;", "test_video", "scenes"),
    ("the second half of the cartridge is read from the first", "hw/src/antic.cpp", "(address >= 0x8000 ? 0x2000u : 0u)", "0u", "test_video", "scenes"),
    # Step 52: the frame driver against Altirra's frames (and its pictures)
    ("the pass after an intermission waits for the next frame", "hw/src/machine.cpp", "if (in_intermission_ && run_movie(out)) {", "if (in_intermission_ && run_movie(out) && false) {", "test_machine", "frames"),
    ("the pots are not written to $11-$18", "hw/src/machine.cpp", "= input.pots[i];", "= 0;", "test_machine", "frames"),
    ("the vertical blank runs only when CRITIC is set", "hw/src/machine.cpp", "ram_at(ram_, kCritic) == 0", "ram_at(ram_, kCritic) != 0", "test_machine", "frames"),
    ("the START key does not start a game", "hw/src/machine.cpp", "if (action != interrupts::KeyAction::kNone) {", "if (false) {", "test_machine", "frames"),
    ("the game's display-list handler is not called", "hw/src/machine.cpp", "kHandlerGame = 0x854F;", "kHandlerGame = 0x854E;", "test_machine", "frames"),
    ("the handler's writes after a wait are made in the middle of the line", "hw/src/machine.cpp", "kCycleAfterWait = 108;", "kCycleAfterWait = 60;", "test_machine", "frames"),
    ("the handler's writes are a line late", "hw/src/machine.cpp", "line + (group == 0 ? 0 : group - 1)", "line + group", "test_machine", "frames"),
    ("the game handler's first write is not after a wait", "hw/src/machine.cpp", "out.writes[0].address != kWsync ? 1 : 0", "out.writes[0].address != kWsync ? 0 : 0", "test_machine", "frames"),
    ("the colour shadows are read one byte late in the vertical blank", "hw/src/machine.cpp", "static_cast<std::uint16_t>(kShadowColours + k)", "static_cast<std::uint16_t>(kShadowColours + k + 1)", "test_machine", "frames"),
    ("the colour shadows start one byte late", "hw/src/machine.cpp", "kShadowColours = 0x08;", "kShadowColours = 0x09;", "test_machine", "frames"),
    ("the collisions are not shown after the pass", "hw/src/machine.cpp", "hardware_.end_pass(out, ram_, tables_);", "(void)0;", "test_machine", "frames"),
    ("the sound of a frame is not returned", "hw/src/machine.cpp", "return produced;", "return 0;", "test_machine", "frames"),
    ("HSCROL does not shift the data", "hw/src/video.cpp", "32u - 2u * (antic_[kHscrol] & 15u)", "32u", "test_video", "scenes"),
    ("fine scrolling fetches a normal-width row", "hw/src/antic.cpp", "if ((instruction & 0x10) != 0 && fetch < 3) {", "if (false && fetch < 3) {", "test_video", "scenes"),
    ("the firmware starts one page late", "hw/src/antic.cpp", "address >= 0xF800 && firmware", "address >= 0xF900 && firmware", "test_video", "scenes"),
    # Step 56: the timing shadow (the original's program run for its timing) against Altirra's checkpoints, and the frame driver against its frames
    ("the vertical blank's NMI is raised one cycle late", "hw/src/shadow.cpp", "kVbiCycle = 8;", "kVbiCycle = 9;", "test_shadow", "timing"),
    ("an NMI needs a cycle more of lead", "hw/src/shadow.cpp", "kNmiLead = 2;", "kNmiLead = 3;", "test_shadow", "timing"),
    ("WSYNC releases the processor a cycle early", "hw/src/shadow.cpp", "kWsyncRelease = 105;", "kWsyncRelease = 104;", "test_shadow", "timing"),
    ("the memory refresh is one cycle late", "hw/src/shadow.cpp", "dma_[25 + 4 * k] = 1;", "dma_[26 + 4 * k] = 1;", "test_shadow", "timing"),
    ("the player DMA takes three cycles", "hw/src/shadow.cpp", "for (unsigned k = 2; k < 6; ++k) {", "for (unsigned k = 2; k < 5; ++k) {", "test_shadow", "timing"),
    ("the missile DMA is not made", "hw/src/shadow.cpp", "dma_[0] = 1; // missile", "dma_[0] = 0; // missile", "test_shadow", "timing"),
    ("the display-list instruction is fetched for free", "hw/src/shadow.cpp", "dma_[1] = 1; // display list instruction", "dma_[1] = 0; // display list instruction", "test_shadow", "timing"),
    ("a write does not wait for ANTIC", "hw/src/shadow.cpp", "stall_for_dma_and_wsync(); // the 5200's processor (SALLY) is halted on any bus cycle, not only on reads", "// no stall on a write", "test_shadow", "timing"),
    ("RANDOM is read one cycle later", "hw/src/shadow.cpp", "return random_at(now_);", "return random_at(now_ + 1);", "test_machine", "frames"),
    ("the pots read the wrong register", "hw/src/shadow.cpp", "return pots_[reg];", "return pots_[reg ^ 2];", "test_machine", "frames"),
    ("ADC leaves the carry alone", "hw/src/cpu6502.cpp", "c = t > 0xFF;\n        a = static_cast<std::uint8_t>(t);", "a = static_cast<std::uint8_t>(t);", "test_shadow", "timing"),
    ("a taken branch costs no extra cycle", "hw/src/cpu6502.cpp", "            bus.dummy_read(pc);\n            if ((target & 0xFF00) != (pc & 0xFF00)) {", "            if ((target & 0xFF00) != (pc & 0xFF00)) {", "test_shadow", "timing"),
    ("a branch to the same page polls the interrupt as any other", "hw/src/cpu6502.cpp", "                no_interrupt_poll = true;", "                no_interrupt_poll = false;", "test_shadow", "timing"),
    ("the machine runs a pass in every frame", "hw/src/machine.cpp", "bool pass_due = !in_intermission_ && (!shadow_on_ || shadow_pass_);", "bool pass_due = !in_intermission_;", "test_machine", "frames"),
    ("START is not delivered to the shadow", "hw/src/machine.cpp", "observer.key = key;", "observer.key = kNoKey;", "test_machine", "frames"),
    ("the shadow does not get the pots", "hw/src/machine.cpp", "shadow_.set_pots(input.pots);", "(void)input;", "test_machine", "frames"),
    ("RANDOM is not taken from the shadow", "hw/src/machine.cpp", "hardware_.set_random(observer.random);", "(void)observer;", "test_machine", "frames"),
    ("the core's start does not wait for the original's", "hw/src/machine.cpp", "} else if (start_pending_ && !shadow_pass_) {", "} else if (false) {", "test_machine", "frames"),
    # Step 59: the smoothing of motion
    ("a sprite is drawn forward of where it was instead of back from where it is", "hw/src/interpolator.cpp", "-(1.0 - t) * s.move_x +", "(1.0 - t) * s.move_x +", "test_interpolator", "play"),
    ("a sprite may move only a pixel between two frames and be the same", "hw/src/interpolator.cpp", "kMaxMoveX = 8.0;", "kMaxMoveX = 0.5;", "test_interpolator", "play"),
    ("a sprite is paired with a sprite of another player", "hw/src/interpolator.cpp", "return ((previous_.sprites[y][x] >> player) & 1) != 0;\n    };\n    for (std::size_t i = 0; i < (follow ? current_sprites_.size() : 0); ++i) {\n        const Sprite &c = current_sprites_[i];\n        const double cx = (c.left + c.right) / 2.0, cy = (c.top + c.bottom) / 2.0;\n        for (std::size_t j = 0; j < previous_sprites_.size(); ++j) {\n            const Sprite &p = previous_sprites_[j];\n            if (p.player != c.player) {", "return (static_cast<void>(player), previous_.sprites[y][x] != 0);\n    };\n    for (std::size_t i = 0; i < (follow ? current_sprites_.size() : 0); ++i) {\n        const Sprite &c = current_sprites_[i];\n        const double cx = (c.left + c.right) / 2.0, cy = (c.top + c.bottom) / 2.0;\n        for (std::size_t j = 0; j < previous_sprites_.size(); ++j) {\n            const Sprite &p = previous_sprites_[j];\n            if (false) {", "test_interpolator", "play"),
    ("the playfield never hides a sprite", "hw/src/interpolator.cpp", "const unsigned pf = current_.pf_class[cy][cx];", "const unsigned pf = 4;", "test_interpolator", "play"),
    ("the fifth player's missiles are not a sprite", "hw/src/video.cpp", "bits | (fifth ? 0x10u : 0u)", "bits", "test_interpolator", "play"),
    ("the picture's playfield layer is the whole picture", "hw/src/video.cpp", "layers->background[row][x] = static_cast<std::uint8_t>(pf_colour & 0xFE);", "layers->background[row][x] = static_cast<std::uint8_t>(result & 0xFE);", "test_interpolator", "play"),
    ("a pixel of a sprite is numbered in 16 bits", "hw/src/interpolator.cpp", "const std::uint32_t cell = stack.back();", "const std::uint16_t cell = stack.back();", "test_interpolator", "play"),
    ("the screen saver does not clamp ATRACT", "hw/src/machine.cpp", "ram_at(ram_, kAtract) = 0x80;", "ram_at(ram_, kAtract) = 0x00;", "test_machine", "frames"),
    ("the screen saver keeps the low luminance bit", "hw/src/machine.cpp", "(shadow ^ rtclok_high) & 0xF6", "(shadow ^ rtclok_high) & 0xF7", "test_machine", "frames"),
]


def source_mutation(rel, old, new, test, which):
    """Compile a mutated copy of the core (and of the hardware subsystems) with one test and run it; True when the test fails."""
    d = tempfile.mkdtemp(prefix="src_mut_")
    for part in ("core", "hw"):
        shutil.copytree(os.path.join(ROOT, "src", "port", part), os.path.join(d, part))
    part = "hw" if rel.startswith("hw/") else "core"
    f = os.path.join(d, part, *(rel[3:] if part == "hw" else rel).split("/"))
    text = open(f, encoding="utf-8").read()
    if old not in text:
        return False
    open(f, "w", encoding="utf-8").write(text.replace(old, new, 1))
    srcs = []
    for p in ("core", "hw"):
        srcs += glob.glob(os.path.join(d, p, "src", "*.cpp")) + glob.glob(os.path.join(d, p, "src", "*", "*.cpp"))
    exe = os.path.join(d, test + ".exe")
    rc, o = run(["g++", "-std=c++17", "-O1", "-I", os.path.join(d, "core", "include"), "-I", os.path.join(d, "hw", "include"), "-I", os.path.join(ROOT, "tests")] + srcs + [os.path.join(ROOT, "tests", test + ".cpp"), "-o", exe])
    if rc != 0:
        return False                      # a mutation that does not compile is not a detection of the oracle
    args = {"vectors": [os.path.join(ROOT, "Pac-Man.a52"), os.path.join(ROOT, "analysis", "step39", "vectors.txt")],
            "images": [os.path.join(ROOT, "Pac-Man.a52"), os.path.join(ROOT, "analysis")],
            "tables": [os.path.join(ROOT, "Pac-Man.a52"), os.path.join(ROOT, "analysis", "step39", "tables.txt")],
            "captures": [os.path.join(ROOT, "Pac-Man.a52"), os.path.join(ROOT, "analysis", "step49", "captures.txt")],
            "scenes": [os.path.join(ROOT, "Pac-Man.a52"), os.path.join(ROOT, "5200.rom"), os.path.join(ROOT, "analysis", "step51")],
            "frames": [os.path.join(ROOT, "Pac-Man.a52"), os.path.join(ROOT, "5200.rom"), os.path.join(ROOT, "analysis", "step28", "entry", "ram.bin"), os.path.join(ROOT, "analysis", "step52"), os.path.join(ROOT, "analysis", "step51"), os.path.join(ROOT, "analysis", "step49", "captures.txt")],
            "play": [os.path.join(ROOT, "Pac-Man.a52"), os.path.join(ROOT, "5200.rom")],
            "timing": [os.path.join(ROOT, "Pac-Man.a52"), os.path.join(ROOT, "5200.rom"), os.path.join(ROOT, "analysis", "step56"), os.path.join(ROOT, "analysis", "step49", "captures.txt"), os.path.join(ROOT, "analysis", "step28", "entry", "ram.bin")]}[which]
    rc, _ = run([exe] + args)
    return rc == 1


def main(argv):
    presets = PRESETS
    if "--presets" in argv:
        presets = argv[argv.index("--presets") + 1].split(",")
    if "--mutations" in argv:
        out = mutations()
        for label, rel, old, new, test, which in SOURCE_MUTATIONS:
            out.append((label + " (caught by " + test + ")", source_mutation(rel, old, new, test, which)))
        for label, ok in out:
            print(("PASS " if ok else "FAIL ") + label)
        return 0 if all(o[1] for o in out) else 1
    fail = 0
    for n, ok, t in checks(presets, "--clean" in argv):
        print(("PASS " if ok else "FAIL ") + n + " :: " + t)
        fail += not ok
    print("RESULT:", "PASS" if not fail else "FAIL (%d)" % fail)
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
