#!/usr/bin/env python3
"""Bounded PTY smoke test: drive the real eemacs binary with keys + SGR mouse.

Never touches the desktop session: everything happens inside a private pty.
Exits non-zero if eemacs crashes, hangs, or fails to quit on C-q.
"""
import os, pty, select, signal, struct, sys, time, fcntl, termios

BIN = sys.argv[1] if len(sys.argv) > 1 else "build/bin/eemacs-tui"
COLS, ROWS = 120, 34

def mouse(btn, x, y, release=False):
    return f"\x1b[<{btn};{x};{y}{'m' if release else 'M'}".encode()

def main():
    pid, fd = pty.fork()
    if pid == 0:
        os.environ["TERM"] = "xterm-256color"
        os.execv(BIN, [BIN, "--beginner"])
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", ROWS, COLS, 0, 0))
    out = bytearray()

    def pump(secs):
        end = time.time() + secs
        while time.time() < end:
            r, _, _ = select.select([fd], [], [], 0.05)
            if r:
                try:
                    data = os.read(fd, 65536)
                except OSError:
                    return False
                if not data:
                    return False
                out.extend(data)
        return True

    steps = [
        b"",                                    # first frame
        mouse(35, 20, 12),                      # hover text (motion, no button)
        mouse(0, 20, 12), mouse(0, 20, 12, True),           # click
        mouse(0, 20, 12), mouse(0, 20, 12, True),           # double-click → word
        mouse(0, 10, 14), mouse(32, 30, 18), mouse(32, 34, 20), mouse(0, 34, 20, True),  # drag-select
        mouse(65, 20, 12), mouse(65, 20, 12), mouse(64, 20, 12),  # wheel
        mouse(0, 66, 12), mouse(32, 60, 12), mouse(0, 60, 12, True),  # drag the divider
        mouse(2, 20, 10), mouse(2, 20, 10, True),           # right-click → context menu
        b"\x1b",                                # Esc
        mouse(0, 14, 1), mouse(0, 14, 1, True),             # open a menu
        mouse(35, 22, 1),                                   # menu tracking
        b"\x1b",
        b"\x18", b"2",                          # C-x 2
        b"\x18", b"3",                          # C-x 3
        b"\x1bx", b"spl", b"\r",                # M-x spl RET
        b"\x03", b"t",                          # C-c t (next theme)
        b"\x18", b"g", b"\x1b",                 # magit transient, then Esc
        b"\x1b/", b"\x1b[B", b"\r",             # corfu, down, accept
        b"\x18", b"p", b"f", b"readme", b"\r",  # C-x p f: Quick Open README.md
        b"\x11",                                # C-q
    ]
    for s in steps:
        if s:
            os.write(fd, s)
        if not pump(0.15):
            break

    deadline = time.time() + 5
    status = None
    while time.time() < deadline:
        wpid, st = os.waitpid(pid, os.WNOHANG)
        if wpid:
            status = st
            break
        pump(0.1)
    if status is None:
        os.kill(pid, signal.SIGKILL)
        os.waitpid(pid, 0)
        print("FAIL: eemacs did not exit on C-q"); return 1
    code = os.waitstatus_to_exitcode(status)
    text = out.decode("utf-8", "replace")
    ok = code == 0 and "text_area.cpp" in text and "Open file:" in text
    print(f"exit={code} bytes={len(out)} osc22={'yes' if chr(27)+']22;' in text else 'no'} "
          f"mouse-on={'yes' if '?1006h' in text else 'no'} mouse-off={'yes' if '?1006l' in text else 'no'}")
    print("PASS" if ok else "FAIL")
    return 0 if ok else 1

if __name__ == "__main__":
    sys.exit(main())
