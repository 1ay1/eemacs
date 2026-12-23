#pragma once
// eemacs::elisp::acceptance — does the editor work, as a person uses it?
//
// One set of checks, run against both frontends through a small Host adapter
// (gui/tests/accept.cpp, tui/tests/accept.cpp). Clicks land on the painted
// coordinates of what is on screen and go through the real reducers into the
// real engine; nothing here calls the Lisp a click is supposed to reach.
//
//   contract   what must hold before anyone clicks: no eemacs function is
//              defined twice, every form a click posts names a function that
//              takes those arguments, every shortcut shown runs its command
//   scenarios  tabs, prompts, workspaces, selection, editing, panes, menus
//   crawl      every clickable thing on every screen, clicked: each must do
//              something, and none may break anything
//
// After EVERY step the frame must be sound (`Run::sound`): no Lisp error, no
// broken part of the frame state, no layout issue, the windows drawn are
// Lisp's windows, and Lisp is back waiting for input.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <eemacs/core/commands.hpp>
#include <eemacs/core/mouse.hpp>

#include "engine.hpp"

namespace eemacs::elisp::acceptance {

using core::mouse::Button;

/// Something clickable, where it is painted (pixels or cells: the host's).
struct Spot {
    std::string        kind;   // the target's type: "BufferTabClose"
    std::vector<int>   args;   // its fields: {window, index}
    float              x = 0, y = 0;
    bool               in_window = false;   // args[0] is a window's id
    [[nodiscard]] std::string name() const {
        std::string s = kind;
        for (const int a : args) s += " " + std::to_string(a);
        return s;
    }
    [[nodiscard]] bool same(const Spot& o) const { return kind == o.kind && args == o.args; }
};

/// A frontend's Target (a variant of small aggregates) as a Spot's name.
template <class T> [[nodiscard]] constexpr std::string_view type_name() {
    std::string_view s = __PRETTY_FUNCTION__;
    s = s.substr(s.find("T = ") + 4);
    s = s.substr(0, s.find_first_of(";]"));
    if (const auto p = s.rfind("::"); p != s.npos) s = s.substr(p + 2);
    return s;
}
template <class... Ts> [[nodiscard]] Spot spot_of(const std::variant<Ts...>& t, float x, float y) {
    return std::visit([&]<class T>(const T& p) {
        const auto& [... f] = p;
        Spot s{std::string(type_name<T>()), {static_cast<int>(f)...}, x, y};
        std::size_t i = 0;
        ((i++ == 0 ? void(s.in_window = type_name<std::remove_cvref_t<decltype(f)>>() == "WindowId") : void()), ...);
        return s;
    }, t);
}

struct Host {
    virtual ~Host() = default;
    /// Wait for Lisp, draw its latest snapshot, let animations finish.
    virtual void settle() = 0;
    /// Lisp didn't come back to waiting for input during some settle().
    bool stalled = false;
    /// Put the frontend's own state back as it started: settings, menus, cards.
    virtual void restore() {}
    /// Every target a click can reach now.
    virtual std::vector<Spot> spots() = 0;
    /// The painted middle of a character cell of window WINDOW's text.
    virtual std::optional<Spot> cell(int window, int line, int col) = 0;
    virtual void point(const Spot&) {}   // rest the pointer there (hover)
    virtual void click(const Spot& s, Button b, int count) = 0;
    virtual void drag(const Spot& from, const Spot& to) = 0;
    virtual void wheel(const Spot& s, int notches_down) = 0;
    /// The first line drawn in window WINDOW (0-based).
    virtual int top(int window) = 0;
    /// Changes when the picture does.
    virtual std::uint64_t picture() = 0;
    /// Left alone for a while, what still asks for frames ("": nothing).
    virtual std::string restless() { return {}; }
    /// What is wrong with the frame as drawn (layout, windows ≠ Lisp's).
    virtual std::vector<std::string> audit() = 0;
    virtual void shot(const std::string& path_without_extension) = 0;
};

struct Run {
    Engine&     e;
    Host&       h;
    bool        beginner;
    std::filesystem::path dir;   // the files the checks edit (made fresh)
    std::filesystem::path out;   // pictures of failures
    int checks = 0, failures = 0;

    // ── reporting ──
    bool expect(bool ok, const std::string& what, const std::string& got = {}) {
        ++checks;
        if (ok) return true;
        ++failures;
        std::printf("  FAIL %s%s%s\n", what.c_str(), got.empty() ? "" : "\n         got: ", got.c_str());
        if (failures <= 20) h.shot((out / ("fail-" + std::to_string(failures))).string());
        std::fflush(stdout);
        return false;
    }
    void title(const char* t) { std::printf("%s\n", t); std::fflush(stdout); }

