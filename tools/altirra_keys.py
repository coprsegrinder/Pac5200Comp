#!/usr/bin/env python3
"""Send real keystrokes to the running Altirra window (Step 35: the end-to-end check of the firmware's key translation).

Window keystrokes are unreliable (focus, lost events), so they are used only for this check, never for scenarios; the evidence
is the key handler's own trace (translated key and KBCODE per call), not the timing of the keystrokes.
"""
import ctypes
import ctypes.wintypes as wt
import time

user32 = ctypes.windll.user32
VK = {**{str(i): 0x30 + i for i in range(10)}, "ENTER": 0x0D, "SPACE": 0x20, "ESC": 0x1B, "TAB": 0x09,
      **{"F%d" % i: 0x6F + i for i in range(1, 13)}, "-": 0xBD, "=": 0xBB, "*": 0x6A, "NUM*": 0x6A,
      **{chr(c): c for c in range(0x41, 0x5B)}}


def find_window(pid):
    found = []

    @ctypes.WINFUNCTYPE(ctypes.c_bool, wt.HWND, wt.LPARAM)
    def cb(h, _):
        p = wt.DWORD()
        user32.GetWindowThreadProcessId(h, ctypes.byref(p))
        if p.value == pid and user32.IsWindowVisible(h):
            n = user32.GetWindowTextLengthW(h)
            buf = ctypes.create_unicode_buffer(n + 1)
            user32.GetWindowTextW(h, buf, n + 1)
            if "Altirra" in buf.value:
                found.append(h)
        return True
    user32.EnumWindows(cb, 0)
    return found[0] if found else None


def play(pid, script, t0):
    """script: [(seconds after t0, key name, hold seconds)]."""
    h = None
    for _ in range(100):
        h = find_window(pid)
        if h:
            break
        time.sleep(0.2)
    if not h:
        return False
    for at, key, hold in script:
        while time.time() - t0 < at:
            time.sleep(0.02)
        user32.keybd_event(0x12, 0, 0, 0)
        user32.keybd_event(0x12, 0, 2, 0)
        user32.ShowWindow(h, 9)
        user32.SetForegroundWindow(h)
        time.sleep(0.3)
        vk = VK[key]
        sc = user32.MapVirtualKeyW(vk, 0)
        user32.keybd_event(vk, sc, 0, 0)
        time.sleep(hold)
        user32.keybd_event(vk, sc, 2, 0)
    return True
