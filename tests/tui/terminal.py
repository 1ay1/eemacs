#!/usr/bin/env python3
"""terminal.py EEMACS-TUI: the editor in a terminal of its own (a pty), for what only a terminal shows.

  - left alone it writes nothing (a timer that ticks in Lisp must not wake the terminal);
  - the caret is the terminal's own cursor: shown, on the text, in a DECSCUSR shape;
  - the window is named for the file;
  - a key costs a small frame, not a repaint.

Needs nothing but Python. Exits 0 when all hold.
"""
import fcntl, os, pty, re, select, shutil, signal, struct, sys, tempfile, termios, time

exe = os.path.abspath(sys.argv[1])
home = tempfile.mkdtemp(prefix="eemacs-term-")
os.makedirs(home + "/proj")
open(home + "/proj/hello.c", "w").write("int main() {\n  return 0;\n}\n")
os.makedirs(home + "/cfg/eemacs")
# a timer that fires twenty times a second and changes nothing on screen
open(home + "/cfg/eemacs/init.el", "w").write(";;; -*- lexical-binding: t -*-\n(defvar tick 0)\n(run-with-timer 0.2 0.05 (lambda () (setq tick (1+ tick))))\n")
env = {"HOME": home, "PATH": os.environ["PATH"], "LANG": "C.UTF-8", "TERM": "xterm-256color", "COLORTERM": "truecolor",
       "XDG_CONFIG_HOME": home + "/cfg", "XDG_CACHE_HOME": home + "/cache", "XDG_DATA_HOME": home + "/data"}

pid, fd = pty.fork()
if pid == 0:
    os.chdir(home + "/proj")
    os.execve(exe, [exe, "--beginner", "hello.c"], env)
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 110, 0, 0))

out = b""


def pump(seconds, quiet=None):
    """Read for `seconds` (or until `quiet` seconds pass with nothing), answering what a terminal answers."""
    global out
    got = b""
    end = time.time() + seconds
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], min(quiet or 0.05, max(0, end - time.time())))
        if not r:
            if quiet: break
            continue
        try: data = os.read(fd, 1 << 16)
        except OSError: break
        if not data: break
        got += data
        reply = b""
        for m in re.finditer(rb"\x1b\[5n|\x1b\[c|\x1b\[6n|\x1b\[\?(\d+)\$p|\x1b\](1[01]);\?", data):
            s = m.group(0)
            if s == b"\x1b[5n": reply += b"\x1b[0n"
            elif s == b"\x1b[c": reply += b"\x1b[?62;4c"
            elif s == b"\x1b[6n": reply += b"\x1b[1;1R"
            elif m.group(1): reply += b"\x1b[?" + m.group(1) + (b";2$y" if m.group(1) == b"2026" else b";0$y")
            elif m.group(2): reply += b"\x1b]" + m.group(2) + b";rgb:" + (b"cdcd/d6d6/f4f4" if m.group(2) == b"10" else b"1e1e/1e1e/2e2e") + b"\x1b\\"
        if reply: os.write(fd, reply)
    out += got
    return got


bad = []


def expect(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok: bad.append(what)


try:
    up = time.time() + 15
    while b"hello.c" not in out and time.time() < up: pump(1, quiet=0.2)   # (a busy machine: a second's silence isn't the end of starting)
    pump(15, quiet=1.0)
    expect(b"hello.c" in out, "the file is on screen")
    pump(20, quiet=2.0)
    for _ in range(5):   # (a language server's colours may come later still, once: a timer that wakes the screen does it in every one)
        idle = pump(1.5)
        if not idle: break
    expect(len(idle) == 0, "left alone for 1.5 s it writes nothing (%d bytes)" % len(idle))
    shown = [m.end() for m in re.finditer(rb"\x1b\[\?25h", out)]
    hidden = [m.end() for m in re.finditer(rb"\x1b\[\?25l", out)]
    expect(bool(shown) and shown[-1] > hidden[-1], "the terminal's cursor is shown: it is the caret")
    expect(re.search(rb"\x1b\[[1-6] q", out) is not None, "in a shape of its own (DECSCUSR)")
    expect(re.search(rb"\x1b\]0;hello\.c[^\x07\x1b]*proj", out) is not None, "the window is named for the file and its folder")
    os.write(fd, b"\x1b[B")   # Down
    key = pump(1.0, quiet=0.3)
    expect(0 < len(key) < 1500, "a key costs a small frame (%d bytes)" % len(key))
    where = re.findall(rb"\x1b\[(\d+);(\d+)H\x1b\[\?25h", key)
    expect(bool(where), "and the cursor moves with it")
    os.write(fd, b"\x1b[I\x1b[O")   # the terminal gained, then lost, the keyboard: nothing to see
    pump(0.6)
    for _ in range(5):   # (late colours, as above)
        idle = pump(1.0)
        if not idle: break
    expect(len(idle) == 0, "quiet again afterwards")
finally:
    try: os.kill(pid, signal.SIGKILL)
    except OSError: pass
    os.waitpid(pid, 0)
    shutil.rmtree(home, ignore_errors=True)
sys.exit(1 if bad else 0)