    // ── asking Lisp ──
    [[nodiscard]] std::string lisp(const std::string& form) { return e.eval(form); }
    [[nodiscard]] bool is(const std::string& form) { return e.eval(form) != "nil"; }
    [[nodiscard]] std::string buffer() { return e.eval("(buffer-name (window-buffer (selected-window)))"); }
    [[nodiscard]] std::string text() { return e.eval("(with-current-buffer (window-buffer (selected-window)) (buffer-substring-no-properties 1 (point-max)))"); }
    [[nodiscard]] static std::string str(std::string_view s) { return core::mouse::lisp_str(s); }
    [[nodiscard]] std::string path(std::string_view f) const { return (dir / f).string(); }

    /// Did that step leave the editor whole?
    bool sound(const std::string& step) {
        const bool idle = e.wait_idle(5.0);
        h.settle();
        bool ok = expect(idle && !std::exchange(h.stalled, false), step + ": Lisp is back waiting for input, every time");
        const auto snap = e.snapshot();
        if (!expect(snap && snap->alive, step + ": the engine is alive")) std::exit(1);
        const auto errs = lisp("(prog1 (append eemacs--errors eemacs--state-errors)"
                               " (setq eemacs--errors nil eemacs--state-errors nil))");
        ok &= expect(errs == "nil", step + ": no Lisp error", errs);
        if (errs != "nil" && std::getenv("EEMACS_ACCEPT_TRACE"))
            std::printf("%s\n", lisp("(mapconcat #'identity (reverse eemacs-accept-traces) \"\\n--\\n\")").c_str());
        std::string issues;
        for (const auto& i : h.audit()) issues += (issues.empty() ? "" : "; ") + i;
        ok &= expect(issues.empty(), step + ": the frame is drawn right", issues);
        return ok;
    }

    // ── a person's hands ──
    [[nodiscard]] std::optional<Spot> find(std::string_view kind, const std::vector<int>& args) {
        for (auto& s : h.spots()) if (s.kind == kind && s.args == args) return s;
        return std::nullopt;
    }
    [[nodiscard]] int window() { return e.snapshot()->selected; }
    /// S with its window as a position on screen (first, second ...): ids are
    /// never reused, so the same pane has another one after a reset.
    [[nodiscard]] Spot placed(Spot s) {
        const auto snap = e.snapshot();
        if (s.in_window)
            for (std::size_t i = 0; i < snap->windows.size(); ++i)
                if (snap->windows[i].id == s.args[0]) { s.args[0] = static_cast<int>(i); break; }
        return s;
    }
    bool click(std::string_view kind, const std::vector<int>& args, Button b = Button::left, int count = 1) {
        const auto s = find(kind, args);
        if (!expect(s.has_value(), Spot{std::string(kind), args}.name() + " is on screen")) return false;
        h.click(*s, b, count);
        h.settle();
        return true;
    }
    void click_text(int line, int col, int count = 1) {
        const auto s = h.cell(window(), line, col);
        if (!expect(s.has_value(), "the text is on screen")) return;
        h.click(*s, Button::left, count);
        h.settle();
    }
    void keys(std::string_view k) { h.stalled |= !e.wait_for(e.keys(k), 5.0); h.settle(); }
    void type(std::string_view t) { h.stalled |= !e.wait_for(e.type(t), 5.0); h.settle(); }
    /// The tab line's index of buffer NAME, -1 if it has no tab.
    [[nodiscard]] int tab(std::string_view name) {
        const auto s = e.snapshot();
        for (std::size_t i = 0; i < s->tabs.size(); ++i) if (s->tabs[i].name == name) return static_cast<int>(i);
        return -1;
    }
    [[nodiscard]] bool prompting() { const auto s = e.snapshot(); return s->minibuffer.has_value(); }

