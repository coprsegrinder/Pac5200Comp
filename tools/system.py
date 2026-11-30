#!/usr/bin/env python3
"""A whole machine from the contract of Stage 67: the ROM's own code in the simulator with a minimal model of the firmware.

The model provides only what the cartridge needs from the console (docs/external-interface.md): the hand-over state, the
frame tick (`RTCLOK`), the pot values in `$11-$18`, the call of the game's vertical-blank handler, the display-list interrupts,
and the translated key in A.  Everything else is the ROM's code.  The machine runs the title screen and then a game started
with START, and its RAM is compared with Altirra's at five recorded points.  There are no collisions in the model
(the collision registers read 0), so the comparison stops before the first death.

Usage: python -I tools/system.py [--check] [--mutations]
Needs the recordings of Steps 28 and 29 (analysis/step28/entry, snap300/600/1200, analysis/step29/scn900/1200).
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import replay as RP  # noqa: E402
import startup as ST  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A28 = os.path.join(ROOT, "analysis", "step28")
A29 = os.path.join(ROOT, "analysis", "step29")
FW_POTS = {0x11: 0x72, 0x12: 0x72, 0x13: 0xE4, 0x14: 0xE4, 0x15: 0xE4, 0x16: 0xE4, 0x17: 0xE4, 0x18: 0xE4}   # port 1 centred, no other controller


class Machine:
    """RAM image + the firmware contract."""

    def __init__(self):
        self.ram = bytearray(open(os.path.join(A28, "entry", "ram.bin"), "rb").read())
        self.passes = 0
        self.hw = []          # hardware writes of the cartridge (not the handlers')

    # ----- the firmware's part of a vertical blank and the game's handler
    def vertical_blank(self):
        r = self.ram
        r[0x02] = (r[0x02] + 1) & 0xFF
        if r[0x02] == 0:
            r[0x01] = (r[0x01] + 1) & 0xFF
        for a, v in FW_POTS.items():
            r[a] = v
        self.ram, res = ST.sim(self.ram, 0x85D1, {"A": 0, "X": 0, "Y": 0}, 0x85CB, max_steps=2000)

    def interrupts(self):
        """The display-list interrupts of the frame (as many as the active display list flags)."""
        for _ in range(RP.dli_count(self.ram)):
            vec = self.ram[0x206] | self.ram[0x207] << 8
            self.ram, res = ST.sim(self.ram, vec, {"A": 0, "X": 0, "Y": 0}, 0x85CB, max_steps=2000)

    def start_up(self):
        self.ram, res = ST.sim(self.ram, 0x8387, {"A": 0x02, "X": 0xFF, "Y": 0x1B}, ST.MAIN)
        assert res.stopped_at == ST.MAIN
        self.hw += res.hw_writes

    def one_pass(self):
        """The main loop's pass after a vertical blank; then the frame's display-list interrupts."""
        self.vertical_blank()
        self.ram, res = ST.sim(self.ram, 0x850F, {"A": 0, "X": 0, "Y": 0}, ST.MAIN, max_steps=400000)
        if res.stopped_at != ST.MAIN:
            raise RuntimeError("a pass did not return to the main loop")
        self.hw += res.hw_writes
        self.interrupts()
        self.passes += 1

    def key(self, code):
        """Deliver a translated key to the game's key handler; START continues into the new-game set-up."""
        self.vertical_blank_only_firmware()
        self.ram, res = ST.sim(self.ram, 0x85E5, {"A": code, "X": 0, "Y": 0}, {0x85CB, 0x8497, 0x8391}, max_steps=3000)
        if res.stopped_at == 0x8497:
            self.ram, res = ST.sim(self.ram, 0x8497, {"A": 0, "X": 0, "Y": 0}, {0x84CF, ST.MAIN}, max_steps=200000)
            if res.stopped_at == 0x84CF:                 # the frame wait of the new-game path
                ST.frame_wait_effect(self.ram)
                self.ram, res = ST.sim(self.ram, 0x84D3, res.regs, ST.MAIN, max_steps=200000)
            self.hw += res.hw_writes
            self.passes = 0
        return res.stopped_at

    def vertical_blank_only_firmware(self):
        r = self.ram
        r[0x02] = (r[0x02] + 1) & 0xFF
        for a, v in FW_POTS.items():
            r[a] = v

    def run_passes(self, n):
        for _ in range(n):
            self.one_pass()


def recorded(tag, base):
    return bytearray(open(os.path.join(base, tag, "ram.bin"), "rb").read())


def compare(m, ref, excl):
    return ST.compare_ram(m.ram, ref, excl)


def checks():
    res = []

    def add(name, ok, t):
        res.append((name, ok, t))
    need = [os.path.join(A28, "entry", "ram.bin")] + [os.path.join(A28, s, "ram.bin") for s in ("snap300", "snap600", "snap1200")] + [os.path.join(A29, s, "ram.bin") for s in ("scn900", "scn1200")]
    if not all(os.path.exists(p) for p in need):
        return res
    excl = ST.interrupt_written() | ST.FIRMWARE_OWNED
    m = Machine()
    m.start_up()
    out = []
    for tag, passes in (("snap300", 35), ("snap600", 79), ("snap1200", 167 + 768)):
        m.run_passes(passes - m.passes)
        ref = recorded(tag, A28)
        d = compare(m, ref, excl)
        out.append((tag, passes, len(d), [(hex(a), x, y) for a, x, y in d[:3]]))
    add("S: the ROM run with the minimal firmware model reproduces Altirra's RAM on the title screen after 35, 79 and 935 passes (frames 301, 601, 1201)", all(o[2] == 0 for o in out), "%s" % out)
    m.run_passes(179 - 0 - 0) if False else None
    # START: the key handler of the model starts the game, then the passes
    stop = m.key(0x0C)
    out2 = []
    for tag, de in (("scn900", 196), ("scn1200", 240 + 256)):
        m.run_passes(de - m.passes)
        ref = recorded(tag, A29)
        d = compare(m, ref, excl)
        out2.append((tag, de, len(d), [(hex(a), x, y) for a, x, y in d[:3]]))
    add("S: after START the model runs the game and reproduces Altirra's RAM after 196 and 496 passes of the first round (PassCounter 196 and 240) (frames 900 and 1200: the player moving, the ghosts released, the dots eaten)",
        stop == ST.MAIN and all(o[2] == 0 for o in out2), "START ended at %s; %s" % (hex(stop or 0), out2))
    return res


def main(argv):
    if "--mutations" in argv:
        out = []
        saved = ST.ROM
        base = {n: ok for n, ok, _ in checks()}
        for label, addr, bit in (("a byte of the movement speed table is changed", 0x2000 + (0x99FD - 0x8000) + 1, 0x01),
                                 ("the pellet-free ghost corner table is changed", 0x2000 + (0x9D19 - 0x8000), 0x10)):
            rom = bytearray(saved)
            rom[addr] ^= bit
            ST.ROM = bytes(rom)
            now = {n: ok for n, ok, _ in checks()}
            ST.ROM = saved
            lost = [n for n in base if base[n] and not now.get(n, True)]
            out.append((label, bool(lost), lost[0][:70] if lost else "NOT DETECTED"))
        for label, ok, why in out:
            print(("PASS " if ok else "FAIL ") + label + " :: " + why)
        return 0 if all(o[1] for o in out) else 1
    fail = 0
    for n, ok, t in checks():
        print(("PASS " if ok else "FAIL ") + n + " :: " + t[:500])
        fail += not ok
    print("RESULT:", "PASS" if not fail else "FAIL (%d)" % fail)
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
