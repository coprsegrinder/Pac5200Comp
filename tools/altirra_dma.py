#!/usr/bin/env python3
"""Stage 78, Step 56: ANTIC's DMA map of a frame, from Altirra.

Altirra's `.dmamap` prints, for every scan line of the last frame, which of the 114 machine cycles ANTIC owns, but only when its ANTIC
visualization is on (the menu command Debug > Visualization > Cycle ANTIC Visualization, identifier `$9CFA`, posted to the window like
the commands of `altirra_record.py`). The machine is stopped at frame 2, the visualization switched on, the run continued to a frame
and `.dmamap` written to the log.

Usage: python -I tools/altirra_dma.py <out file> <frame> [<cartridge image>] [clear2]
"""
import ctypes
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import altirra_keys as K  # noqa: E402
import altirra_run as A  # noqa: E402

user32 = ctypes.windll.user32
WM_COMMAND = 0x111
ID_CYCLE_ANTIC_VISUALIZATION, ID_RUN_BREAK = 0x9CFA, 0x9CFF


def dma_map(out, frame, cart=None, clear=False):
    work = A.WORK
    done, ready = os.path.join(work, "done.flag"), os.path.join(work, "ready.flag")
    for f in (done, ready):
        if os.path.exists(f):
            os.remove(f)
    cmds = [".logopen " + os.path.join(work, "log.txt"),
            'bx "pc=$85D1 and @frame>=700 and @t0=$00" "r @t0 $01; r a 0c; r pc 85e5; g"']
    if clear:
        cmds += ['bx -n "pc=$85D1 and @frame>=1000 and @t1=$00" "r @t1 $01; e 3e 01; e 3c 03"',
                 'bx -n "pc=$85D1 and @frame>=1285 and @t1=$01" "r @t1 $02; e 3e 01; e 3c 03"']
    cmds += ['bx "@frame>=2 and @t2=$00" "r @t2 $01; .writemem %s 0 L1"' % ready,
             'bx "@frame>=%d and @vpos>=250 and @t3=$00" "r @t3 $01; .dmamap; .logclose; .writemem %s 0 L1"' % (frame, done), "g"]
    A.kill_altirra()
    A.ensure_muted()
    with open(os.path.join(work, "run.cmds"), "w", newline=chr(10)) as f:
        f.write(chr(10).join(cmds) + chr(10))
    proc = subprocess.Popen(A.command_line(os.path.join(work, "run.cmds"), cart))
    try:
        t0 = time.time()
        while not os.path.exists(ready) and time.time() - t0 < 60:
            time.sleep(0.2)
        window = K.find_window(proc.pid)
        if window is None or not os.path.exists(ready):
            raise RuntimeError("Altirra did not stop at frame 2")
        user32.PostMessageW(window, WM_COMMAND, ID_CYCLE_ANTIC_VISUALIZATION, 0)
        time.sleep(0.5)
        user32.PostMessageW(window, WM_COMMAND, ID_RUN_BREAK, 0)
        t0 = time.time()
        while not os.path.exists(done) and time.time() - t0 < 600:
            time.sleep(0.5)
    finally:
        A.kill_altirra()
    text = open(os.path.join(work, "log.txt"), errors="replace").read()
    open(out, "w", newline=chr(10)).write(text)
    return text


def main(argv):
    dma_map(argv[1], int(argv[2]), argv[3] if len(argv) > 3 and argv[3] != "clear2" else None, "clear2" in argv[3:])
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