    /// One window on a.txt, with b.txt and c.txt open behind it, as on disk.
    void reset() {
        h.restore();
        for (int i = 0; i < 6 && (prompting() || is("(or (bound-and-true-p isearch-mode) (> (recursion-depth) 1))")); ++i) keys("C-g");
        (void)lisp("(progn (eemacs-menu-close) (when (cdr (funcall tab-bar-tabs-function)) (tab-bar-close-other-tabs))"
                   " (dolist (b (buffer-list)) (when (or (buffer-file-name b) (string-match-p \"\\\\`untitled\" (buffer-name b))"
                   "   (derived-mode-p 'dired-mode)) (with-current-buffer b (set-buffer-modified-p nil)) (kill-buffer b)))"
                   " (delete-other-windows) (setq eemacs--errors nil eemacs--state-errors nil))");
        std::ofstream(dir / "a.txt") << "alpha beta gamma\nsecond line\nthird line\n";
        std::ofstream(dir / "b.txt") << "bravo\n";
        std::ofstream(dir / "c.txt") << "charlie\n";
        std::string open = "(progn (setq default-directory " + str(dir.string() + "/") + ")";
        for (const char* f : {"a.txt", "b.txt", "c.txt", "a.txt"}) open += " (find-file " + str(path(f)) + ")";
        (void)lisp(open + " (goto-char 1) (deactivate-mark) (message nil))");
        h.settle();
    }
};

// ── contract ────────────────────────────────────────────────────────────

/// Later definitions silently replace earlier ones: `eemacs-tab' the tab's
/// click handler was once replaced by `eemacs-tab' the Tab key.
inline void contract_names(Run& r, const std::filesystem::path& lisp_dir) {
    r.title("contract: every eemacs function is defined once");
    const std::regex def(R"(^\((?:cl-)?def(?:un|macro|subst|alias|ine-minor-mode) +'?([^ ()]+))");
    std::vector<std::pair<std::string, std::string>> seen;
    for (const auto& f : std::filesystem::directory_iterator(lisp_dir)) {
        if (f.path().extension() != ".el") continue;
        std::ifstream in(f.path());
        int n = 0;
        for (std::string line; std::getline(in, line);) {
            ++n;
            std::smatch m;
            if (!std::regex_search(line, m, def)) continue;
            const std::string at = f.path().filename().string() + ":" + std::to_string(n);
            for (const auto& [name, where] : seen)
                if (name == m[1].str()) r.expect(false, name + " is defined once", where + " and " + at);
            seen.emplace_back(m[1].str(), at);
        }
    }
    r.expect(seen.size() > 100, "eemacs's Lisp was found and read", lisp_dir.string());
}

/// Every form core::mouse builds: a real function, that many arguments.
inline void contract_clicks(Run& r) {
    r.title("contract: every form a click posts names a function that takes those arguments");
    namespace m = core::mouse;
    std::vector<std::string> forms;
    for (const auto b : {Button::left, Button::middle, Button::right})
        for (const bool menu : {false, true}) forms.push_back(m::press(1, 0, 0, b, menu));
    for (const int n : {1, 2, 3}) forms.push_back(m::click(1, 0, 0, n));
    for (const auto l : {m::Line::mode, m::Line::header, m::Line::tab}) forms.push_back(m::format_line(1, l, 0, Button::left));
    for (const bool b : {false, true}) {
        forms.push_back(m::tab(1, "a \"b\"", b));
        forms.push_back(m::workspace(0, b));
        forms.push_back(m::candidate(0, b));
        forms.push_back(m::completion_wheel(b));
    }
    for (auto& f : {m::drag(1, 0, 0), m::scroll_to(1, 0), m::menu_choose(0), m::menu_close(), m::menu_bar_open("file"),
                    m::mode_line_segment(1, "buffer"), m::crumb(1, "/tmp/"), m::crumb(1, ""), m::workspace_new(),
                    m::popup_insert(0), m::definition_at(1, 0, 0), m::cursor_add_at(1, 0, 0), m::select_line(1, 0)})
        forms.push_back(f);
    for (const auto& f : forms) {
        const auto ok = r.lisp("(let* ((f '" + f + ") (n (length (cdr f))) (a (and (fboundp (car f)) (func-arity (car f)))))"
                               " (and a (>= n (car a)) (or (eq (cdr a) 'many) (<= n (cdr a)))))");
        r.expect(ok == "t", "Lisp can run " + f, ok);
    }
}

/// A shortcut as shown ("Ctrl+Shift+F", "Ctrl+X, Ctrl+F") as `kbd' reads it.
inline std::string kbd_of(std::string shown) {
    std::string out;
    for (std::size_t i = 0; i < shown.size();) {
        std::size_t j = shown.find(", ", i);
        if (j == i) j = shown.find(", ", i + 1);
        if (j == std::string::npos) j = shown.size();
        std::string k = shown.substr(i, j - i), mods;
        i = j + 2;
        for (bool more = true; more;) {
            more = false;
            for (const auto& [name, m] : {std::pair{"Ctrl+", "C-"}, {"Shift+", "S-"}, {"Alt+", "M-"}})
                if (k.size() > std::string_view(name).size() && k.starts_with(name)) {
                    k = k.substr(std::string_view(name).size());
                    mods += m;
                    more = true;
                }
        }
        if (k.size() == 1 && k[0] >= 'A' && k[0] <= 'Z') k[0] = static_cast<char>(k[0] + 32);
        else if (k == "Enter") k = "RET";
        else if (k == "Space") k = "SPC";
        else if (k.size() > 1 && k[0] == 'F' && k[1] >= '1' && k[1] <= '9') k = "<f" + k.substr(1) + ">";
        out += (out.empty() ? "" : " ") + mods + k;
    }
    return out;
}

/// The shortcut beside a command (menus, palette, start page) runs it.
inline void contract_keys(Run& r) {
    r.title("contract: every shortcut shown runs the command it is shown for");
    r.reset();
    const auto dead = r.lisp("(delq nil (mapcar (lambda (k) (unless (commandp (nth 1 k)) (nth 1 k))) eemacs--zed-keys))");
    r.expect(dead == "nil", "every key eemacs binds runs a command that exists", dead);
    auto n = core::naming(r.beginner ? core::Profile::beginner : core::Profile::emacs, false, false);
    n.zed_keys = r.beginner;
    int shown = 0;
    for (const auto& c : core::commands()) {
        const std::string sym(c.name), label = core::keys_for(n, c.id);
        if (sym.empty() || label.empty() || !r.is("(commandp '" + sym + ")")) continue;
        ++shown;
        const std::string key = r.beginner ? kbd_of(label) : label;
        // M-g n / M-g p: `next-error', which flymake makes its own in a file it checks
        const std::string also = sym == "flymake-goto-next-error" ? "next-error" : sym == "flymake-goto-prev-error" ? "previous-error" : sym;
        const auto got = r.lisp("(let ((b (key-binding (kbd " + Run::str(key) + ")))"
                                " (w (cdr (assq '" + sym + " eemacs-command-wrappers))))"
                                " (if (or (memq b '(" + sym + " " + also + ")) (and w (eq b w)) (eq (command-remapping '" + sym + ") b)) t b))");
        r.expect(got == "t", label + " (" + key + ") runs " + sym, got);
    }
    r.expect(shown > 25, "there are shortcuts to check", std::to_string(shown));
}

// ── scenarios ───────────────────────────────────────────────────────────

inline void scenario_tabs(Run& r) {
    r.title("file tabs: click, close, middle-click, unsaved changes, the last one, odd names");
    r.reset();
    const auto w = [&] { return r.window(); };
    if (!r.find("BufferTab", {w(), 0})) { std::printf("  (this frontend draws no file tabs)\n"); return; }
    r.expect(r.tab("a.txt") == 0 && r.tab("b.txt") == 1 && r.tab("c.txt") == 2, "tabs are in the order files were opened");

    r.click("BufferTab", {w(), 1});
    r.expect(r.buffer() == "\"b.txt\"", "clicking a tab shows its file", r.buffer());
    r.expect(r.text() == "\"bravo\n\"" || r.text() == "\"bravo\\n\"", "clicking a tab edits nothing", r.text());
    r.sound("click a tab");

    r.click("BufferTabClose", {w(), 2});
    r.expect(r.tab("c.txt") < 0 && !r.is("(get-buffer \"c.txt\")"), "× on another tab closes that file");
    r.expect(r.buffer() == "\"b.txt\"", "and the file you were reading stays", r.buffer());
    r.sound("close another tab");

    r.reset();
    r.click("BufferTab", {w(), 1});
    r.click("BufferTabClose", {w(), 1});
    r.expect(r.tab("b.txt") < 0, "× on the current tab closes it");
    r.expect(r.buffer() == "\"c.txt\"", "the tab to its right takes its place", r.buffer());
    r.sound("close the current tab");
    r.click("BufferTabClose", {w(), 1});
    r.expect(r.buffer() == "\"a.txt\"", "closing the rightmost tab shows the one to its left", r.buffer());
    r.click("BufferTabClose", {w(), 0});
    r.expect(r.e.snapshot()->tabs.empty(), "the last tab closes too");
    if (r.beginner) r.expect(r.buffer() == "\"Welcome\"", "with nothing open a beginner sees the start page", r.buffer());
    r.sound("close the last tab");

    r.reset();
    r.click("BufferTab", {w(), 1}, Button::middle);
    r.expect(r.tab("b.txt") < 0 && r.buffer() == "\"a.txt\"", "a middle click closes a tab, as in a browser");
    r.sound("middle-click a tab");

    // unsaved changes: asked, and the answer is kept
    for (const bool yes : {false, true}) {
        r.reset();
        r.type("UNSAVED ");
        r.click("BufferTabClose", {w(), 0});
        if (r.expect(r.prompting(), "closing a file with unsaved changes asks first")) {
            if (yes) { r.type(r.beginner ? "without" : "yes"); if (r.prompting()) r.keys("RET"); }
            else r.keys("C-g");
        }
        r.expect((r.tab("a.txt") >= 0) == !yes, yes ? "yes: it closes" : "no: it stays open");
        if (!yes) r.expect(r.text().find("UNSAVED") != std::string::npos, "with its changes");
        r.sound(yes ? "close, discarding" : "close, cancelled");
    }

    // two windows on one file: both move on; nobody shows a dead buffer
    r.reset();
    (void)r.lisp("(split-window-right)");
    r.h.settle();
    r.click("BufferTabClose", {w(), 0});
    r.expect(r.lisp("(mapcar (lambda (w) (buffer-name (window-buffer w))) (window-list))") == "(\"b.txt\" \"b.txt\")",
             "every window that showed the file gets the next tab");
    r.sound("close a file shown twice");

    r.reset();
    const std::string odd = "we\"ird \\ \xC3\xA9 (1).txt";
    std::ofstream(r.dir / odd) << "odd\n";
    (void)r.lisp("(progn (find-file " + Run::str(r.path(odd)) + ") (switch-to-buffer \"a.txt\"))");
    r.h.settle();
    r.click("BufferTab", {w(), 3});
    r.expect(r.is("(equal (buffer-file-name (window-buffer (selected-window))) " + Run::str(r.path(odd)) + ")"),
             "a name with quotes, a backslash and accents is just a name", r.buffer());
    r.click("BufferTabClose", {w(), 3});
    r.expect(r.tab(odd) < 0, "and closes");
    r.sound("a tab with an odd name");
}

inline void scenario_close_command(Run& r) {
    r.title("closing by command: the shortcut, reopening, a new file never saved");
    // whoever kills it (a click, a menu, a package): typed text is never lost unasked
    for (const bool yes : {false, true}) {
        r.reset();
        r.type("UNSAVED ");
        r.e.link().post("(kill-buffer \"a.txt\")");
        r.h.settle();
        if (r.expect(r.prompting(), "Lisp killing a file with unsaved changes asks, as GNU Emacs does")) {
            if (yes) { r.type(r.beginner ? "without" : "yes"); if (r.prompting()) r.keys("RET"); }
            else r.keys("C-g");
        }
        r.expect(!r.prompting(), "once");
        r.expect(r.is("(get-buffer \"a.txt\")") == !yes, yes ? "yes: it is gone" : "no: it is kept");
        r.sound("kill-buffer from Lisp");
    }
    r.reset();
    if (!r.beginner) {
        r.keys("C-x k RET");
        r.expect(!r.is("(get-buffer \"a.txt\")"), "C-x k RET kills the buffer");
        r.sound("C-x k");
        return;
    }
    r.keys("C-w");
    r.expect(r.tab("a.txt") < 0 && !r.prompting(), "Ctrl+W closes the file without a question");
    r.expect(r.buffer() == "\"b.txt\"", "the next tab shows", r.buffer());
    r.keys("C-S-t");
    r.expect(r.buffer() == "\"a.txt\"", "Ctrl+Shift+T brings it back", r.buffer());
    r.sound("close and reopen");
    r.keys("C-n");
    r.type("precious words");
    r.keys("C-w");
    r.expect(r.prompting() && r.is("(get-buffer \"untitled\")"), "a new file with text in it is never thrown away unasked");
    r.keys("C-g");
    r.sound("close an untitled file");
    r.keys("C-q");
    r.expect(r.prompting(), "quitting asks about it too");
    r.type("no such answer");
    r.keys("RET");
    r.expect(r.prompting(), "an answer that isn't one of the choices isn't taken");
    r.keys("C-g");
    r.sound("quit, cancelled");
}

inline void scenario_prompt(Run& r) {
    r.title("clicking away from an open prompt does what was clicked");
    r.reset();
    const std::string open = "M-x";
    if (r.find("BufferTab", {r.window(), 1})) {
        r.keys(open);
        r.expect(r.prompting(), "M-x opens the palette");
        if (r.find("Backdrop", {})) {   // the palette dims the window: beside it, a click only closes it
            r.click("Backdrop", {});
            r.expect(!r.prompting() && r.buffer() == "\"a.txt\"", "a click beside the palette closes it", r.buffer());
        } else {
            r.click("BufferTab", {r.window(), 1});
            r.expect(!r.prompting() && r.buffer() == "\"b.txt\"", "a tab: the prompt closes and the file shows", r.buffer());
        }
        r.sound("click away from a prompt");
    }
    r.reset();
    r.keys(open);
    r.e.link().post(core::mouse::workspace_new());
    r.h.settle();
    r.expect(!r.prompting() && r.e.snapshot()->workspaces.size() == 2, "a new workspace: the same");
    r.sound("workspace under a prompt");
    r.reset();
    r.keys(open);
    r.keys("C-g");
    r.expect(!r.prompting(), "C-g closes it");
    r.sound("cancel a prompt");
}

inline void scenario_text(Run& r) {
    r.title("the mouse in text: point, word, line, drag, gutter, wheel");
    r.reset();
    r.click_text(1, 3);
    r.expect(r.lisp("(list (line-number-at-pos) (current-column))") == "(2 3)", "a click puts the cursor there",
             r.lisp("(list (line-number-at-pos) (current-column))"));
    r.sound("click in text");
    const auto region = [&] { return r.lisp("(and (region-active-p) (buffer-substring-no-properties (region-beginning) (region-end)))"); };
    r.reset();
    r.click_text(0, 7, 2);
    r.expect(region() == "\"beta\"", "a double click selects the word", region());
    r.click_text(2, 1, 2);
    r.click_text(2, 1, 2);
    r.expect(region() == "\"third\"", "again on the same word, where the cursor is", region());
    r.sound("double click");
    r.reset();
    r.click_text(1, 2, 3);
    r.expect(region().starts_with("\"second line"), "a triple click selects the line", region());
    r.sound("triple click");
    r.reset();
    if (const auto a = r.h.cell(r.window(), 0, 0), b = r.h.cell(r.window(), 0, 5); r.expect(a && b, "the text is on screen")) {
        r.h.drag(*a, *b);
        r.h.settle();
        r.expect(region() == "\"alpha\"", "a drag selects what it covers", region());
        r.sound("drag");
    }
    r.reset();
    if (auto g = r.find("Gutter", {r.window()}); r.expect(g.has_value(), "line numbers are on screen")) {
        const auto row = r.h.cell(r.window(), 1, 0);
        g->y = row->y;
        r.h.click(*g, Button::left, 1);
        r.h.settle();
        r.expect(region().starts_with("\"second line"), "a click on a line number selects the line", region());
        r.sound("click a line number");
    }
    {
        std::ofstream f(r.dir / "long.txt");
        for (int i = 1; i <= 500; ++i) f << "line " << i << "\n";
    }
    (void)r.lisp("(find-file " + Run::str(r.path("long.txt")) + ")");
    r.h.settle();
    const auto top = [&] { return std::atoi(r.lisp("(line-number-at-pos (window-start))").c_str()); };
    if (const auto s = r.h.cell(r.window(), 2, 2)) r.h.wheel(*s, 4);
    r.h.settle();
    r.expect(top() > 5, "the wheel scrolls", std::to_string(top()));
    r.sound("wheel");
    if (auto sb = r.find("ScrollBar", {r.window()}); r.expect(sb.has_value(), "the scroll bar is on screen")) {
        r.h.click(*sb, Button::left, 1);   // its middle
        r.h.settle();
        r.expect(top() > 150 && top() < 350, "a click half way down the scroll bar goes half way", std::to_string(top()));
        r.sound("scroll bar");
    }
    // what the keyboard scrolls, the eye sees
    if (!r.beginner) {
        (void)r.lisp("(progn (goto-char 1) (forward-line 249))");
        r.h.settle();
        r.keys("C-l");
        const int lisp_top = top() - 1, drawn = r.h.top(r.window());
        r.expect(std::abs(lisp_top - drawn) <= 1 && drawn > 225 && drawn < 245, "C-l centres the line",
                 "drawn from " + std::to_string(drawn) + ", Lisp from " + std::to_string(lisp_top));
        r.keys("C-v");
        r.expect(r.h.top(r.window()) > drawn + 15, "C-v shows the next page",
                 "drawn from " + std::to_string(r.h.top(r.window())) + ", Lisp from " + std::to_string(top() - 1));
        r.sound("C-l, C-v");
    }
}

inline void scenario_edit(Run& r) {
    r.title("editing by keyboard: type, undo, redo, copy, paste, indent, find, save");
    r.reset();
    const bool z = r.beginner;
    r.type("Hi ");
    r.expect(r.text().starts_with("\"Hi alpha"), "typing types", r.text());
    r.keys(z ? "C-z" : "C-/");
    r.expect(r.text().starts_with("\"alpha"), "undo", r.text());
    r.keys(z ? "C-S-z" : "C-?");
    r.expect(r.text().starts_with("\"Hi alpha"), "redo", r.text());
    r.keys(z ? "C-s" : "C-x C-s");
    {
        std::ifstream f(r.dir / "a.txt");
        std::string first;
        std::getline(f, first);
        r.expect(first == "Hi alpha beta gamma", "save writes the file", first);
        r.expect(!r.is("(buffer-modified-p)"), "and the file is no longer unsaved");
    }
    r.sound("type, undo, redo, save");

    r.reset();
    r.click_text(0, 7, 2);   // beta
    r.keys(z ? "C-c" : "M-w");
    r.keys(z ? "C-<end>" : "M->");
    r.keys(z ? "C-v" : "C-y");
    r.expect(r.text().ends_with("beta\""), "copy and paste", r.text());
    r.sound("copy, paste");

    r.reset();
    if (z) {
        r.keys("<tab>");
        r.expect(r.text().starts_with("\" ") || r.text().starts_with("\"\\t") || r.text().starts_with("\"\t"),
                 "Tab indents", r.text());
        r.keys("S-<tab>");
        r.expect(r.text().starts_with("\"alpha"), "Shift+Tab takes it back", r.text());
        r.keys("C-a");
        r.keys("<tab>");
        r.expect(r.is("(string-match-p \"\\\\`[ \\t]+alpha.*\\n[ \\t]+second\" (buffer-string))"), "Tab indents every selected line", r.text());
        r.sound("indent");
        r.reset();
        r.keys("C-f");
        r.type("second");
        r.expect(r.e.snapshot()->find.has_value(), "Ctrl+F shows the find bar");
        r.keys("RET");
        r.keys("<escape>");
        r.expect(r.lisp("(line-number-at-pos)") == "2", "and goes to the match", r.lisp("(line-number-at-pos)"));
        r.sound("find");
    } else {
        r.keys("C-s");
        r.type("second");
        r.keys("RET");
        r.expect(r.lisp("(line-number-at-pos)") == "2", "C-s goes to the match", r.lisp("(line-number-at-pos)"));
        r.sound("isearch");
        r.reset();
        r.keys("C-k C-x h C-w");
        r.expect(r.text() == "\"\"", "C-x h C-w empties the buffer", r.text());
        r.sound("kill");
    }
}

inline void scenario_panes(Run& r) {
    r.title("panes and workspaces: split, click across, close");
    r.reset();
    r.keys(r.beginner ? "C-\\" : "C-x 3");
    r.expect(r.e.snapshot()->windows.size() == 2, "a split makes two panes");
    r.sound("split");
    const int here = r.window();
    int other = here;
    for (const auto& w : r.e.snapshot()->windows) if (w.id != here) other = w.id;
    if (const auto s = r.h.cell(other, 1, 1); r.expect(s.has_value(), "the other pane's text is on screen")) {
        r.h.click(*s, Button::left, 1);
        r.h.settle();
        r.expect(r.window() == other, "a click in the other pane goes there");
        r.sound("click across");
    }
    (void)r.lisp("(call-interactively 'delete-window)");
    r.h.settle();
    r.expect(r.e.snapshot()->windows.size() == 1, "closing a pane leaves one");
    r.sound("close a pane");

    r.keys(r.beginner ? "C-t" : "C-x t 2");
    r.expect(r.e.snapshot()->workspaces.size() == 2, "a second workspace opens");
    r.sound("new workspace");
    if (r.find("Tab", {0})) {
        r.click("Tab", {0});
        r.expect(r.e.snapshot()->workspace == 0, "a click on its tab goes to the first");
        r.sound("click a workspace");
        r.click("TabClose", {1});
        r.expect(r.e.snapshot()->workspaces.size() <= 1, "× closes the second");
        r.sound("close a workspace");
    }
}

inline void scenario_idle(Run& r) {
    r.title("left alone, the editor does nothing: no frame drawn, no snapshot published");
    r.reset();
    const auto before = r.e.snapshot()->seq;
    const auto why = r.h.restless();
    r.expect(why.empty(), "an idle window asks for no frames", why);
    r.expect(r.e.snapshot()->seq == before, "an idle Lisp has nothing to say");
    r.sound("idle");
}

// ── the crawl ───────────────────────────────────────────────────────────

/// Drawn to be read or measured, not to act: nothing need happen on a click.
inline bool passive(const Spot& s) {
    static const std::set<std::string> k{"Split", "Divider", "ModeLine", "EchoArea", "Minibuffer", "Tooltip",
                                         "Palette", "Popup", "FrameRoot", "Cursor"};
    if (s.kind == "ModeLineSeg" && s.args[1] == 0) return true;   // the pane's number: selects a pane already selected
    return k.contains(s.kind);
}

/// Of a long list, the first few rows stand for the rest; menus are clicked whole.
inline bool sampled_out(const Spot& s) {
    static const std::set<std::string> rows{"SidebarRow", "Candidate", "PopupItem", "PageRecent"};
    return rows.contains(s.kind) && !s.args.empty() && s.args.back() > 2;
}

inline void crawl(Run& r) {
    // quitting is one of the things to click: note it, don't do it
    (void)r.lisp("(progn (defvar eemacs-accept-quit nil)"
                 " (advice-add 'kill-emacs :override (lambda (&rest _) (setq eemacs-accept-quit t)) '((name . accept))))");
    struct Screen { const char* name; std::function<void()> open; };
    std::vector<Screen> screens{
        {"editing", [] {}},
        {"split", [&] { (void)r.lisp("(progn (split-window-right) (split-window-below))"); }},
        {"two workspaces", [&] { (void)r.lisp("(tab-bar-new-tab)"); }},
        {"a selection", [&] { (void)r.lisp("(progn (goto-char 1) (push-mark 1 t t) (forward-word))"); }},
        {"command palette", [&] { r.keys("M-x"); }},
        {"start page", [&] { (void)r.lisp("(eemacs-show-page \"Welcome\")"); }},
        {"settings", [&] { (void)r.lisp("(eemacs-show-page \"Settings\")"); }},
        {"folder", [&] { (void)r.lisp("(dired " + Run::str(r.dir.string()) + ")"); }},
        {"help", [&] { (void)r.lisp("(describe-function 'car)"); }},
    };
    // every menu is a screen of its own
    r.reset();
    std::vector<std::pair<std::string, int>> menus;
    for (const auto& s : r.h.spots())
        if (s.kind == "MenuTitle") menus.emplace_back("menu " + std::to_string(s.args[0]), s.args[0]);
    r.expect(!menus.empty(), "there is a menu bar");
    for (const auto& [name, i] : menus) screens.push_back({name.c_str(), [&r, i] { r.click("MenuTitle", {i}); }});

    for (const auto& scr : screens) {
        const auto arrive = [&] { r.reset(); scr.open(); r.h.settle(); };
        arrive();
        r.sound(std::string("screen: ") + scr.name);
        // in a menu's screen, the menu is what's new
        const bool menu = std::string_view(scr.name).starts_with("menu ");
        std::vector<Spot> todo;
        for (const auto& found : r.h.spots()) {
            const Spot s = r.placed(found);
            const bool dup = std::ranges::any_of(todo, [&](const Spot& t) { return t.same(s); });
            if (!dup && !sampled_out(s) && (!menu || s.kind == "MenuItem")) todo.push_back(s);
        }
        std::printf("crawl: %s, %zu things to click\n", scr.name, todo.size());
        std::fflush(stdout);
        r.expect(!todo.empty(), std::string(scr.name) + " has something to click");
        std::map<int, std::pair<int, int>> choices;   // a settings row: options clicked, options that did nothing
        for (const auto& want : todo) {
            arrive();
            std::optional<Spot> s;
            for (const auto& now : r.h.spots()) if (r.placed(now).same(want)) { s = now; break; }
            if (!r.expect(s.has_value(), std::string(scr.name) + ": " + want.name() + " is there again after a reset")) continue;
            const std::string step = std::string(scr.name) + ": click " + want.name();
            r.h.point(*s);
            r.h.settle();
            const auto before = r.h.picture();
            const auto seq = r.e.snapshot()->seq;
            r.h.click(*s, Button::left, 1);
            r.h.settle();
            const bool acted = r.e.snapshot()->seq != seq || r.h.picture() != before;
            if (s->kind == "PageSetting" || s->kind == "PageTab") {   // the option already chosen has nothing to do
                auto& c = choices[s->kind == "PageTab" ? -1 : s->args[1]];
                ++c.first;
                c.second += !acted;
            } else if (!passive(*s)) r.expect(acted, step + " does something");
            r.sound(step);
        }
        for (const auto& [row, c] : choices)
            r.expect(c.second <= 1 && c.second < c.first, std::string(scr.name) + ": every option of " +
                     (row < 0 ? "the tab strip" : "setting " + std::to_string(row)) + " but the current one does something",
                     std::to_string(c.second) + " of " + std::to_string(c.first) + " do nothing");
    }
    (void)r.lisp("(advice-remove 'kill-emacs 'accept)");
}

/// PART: "contract", "scenarios", "crawl" or "all". Returns the exit status.
inline int run(Engine& e, Host& h, bool beginner, const std::filesystem::path& out, std::string_view part,
               const std::filesystem::path& lisp_dir) {
    Run r{e, h, beginner, out / "files", out};
    std::filesystem::remove_all(r.dir);
    std::filesystem::create_directories(r.dir);
    (void)r.lisp("(setq auto-save-default nil make-backup-files nil create-lockfiles nil)");
    // EEMACS_ACCEPT_TRACE=1: where the last errors were signalled, printed with a failure
    if (std::getenv("EEMACS_ACCEPT_TRACE"))
        (void)r.lisp("(progn (defvar eemacs-accept-traces nil) (setq signal-hook-function (lambda (s d) (let ((signal-hook-function nil))"
                     " (push (format \"%S %S\\n%s\" s d (with-output-to-string (backtrace))) eemacs-accept-traces)"
                     " (when (nthcdr 2 eemacs-accept-traces) (setcdr (cdr eemacs-accept-traces) nil))))))");
    const auto t0 = std::chrono::steady_clock::now();
    h.settle();
    r.sound("startup");
    if (part == "contract" || part == "all") {
        contract_names(r, lisp_dir);
        contract_clicks(r);
        contract_keys(r);
    }
    if (part == "scenarios" || part == "all") {
        scenario_tabs(r);
        scenario_close_command(r);
        scenario_prompt(r);
        scenario_text(r);
        scenario_edit(r);
        scenario_panes(r);
        scenario_idle(r);
    }
    if (part == "crawl" || part == "all") crawl(r);
    std::printf("%s: %d checks, %d failed, %.1f s\n", r.failures ? "NOT ACCEPTED" : "accepted", r.checks, r.failures,
                std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    return r.failures ? 1 : 0;
}

/// The status a run exits with when there is no Emacs Lisp to test: CTest
/// reports it as skipped, never as passed.
inline constexpr int kSkipped = 77;

} // namespace eemacs::elisp::acceptance
