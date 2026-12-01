#!/usr/bin/env python3
"""Stage 78, Step 56: the state in which the firmware hands the machine over to the cartridge, from Altirra (muted).

The timing shadow (`pm::hw::Machine`, `shadow.hpp`) starts there: the processor's registers at the first instruction of the cartridge
(`$8386`, the address in the cartridge header), the time (`f= v= h=`) and the registers of ANTIC a little later. Output: stdout.
Usage: python -I tools/capture_handover.py
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import altirra_run as A  # noqa: E402


def main():
    work = A.WORK
    cmds = [".logopen " + os.path.join(work, "log.txt"),
            'bt -q 8386 "H A=%02X X=%02X Y=%02X S=%02X P=%02X f=%d v=%d h=%d" @a @x @y @s @p @frame @vpos @hpos',
            'bx "@frame>=260 and @vpos>=252" ".antic; .logclose; .writemem ' + os.path.join(work, "done.flag") + ' 0 L1"', "g"]
    ok = A.run(cmds, work, timeout=300)
    text = open(os.path.join(work, "log.txt"), errors="replace").read()
    print(text)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
