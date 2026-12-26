#pragma once
// eemacs::elisp::scenes — real-package regression scenes shared by both
// frontends: the same Lisp steps and the same assertions run against the GUI
// (mayag) and the TUI (maya) through a small SceneHost adapter. Header-only:
// only executables link the engine. Nothing from gui/ or tui/ here.

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <eemacs/elisp/engine.hpp>

namespace eemacs::elisp::scenes {

/// A window as the frontend drew it. Heights in text ROWS (GUI: extent/line_h).
struct DrawnWindow {
    std::string buffer;
    bool        selected = false;
    int         text_rows = 0;                     // visible text lines (0: not laid out)
    std::optional<std::string> mode_line_text;    // Lisp's mode line as drawn; nullopt = native
    bool        app_buffer = false, utility = false;
    enum class Caret { block, bar, underline, none } caret = Caret::block;
};

/// A Lisp child frame as drawn: anchor window id, cell offset, and whether it
/// shows the minibuffer's lines (vertico-posframe) rather than a window.
struct DrawnChild {
    int  anchor = 0, dx = 0, dy = 0;
    bool minibuffer_lines = false;
};

struct SceneHost {
    /// Deliver the latest snapshot and render `frames` times.
    virtual void pump(int frames) = 0;
    virtual std::vector<DrawnWindow> windows() = 0;
    virtual std::vector<DrawnChild>  children() = 0;
    /// The selected window's id as the child frames' anchor numbers it.
    virtual int selected_id() = 0;
    /// Save the frame as drawn (png / text grid) under OUT/NAME.*.
    virtual void shot(const std::string& name) = 0;
    virtual ~SceneHost() = default;
};

namespace detail {
inline const DrawnWindow* find(const std::vector<DrawnWindow>& ws, const std::string& buffer) {
    for (const auto& w : ws) if (w.buffer == buffer) return &w;
    return nullptr;
}
inline const DrawnWindow* selected(const std::vector<DrawnWindow>& ws) {
    for (const auto& w : ws) if (w.selected) return &w;
    return nullptr;
}
} // namespace detail

/// vertico + marginalia, corfu, dashboard + doom-modeline, which-key,
/// posframe, evil, vertico-posframe. Returns the failure count.
inline int scene_packages(Engine& e, SceneHost& h, const std::string& out) {
    int bad = 0;
    // real third-party UIs (from $EEMACS_PACKAGES, default /tmp/eemacs-pkgs;
    // skipped if absent): vertico + marginalia in the minibuffer, corfu's
    // child-frame popup at point
    const char* env = std::getenv("EEMACS_PACKAGES");
    const std::string dir = env ? env : "/tmp/eemacs-pkgs";
    const auto has = e.eval("(progn (setq package-user-dir \"" + dir + "\") (package-initialize)"
                            " (if (and (require 'vertico nil t) (require 'marginalia nil t) (require 'corfu nil t)) \"yes\" \"no\"))");
    if (has != "\"yes\"") { std::printf("live-packages: skipped, vertico/marginalia/corfu not in %s\n", dir.c_str()); return 0; }
    (void)e.eval("(progn (vertico-mode 1) (marginalia-mode 1) (setq corfu-auto t corfu-auto-delay 0 corfu-auto-prefix 2)"
                 " (global-corfu-mode 1) (delete-other-windows) (switch-to-buffer (get-buffer-create \"pk.el\"))"
                 " (emacs-lisp-mode) (erase-buffer) (insert \"(defun f ()\\n  \"))");
    // corfu: typing a prefix pops its child frame up under point
    e.wait_for(e.type("(with-cur"));
    e.wait_idle();
    h.pump(20);
    {
        const auto lisp_pt = e.eval("(posn-col-row (posn-at-point))");
        const auto kids = h.children();
        const auto* cf = kids.empty() ? nullptr : &kids.front();
        std::printf("  corfu: point at %s, popup %s (anchor %d, %d,%d)\n", lisp_pt.c_str(), cf ? "shown" : "MISSING",
                    cf ? cf->anchor : -1, cf ? cf->dx : -1, cf ? cf->dy : -1);
        // under point: the line below, starting at or left of point's column
        if (!cf || cf->anchor != h.selected_id() || cf->dy != 2 || cf->dx > 11) ++bad;
        h.shot("corfu");
    }
    (void)e.eval("(corfu-quit)");
    // vertico + marginalia: annotations aligned to the frame's width
    e.wait_for(e.keys("M-x"));
    e.wait_for(e.type("split"));
    e.wait_idle();
    h.pump(20);
    {
        const auto r = e.eval("(let ((l (car (eemacs--minibuffer-lines)))) (list (length l) (frame-width) (cl-count-if (lambda (s) (= (string-width s) (frame-width))) l)))");
        std::printf("  vertico: (lines frame-width full-width-lines) %s\n", r.c_str());
        // every candidate row spans the frame (aligned annotations, extended highlight)
        int lines = 0, width = 0, full = 0;
        if (std::sscanf(r.c_str(), "(%d %d %d)", &lines, &width, &full) != 3 || lines < 5 || width < 100 || full < lines - 2) ++bad;
        h.shot("vertico");
    }
    (void)e.keys("C-g");
    // dashboard + doom-modeline, through GNU's startup order: after-init-hook
    // builds it, emacs-startup-hook shows it; its banner centres on the text
    // area; a special-mode app buffer: no line numbers
    if (e.eval("(and (require 'dashboard nil t) (require 'doom-modeline nil t) t)") == "t") {
        (void)e.eval("(progn (eemacs--before-init nil) (doom-modeline-mode 1) (dashboard-setup-startup-hook)"
                     " (eemacs--after-init) (eemacs-start \"" + out + "\" nil))");
        e.wait_idle();
        h.pump(20);
        const auto ws = h.windows();
        const auto* dw = detail::selected(ws);
        const auto banner = e.eval("(with-current-buffer \"*dashboard*\" (goto-char 1) (forward-line 2)"
                                   " (eemacs--space-of (get-text-property 0 'display (get-text-property (point) 'line-prefix)) (point)))");
        std::printf("  dashboard: shown %d, own mode line %d, app buffer %d, banner indent %s\n",
                    dw && dw->buffer == "*dashboard*", dw && dw->mode_line_text.has_value(),
                    dw && dw->app_buffer, banner.c_str());
        if (!dw || dw->buffer != "*dashboard*" || !dw->mode_line_text || !dw->app_buffer) ++bad;
        if (banner == "nil" || banner == "0") ++bad;   // centred: well right of the edge
        h.shot("dashboard");
    }
    // which-key (built in): its idle timer fires while C-x waits for the next
    // key, and its side window keeps the height Lisp gave it
    (void)e.eval("(progn (setq which-key-idle-delay 0.05) (which-key-mode 1) (delete-other-windows)"
                 " (switch-to-buffer \"pk.el\") (eemacs-set-profile 'emacs 'pc))");
    e.wait_idle();
    (void)e.keys("C-x");
    bool popped = false;
    for (int i = 0; i < 100 && !popped; ++i) {   // up to ~1 s
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        h.pump(1);
        popped = detail::find(h.windows(), " *which-key*") != nullptr;
    }
    h.pump(20);
    {
        int wk_h = 0, root_h = 0;
        for (const auto& w : h.windows()) (w.buffer == " *which-key*" ? wk_h : root_h) = w.text_rows;
        std::printf("  which-key: popup %s, %d rows under %d rows of text\n", popped ? "shown" : "MISSING", wk_h, root_h);
        if (!popped || wk_h <= 0 || wk_h > root_h * 0.6f) ++bad;   // its own height, not half the frame
        h.shot("which-key");
    }
    (void)e.keys("C-g");
    // posframe: fit-frame-to-buffer sizes it in (text-pixels . N); the frame
    // floats it sized to its two lines
    if (e.eval("(and (require 'posframe nil t) t)") == "t") {
        (void)e.eval("(progn (eemacs-set-profile 'beginner 'pc) (posframe-show \" *pf*\" :string \"hello from posframe\\nsecond line\" :position (point)))");
        e.wait_idle();
        h.pump(20);
        const auto size = e.eval("(let ((f (buffer-local-value 'posframe--frame (get-buffer \" *pf*\")))) (and (frame-live-p f) (cons (frame-parameter f 'width) (frame-parameter f 'height))))");
        const auto kids = h.children();
        std::printf("  posframe: size %s, %zu child frame(s) drawn\n", size.c_str(), kids.size());
        if (size != "(19 . 2)" || kids.empty()) ++bad;
        h.shot("posframe");
        (void)e.eval("(posframe-delete-all)");
    }
    // evil: a bar cursor in insert state (the buffer's own cursor-type) and its
    // <I> tag in the mode line it edits in place
    if (e.eval("(and (require 'evil nil t) t)") == "t") {
        (void)e.eval("(progn (when (bound-and-true-p doom-modeline-mode) (doom-modeline-mode -1)) (setq-default mode-line-format eemacs--stock-mode-line) (eemacs-set-profile 'emacs 'pc) (delete-other-windows) (switch-to-buffer \"pk.el\") (kill-local-variable 'mode-line-format) (evil-local-mode 1) (evil-insert-state))");
        e.wait_idle();
        h.pump(10);
        const auto ws = h.windows();
        const auto* ew = detail::selected(ws);
        const bool bar = ew && ew->caret == DrawnWindow::Caret::bar;
        const bool tag = ew && ew->mode_line_text && ew->mode_line_text->find("<I>") != std::string::npos;
        std::printf("  evil: bar cursor %d, <I> in the mode line %d\n", bar, tag);
        if (!bar || !tag) ++bad;
        (void)e.eval("(progn (evil-local-mode -1) (kill-local-variable 'cursor-type))");
    }
    // vertico-posframe: the minibuffer in a child frame, not the echo area
    if (e.eval("(and (require 'vertico-posframe nil t) t)") == "t") {
        (void)e.eval("(vertico-posframe-mode 1)");
        (void)e.keys("M-x");
        e.wait_for(e.type("split"));
        e.wait_idle();
        h.pump(20);
        const auto mb = e.snapshot()->minibuffer;
        bool drawn = false;
        for (const auto& cf : h.children()) drawn = drawn || cf.minibuffer_lines;
        std::printf("  vertico-posframe: shown in %d, drawn in a child frame %d\n", mb ? mb->shown_in : 0, drawn);
        if (!mb || mb->shown_in <= 0 || !drawn) ++bad;
        h.shot("vertico-posframe");
        (void)e.keys("C-g");
        (void)e.eval("(vertico-posframe-mode -1)");
    }
    const auto errs = e.eval("eemacs--state-errors");
    if (errs != "nil") { std::printf("  FAIL frame-state errors: %s\n", errs.c_str()); ++bad; }
    return bad;
}

/// The real magit (from ~/.emacs.d/elpa, skipped if absent) on a tiny repo:
/// status buffer faces, the transient menu, commit via with-editor, discard.
inline int scene_magit(Engine& e, SceneHost& h, const std::string& out) {
    int bad = 0;
    const auto repo = std::filesystem::absolute(std::filesystem::path(out) / "mrepo");
    std::filesystem::remove_all(repo);
    std::filesystem::create_directories(repo);
    for (const char* f : {"a.txt", "b.txt", "c.txt"}) std::ofstream(repo / f) << "one\ntwo\nthree\n";
    const std::string sh = "cd '" + repo.string() + "' && git init -q && git config user.name t && git config user.email t@t && git add . && git commit -qm init"
                           " && printf 'changed\\n' >> a.txt && printf 'changed\\n' >> b.txt && printf 'changed\\n' >> c.txt";
    if (std::system(sh.c_str()) != 0) { std::printf("live-magit: skipped, no git\n"); return 0; }
    const auto has = e.eval("(progn (package-initialize) (if (require 'magit nil t) \"yes\" \"no\"))");
    if (has != "\"yes\"") { std::printf("live-magit: skipped, magit not installed\n"); return 0; }
    // its status buffer draws with its faces; collapsed sections hide whole
    // lines, and the headings after them keep their faces
    (void)e.eval("(progn (delete-other-windows) (magit-status-setup-buffer \"" + repo.string() + "/\")"
                 " (goto-char (point-min)) (magit-section-show-level-2-all) (goto-char (point-min)))");
    e.wait_idle();
    h.pump(30);
    {
        const auto snap = e.snapshot();
        const auto* sw = snap->selected_window();
        const auto* sb = sw ? snap->buffer(sw->buffer) : nullptr;
        int headings = 0, styled = 0;
        if (sb && sw)
            for (int li = 0; li < sb->doc.line_count() && li < 40; ++li) {
                if (sw->display && sw->display->hidden(li)) continue;
                const auto line = sb->doc.line(li);
                if (!line.starts_with("modified")) continue;
                ++headings;
                for (const auto& sp : sb->doc.syntax(li)) if (sp.face) { ++styled; break; }
            }
        std::printf("  magit: %s, %d file headings shown, %d with magit's face, frame-state errors %s\n",
                    sb ? sb->name.c_str() : "?", headings, styled, e.eval("eemacs--state-errors").c_str());
        if (headings != 3 || styled != 3 || e.eval("eemacs--state-errors") != "nil") ++bad;
        h.shot("magit");
    }
    // transient (magit's key menus): `?' pops its menu window (not "not a live window")
    (void)e.eval("(eemacs-set-profile 'emacs 'pc)");
    (void)e.wait_for(e.keys("?"));
    h.pump(20);
    {
        const bool menu = detail::find(h.windows(), " *transient*") != nullptr;
        const auto techo = e.eval("(current-message)");
        std::printf("  transient: menu %s, echo %s\n", menu ? "shown" : "MISSING", techo.c_str());
        if (!menu || techo.find("not a live window") != std::string::npos) ++bad;
        h.shot("transient");
    }
    (void)e.keys("C-g");
    // commit: stage the file, `c c' opens COMMIT_EDITMSG through with-editor
    // (git runs, calls back into this Emacs), type, C-c C-c
    const auto settle_for = [&](int ms, const std::string& until) {
        for (int i = 0; i < ms / 20; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            h.pump(1);
            if (!until.empty() && e.eval(until) == "t") return true;
        }
        return until.empty();
    };
    const std::string to_status = "(let ((b (magit-get-mode-buffer 'magit-status-mode))) (delete-other-windows) (switch-to-buffer b) (magit-refresh) (goto-char (point-min)) (re-search-forward \"^modified\" nil t) (beginning-of-line))";
    (void)e.eval(to_status);
    (void)e.wait_for(e.keys("s"));
    (void)e.wait_for(e.keys("c c"));
    const bool editor = settle_for(5000, "(and (get-buffer \"COMMIT_EDITMSG\") (eq (window-buffer (selected-window)) (get-buffer \"COMMIT_EDITMSG\")) t)");
    (void)e.wait_for(e.type("From the test"));
    (void)e.wait_for(e.keys("C-c C-c"));
    const bool committed = settle_for(5000, "(and (equal (magit-git-string \"log\" \"-1\" \"--format=%s\") \"From the test\") t)");
    std::printf("  commit: editor %s, committed %s\n", editor ? "opened" : "MISSING", committed ? "yes" : "NO");
    if (!editor || !committed) ++bad;
    // discard: `k' asks (y-or-n-p) while the magit window stays the one the
    // frame shows selected (minibuffer-selected-window), `y' discards
    std::ofstream(repo / "a.txt", std::ios::app) << "scratch\n";
    (void)e.eval(to_status);
    (void)e.wait_for(e.keys("k"));
    settle_for(200, "");
    const auto asked = e.eval("(list (and (active-minibuffer-window) t) (buffer-name (window-buffer (minibuffer-selected-window))))");
    const auto ws = h.windows();
    const auto* sel = detail::selected(ws);
    const bool sel_ok = sel && sel->buffer.starts_with("magit:");
    (void)e.wait_for(e.keys("y"));
    const bool discarded = settle_for(3000, "(and (not (member \"a.txt\" (magit-unstaged-files))) t)");
    std::printf("  discard: asked %s, magit window selected %d, discarded %d\n", asked.c_str(), sel_ok, discarded);
    if (asked.find("(t \"magit:") != 0 || !sel_ok || !discarded) ++bad;
    return bad;
}

} // namespace eemacs::elisp::scenes
