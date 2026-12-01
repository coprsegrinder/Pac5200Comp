#!/usr/bin/env python3
"""Stage 78, Step 56: record Altirra's own sound of the original game, to check the audio model against a waveform.

Altirra can record audio only from its menu (Record > Record Audio...), which asks for a file name in a standard Save dialog. This
tool drives it without keystrokes: it posts the menu commands to Altirra's window by their identifiers (found with
`GetMenu`/`GetMenuItemID`: Record Audio `$9D08`, Stop Recording `$9D0C`, Run/Break `$9CFF`), types the file name into the dialog's edit control
and presses Save. Altirra is muted (`altirra_run.ensure_muted`: the recording does not depend on the speakers).

Sequence: the machine is run to frame 2 and stopped by a breakpoint; recording starts; the machine is resumed and runs, with START
pressed at frame 700 as in the other captures, to `last` frames; the recording is stopped. Every write to POKEY is logged with its cycle
(`P` lines, as `capture_hw.py run audio`) so that the audio model can be fed the same writes.

Output (local, ADR-0001): `analysis/step56/recording.wav` and `analysis/step56/recording.log`.
Usage: python -I tools/altirra_record.py [last frame]
"""
import ctypes
import ctypes.wintypes as wt
import os
import shutil
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import altirra_keys as K  # noqa: E402
import altirra_run as A  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "analysis", "step56")
user32 = ctypes.windll.user32
WM_COMMAND, WM_SETTEXT = 0x111, 0xC
ID_RECORD_AUDIO, ID_STOP_RECORDING, ID_RUN_BREAK = 0x9D08, 0x9D0C, 0x9CFF


def find_dialog(pid, title):
    found = []

    @ctypes.WINFUNCTYPE(ctypes.c_bool, wt.HWND, wt.LPARAM)
    def visit(hwnd, _):
        owner = wt.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and user32.IsWindowVisible(hwnd):
            n = user32.GetWindowTextLengthW(hwnd)
            text = ctypes.create_unicode_buffer(n + 1)
            user32.GetWindowTextW(hwnd, text, n + 1)
            klass = ctypes.create_unicode_buffer(64)
            user32.GetClassNameW(hwnd, klass, 64)
            if klass.value == "#32770" and text.value == title:
                found.append(hwnd)
        return True
    user32.EnumWindows(visit, 0)
    return found[0] if found else None


def file_name_edit(dialog):
    edits = []

    @ctypes.WINFUNCTYPE(ctypes.c_bool, wt.HWND, wt.LPARAM)
    def visit(hwnd, _):
        klass = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(hwnd, klass, 64)
        if klass.value == "Edit" and user32.GetDlgCtrlID(hwnd) == 1001:
            edits.append(hwnd)
        return True
    user32.EnumChildWindows(dialog, visit, 0)
    return edits[0] if edits else None


def record(last, wav):
    work = A.WORK
    ready, done = os.path.join(work, "ready.flag"), os.path.join(work, "done.flag")
    for f in (ready, done, os.path.join(work, "rec.wav")):
        if os.path.exists(f):
            os.remove(f)
    rec = os.path.join(work, "rec.wav")
    commands = [".logopen " + os.path.join(work, "log.txt"),
                'bta -q w E800 L10 "P %04X %02X f=%d v=%d h=%d" address value @frame @vpos @hpos',
                'bx "pc=$85D1 and @frame>=700 and @t0=$00" "r @t0 $01; r a 0c; r pc 85e5; g"',
                'bx "@frame>=2 and @t2=$00" "r @t2 $01; .writemem %s 0 L1"' % ready,
                'bx "pc=$85D3 and @frame>=%d" ".logclose; .writemem %s 0 L1"' % (last, done),
                "g"]
    A.kill_altirra()
    A.ensure_muted()
    with open(os.path.join(work, "run.cmds"), "w", newline=chr(10)) as f:
        f.write(chr(10).join(commands) + chr(10))
    proc = subprocess.Popen(A.command_line(os.path.join(work, "run.cmds")))
    try:
        t0 = time.time()
        while not os.path.exists(ready) and time.time() - t0 < 60:
            time.sleep(0.2)
        window = K.find_window(proc.pid)
        if not os.path.exists(ready) or window is None:
            raise RuntimeError("Altirra did not stop at frame 2")
        user32.PostMessageW(window, WM_COMMAND, ID_RECORD_AUDIO, 0)
        dialog = None
        for _ in range(50):
            dialog = find_dialog(proc.pid, "Record audio")
            if dialog:
                break
            time.sleep(0.2)
        edit = file_name_edit(dialog) if dialog else None
        if edit is None:
            raise RuntimeError("the Record audio dialog was not found")
        user32.SendMessageW(edit, WM_SETTEXT, 0, rec)
        user32.SendMessageW(dialog, WM_COMMAND, 1, user32.GetDlgItem(dialog, 1))  # Save
        time.sleep(1.0)
        user32.PostMessageW(window, WM_COMMAND, ID_RUN_BREAK, 0)
        t0 = time.time()
        while not os.path.exists(done) and time.time() - t0 < 900:
            time.sleep(0.5)
        if not os.path.exists(done):
            raise RuntimeError("Altirra did not reach frame %d" % last)
        user32.PostMessageW(window, WM_COMMAND, ID_STOP_RECORDING, 0)
        time.sleep(1.5)
    finally:
        A.kill_altirra()
    os.makedirs(os.path.dirname(wav), exist_ok=True)
    shutil.copyfile(rec, wav)
    shutil.copyfile(os.path.join(work, "log.txt"), os.path.join(os.path.dirname(wav), "recording.log"))
    print("recorded", os.path.getsize(wav), "bytes")


def main(argv):
    record(int(argv[1]) if len(argv) > 1 else 1300, os.path.join(OUT, "recording.wav"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
