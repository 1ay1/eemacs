#!/usr/bin/env python3
"""Bounded PTY smoke test: drive the real eemacs binary with keys + SGR mouse.

Never touches the desktop session: everything happens inside a private pty.
Exits non-zero if eemacs crashes, hangs, or fails to quit on C-q.
"""
import os, pty, re, select, signal, struct, sys, tempfile, time, fcntl, termios

BIN = sys.argv[1] if len(sys.argv) > 1 else "build/bin/eemacs-tui"
COLS, ROWS = 120, 34
# never the user's real config folder
CONFIG_DIR = tempfile.mkdtemp(prefix="eemacs-smoke-")
CUSTOM = os.path.join(CONFIG_DIR, "custom.el")

def mouse(btn, x, y, release=False):
    return f"\x1b[<{btn};{x};{y}{'m' if release else 'M'}".encode()

def near(phrase, text):
    """`phrase` is in `text` with at most one letter missing. The diff renderer skips
    characters already on screen at that cell, so "Error" can arrive as "Eror"."""
    if phrase in text:
        return True
    return any(phrase[:i] + phrase[i + 1:] in text for i in range(1, len(phrase)))

def session(args, steps):
    """Run the binary with `args`, send `steps`, return (exit code or None, output text)."""
    pid, fd = pty.fork()
    if pid == 0:
        os.environ["TERM"] = "xterm-256color"
        os.environ["EEMACS_CONFIG_DIR"] = CONFIG_DIR
        os.execv(BIN, [BIN] + args)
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

    for s in steps:
        if s:
            os.write(fd, s)
        if not pump(0.15):
            break
    deadline = time.time() + 5
    while time.time() < deadline:
        wpid, st = os.waitpid(pid, os.WNOHANG)
        if wpid:
            return os.waitstatus_to_exitcode(st), out.decode("utf-8", "replace")
        pump(0.1)
    os.kill(pid, signal.SIGKILL)
    os.waitpid(pid, 0)
    return None, out.decode("utf-8", "replace")

