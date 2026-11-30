#!/usr/bin/env python3
"""Run the original game in Altirra under controlled conditions (Stage 51).

The emulator is started with a fixed command line (portable settings, the 5200
profile with the registered firmware, the cartridge, the debugger) and driven by
a debugger batch script.  The script ends by writing a sentinel file; this tool
waits for it, then ends the process.  Everything the run produces goes to an
output directory (derived material: local only, ADR-0001).

Library use:  from altirra_run import run
    run(commands, outdir)           commands = list of debugger command lines
Command line: python -I tools/altirra_run.py --selftest
"""
import os
import subprocess
import sys
import time

import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


ALTIRRA = os.path.join(ROOT, "tools", "external", "altirra", "Altirra64.exe")
CART = os.path.join(ROOT, "Pac-Man.a52")
SENTINEL = "done.flag"
MAPPER = 6   # cartridge type of the test cartridges: 5200 16 KB two chip (Atari800 numbering): the game's own mapping
# Debugger arguments cannot contain spaces, so every run writes into this
# space-free work directory; results are copied into analysis/ afterwards.
WORK = os.path.join(tempfile.gettempdir(), "pacman5200_alt")


def quote_arg(text):
    """Quote one argument for the Windows command line (CommandLineToArgvW rules)."""
    out, i, n = ['"'], 0, len(text)
    while i < n:
        j = i
        while j < n and text[j] == chr(92):
            j += 1
        k = j - i
        if j == n:
            out.append(chr(92) * (2 * k))
            break
        if text[j] == '"':
            out.append(chr(92) * (2 * k + 1) + '"')
        else:
            out.append(chr(92) * k + text[j])
        i = j + 1
    out.append('"')
    return "".join(out)


def command_line(batch, cart=None):
    """The fixed Altirra command line used for every run (one string, passed verbatim).

    All debugger commands are in a batch file that one /debugcmd:".batch <file>" runs (a command
    line holds at most 32 K characters; the register trace needs more).  The path must not contain
    spaces, hence the work directory.  In the file a command is exactly what would be typed in the
    debugger; a quoted command string may not contain quotes.
    """
    return " ".join(['"%s"' % ALTIRRA, "/portable", "/defprofile:5200", "/cart", '"%s"' % (cart or CART)] + (["/cartmapper", str(MAPPER)] if cart else []) + [ "/debug",
                     "/debugcmd:" + quote_arg(".batch " + batch)])


def ensure_muted():
    """Altirra's own sound is switched off in its portable settings before every run (the runs need no audio, and they should
    be silent for whoever is at the machine). Emulation is not affected: POKEY is still emulated, only the output is muted."""
    ini = os.path.join(os.path.dirname(ALTIRRA), "Altirra.ini")
    if not os.path.exists(ini):
        return
    text = open(ini, newline="", errors="replace").read()
    muted = text.replace(chr(34) + "Audio: Mute" + chr(34) + " = 0", chr(34) + "Audio: Mute" + chr(34) + " = 1")
    if muted != text:
        open(ini, "w", newline="").write(muted)


def kill_altirra():
    subprocess.run(["taskkill", "/F", "/IM", "Altirra64.exe"], capture_output=True)
    time.sleep(1.0)


def run(commands, outdir, timeout=120, keep_open=False, keys=None, cart=None):
    """Run the debugger commands; return True when the sentinel appeared.

    The commands run after power-on with the machine stopped at cycle 0.  The
    caller's last command should be `g`; a breakpoint command must end the
    session with `.writemem <outdir>/done.flag 0 L1` (the helper `finish()`).
    """
    os.makedirs(outdir, exist_ok=True)
    flag = os.path.join(outdir, SENTINEL)
    if os.path.exists(flag):
        os.remove(flag)
    with open(os.path.join(outdir, "run.cmds"), "w", newline=chr(10)) as f:
        f.write(chr(10).join(commands) + chr(10))
    ensure_muted()
    kill_altirra()
    proc = subprocess.Popen(command_line(os.path.join(outdir, "run.cmds"), cart))
    t0 = time.time()
    if keys:
        import threading
        import altirra_keys
        threading.Thread(target=altirra_keys.play, args=(proc.pid, keys, t0), daemon=True).start()
    ok = False
    while time.time() - t0 < timeout:
        if os.path.exists(flag) and os.path.getsize(flag) >= 1:
            ok = True
            break
        if proc.poll() is not None:
            break
        time.sleep(0.5)
    time.sleep(1.0)
    if not keep_open:
        kill_altirra()
    return ok


def finish(outdir):
    """Debugger command that ends a run (writes the sentinel)."""
    return ".writemem %s 0 L1" % q(os.path.join(outdir, SENTINEL))


def q(path):
    return os.path.normpath(path)


if __name__ == "__main__":
    if "--selftest" in sys.argv:
        out = WORK
        cmds = [".logopen " + q(os.path.join(out, "log.txt")),
                'bx "@frame >= 300" ".echo FRAME300; r; .logclose; ' + finish(out) + '"',
                "g"]
        print("ok" if run(cmds, out, 60) else "FAILED")
