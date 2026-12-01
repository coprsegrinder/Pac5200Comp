#!/usr/bin/env python3
"""Stage 78, Step 56: the timing of a processor that only spins, under the DMA of rows with fine scrolling, from Altirra.

The test cartridges `analysis/step51/hscroll<N>.a52` (`make_test_carts.py`) run `JMP *` under rows of mode 4 with horizontal scrolling
and HSCROL = N. Altirra logs every pass of the jump of frame 900 (`T 8084 f= v= h=`) into `analysis/step56/timing_hs<N>.log`;
`tools/gen_dma_patterns.py` derives from it, and from the DMA map `hs_<N>.txt` (`altirra_dma.py`), when the processor is halted.

Usage: python -I tools/capture_hscroll.py <N>...
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import altirra_run as A  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def capture(n):
    work = A.WORK
    cart = os.path.join(ROOT, "analysis", "step51", "hscroll%d.a52" % n)
    cmds = [".logopen " + os.path.join(work, "log.txt"),
            'bt -q 8084 "T 8084 f=%d v=%d h=%d" @frame @vpos @hpos',
            'bx "@frame>=901 and @t3=$00" "r @t3 $01; .logclose; .writemem ' + os.path.join(work, "done.flag") + ' 0 L1"', "g"]
    A.run(cmds, work, timeout=300, cart=cart)
    text = open(os.path.join(work, "log.txt"), errors="replace").read()
    open(os.path.join(ROOT, "analysis", "step56", "timing_hs%d.log" % n), "w", newline=chr(10)).write(text)


if __name__ == "__main__":
    for arg in sys.argv[1:]:
        capture(int(arg))