def main():
    # 1. a first launch asks; pick "I know Emacs" and quit
    code1, text1 = session([], [b"", b"\x1b[C", b"\r", b"\x11"])
    asked = "How do you want to use eemacs?" in text1
    saved = os.path.exists(CUSTOM) and "'(eemacs-profile 'emacs)" in open(CUSTOM).read()
    # 2. the next launch doesn't ask again and comes up in Emacs Mode (its menu says "Options");
    #    it opens a workspace tab (C-x t 2) and splits it twice; custom.el remembers both
    code2, text2 = session([], [b"", b"\x18", b"t", b"2", b"\x18", b"3", b"\x18", b"2", b"\x11"])
    remembered = "How do you want to use eemacs?" not in text2 and "Options" in text2
    custom = open(CUSTOM).read()
    tabs_saved = "eemacs-tui-tabs" in custom and '"tab 2"' in custom
    layout_saved = re.search(r"eemacs-tui-tab-layouts '\(.*\(row \(.*\(column \(", custom) is not None and ":point (" in custom
    print(f"tab layouts saved: {layout_saved}")
    # init.el loads after custom.el: setting the profile there wins ("View" is the beginner menu)
    with open(os.path.join(CONFIG_DIR, "init.el"), "w") as f:
        f.write(";;; init.el\n(setq eemacs-profile 'beginner)\n")
    code3, text3 = session([], [b"", b"\x11"])
    init_wins = "View" in text3 and "'(eemacs-profile 'emacs)" in open(CUSTOM).read()
    tabs_back = near("tab2", re.sub(r"\x1b\[[0-9;?]*[A-Za-z]| ", "", text3))   # the remembered tab, in the tab bar
    print(f"tabs remembered: saved={tabs_saved} restored={tabs_back}")
    os.remove(os.path.join(CONFIG_DIR, "init.el"))
    print(f"init.el wins over custom.el: {init_wins} exit={code3}")
    # resting the pointer on a word in code brings up its card after a moment
    # (--no-config: the Emacs setup saved above would hide the project panel and move the code)
    # (a settle step first: the first frame registers where things are before the pointer moves)
    code4, text4 = session(["--beginner", "--no-config"], [b"", b"", mouse(35, 54, 5)] + [b""] * 8 + [b"\x11"])
    hovered = "Drawthevisiblerowsonly" in re.sub(r"\x1b\[[0-9;?]*[A-Za-z]| ", "", text4)   # spaces may be cursor moves
    print(f"hover card: {hovered} exit={code4}")
    # resting on a change mark in the gutter shows what the line used to be
    code7, text7 = session(["--beginner", "--no-config"], [b"", b"", mouse(35, 30, 5)] + [b""] * 8 + [b"\x11"])
    change_card = code7 == 0 and near("intwidth,intheight", re.sub(r"\x1b\[[0-9;?]*[A-Za-z]| ", "", text7))
    print(f"gutter change card: {change_card}")
    # right-click that mark, Enter on "Undo This Change": the old signature is back in the code;
    # then C-/ takes the revert back
    code8, text8 = session(["--beginner", "--no-config"],
                           [b"", b"", mouse(2, 30, 5), mouse(2, 30, 5, True), b"\x1b[B", b"\r", b"", b"\x1f", b"", b"\x11"])
    flat8 = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]| ", "", text8)
    reverted = code8 == 0 and near("Putback2lines", flat8) and near("Undidputtingback2lines", flat8)
    print(f"revert from the change menu, then C-/: {reverted}")
    # an unsaved edit: C-q asks first; Enter keeps editing; C-q, → (Quit without saving), Enter exits
    code9, text9 = session(["--beginner", "--no-config"],
                           [b"", b"", mouse(2, 30, 5), mouse(2, 30, 5, True), b"\x1b[B", b"\r",
                            b"\x11", b"", b"\r", b"", b"\x11", b"\x1b[C", b"\r"])
    flat9 = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]| ", "", text9)
    quit_asked = code9 == 0 and near("Quitwithunsavedchanges?", flat9) and near("Stillhere", flat9)
    print(f"quit asks about unsaved edits: {quit_asked} exit={code9}")
    # typing: the letters land in the code (each frame draws only the new cells, so page away and back
    # to have the line drawn whole) and alone make the file unsaved, so C-q asks; → Enter quits
    code10, text10 = session(["--beginner", "--no-config"],
                             [b"", b""] + [bytes([c]) for c in b"Wombatsquiggle"] +
                             [b"\x1b[6~", b"", b"\x1b[5~", b"", b"\x11", b"", b"\x1b[C", b"\r"])
    flat10 = re.sub(r"\x1b\[[0-9;?]*[A-Za-z~]| ", "", text10)
    # a bracketed paste lands in one go
    code11, text11 = session(["--beginner", "--no-config"], [b"", b"", b"\x1b[200~Pastedkumquat\x1b[201~", b"", b"\x11", b"", b"\x1b[C", b"\r"])
    flat11 = re.sub(r"\x1b\[[0-9;?]*[A-Za-z~]| ", "", text11)
    typed = (code10 == 0 and near("Wombatsquiggle", flat10) and near("Quitwithunsavedchanges?", flat10)
             and code11 == 0 and near("Pastedkumquat", flat11))
    print(f"typing and pasting edit the code: {typed} exit={code10},{code11}")
    print(f"first launch: asked={asked} saved={saved} exit={code1}; "
          f"second launch: remembered={remembered} exit={code2}")

    # 3. the full tour, in the beginner setup for this launch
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
        mouse(2, 6, 5), mouse(2, 6, 5, True),               # right-click a project-panel row → its menu
        b"\x1b[B", b"\x1b",                     # down, Esc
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
        b"\x03", b"!", b"\r",               # C-c !: Problems list, Enter jumps to the error
        b"\x1b[19~", b"\x1b[19~",             # F8, F8: the last warning, then wrap to the first
        b"\x1bg", b"\x1b",                    # M-g: its which-key popup (Next / Previous Problem), Esc
        b"\x18", b"t", b"2",                   # C-x t 2: a new workspace tab
        b"\x18", b"t", b"0",                   # C-x t 0: close it
        b"\x18", b"v", b"]",                   # C-x v ]: the next changed lines
        b"\x18", b"p", b"/", b"scrol",         # C-x p /: filter the project panel
        b"\x1b",                                # Esc clears it
        b"\x11",                                # C-q
    ]
    code, text = session(["--beginner"], steps)
    if code is None:
        print("FAIL: eemacs did not exit on C-q"); return 1
    flat = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]| ", "", text)   # spaces may be cursor moves
    paletted = "Searchfilesbyname" in flat   # C-x p f opens the floating palette for beginners
    # the Problems list jumped and the echo area says so (only the echo area shows the whole
    # message; the list truncates it). Short words aren't safe to match: the renderer skips
    # characters already on screen, so "Error" can arrive as "Eror".
    jumped = "didyoumean'maya::dsl::h'?" in flat
    print(f"problems list: {jumped}")
    # F8 past the last problem wraps and says "Back to the first · Warning: …". Letters already
    # on screen get skipped ("Bcktothefirst"), so match the shape: a middle dot, a label, a
    # colon (the palette footer's dots are never followed by a colon).
    stepped = re.search(r"\u00b7[A-Za-z]{0,8}:", flat) is not None
    print(f"F8 steps and wraps: {stepped}")
    filtered = near("1file", flat)   # the filter line's count
    print(f"panel filter: {filtered}")
    goto_popup = near("PreviousProblem", flat)
    print(f"M-g popup: {goto_popup}")
    # C-x t 2 opens another workspace tab: the echo says "Tab N of N: tab N" (how many
    # tabs there are depends on the setup earlier sessions saved; closing is covered by
    # the "tabs" snapshot and the GUI test: its message redraws only a few cells)
    tabbed = re.search(r"Tab\dof\d:tab\d", flat) is not None
    print(f"C-x t tabs: {tabbed}")
    hunked = re.search(r"Change\dof\d", flat) is not None
    print(f"C-x v ] changes: {hunked}")
    # select some code and M-w: the text goes to the system clipboard as OSC 52
    # (--no-config for the same reason as the hover check: the code must be where the pointer is)
    code5, text5 = session(["--beginner", "--no-config"],
                           [b"", mouse(0, 40, 5), mouse(32, 50, 5), mouse(0, 50, 5, True), b"\x1bw", b"\x11"])
    copied = code5 == 0 and "\x1b]52;c;" in text5
    print(f"clipboard written: {copied}")
    ok = (code == 0 and "text_area.cpp" in text and paletted and copied and jumped and stepped and filtered and goto_popup and tabbed and hunked and "Rename\u2026" in text and
          hovered and code4 == 0 and change_card and reverted and quit_asked and typed and tabs_saved and tabs_back and layout_saved and
          asked and saved and remembered and init_wins and code1 == 0 and code2 == 0 and code3 == 0)
    print(f"exit={code} bytes={len(text)} osc22={'yes' if chr(27)+']22;' in text else 'no'} "
          f"mouse-on={'yes' if '?1006h' in text else 'no'} mouse-off={'yes' if '?1006l' in text else 'no'}")
    print("PASS" if ok else "FAIL")
    return 0 if ok else 1

if __name__ == "__main__":
    sys.exit(main())
