#pragma once
// eemacs::elisp::acceptance — does the editor work, as a person uses it?
//
// One set of checks, run against both frontends through a small Host adapter
// (tests/gui/accept.cpp, tests/tui/accept.cpp). Clicks land on the painted
// coordinates of what is on screen and go through the real reducers into the
// real engine; nothing here calls the Lisp a click is supposed to reach.
//
//   contract   what must hold before anyone clicks: no eemacs function is
//              defined twice, every form a click posts names a function that
//              takes those arguments, every shortcut shown runs its command
//   scenarios  tabs, prompts, workspaces, selection, editing, panes, menus
//   crawl      every clickable thing on every screen, clicked: each must do
//              something, and none may break anything
//   commands   a beginner's palette: every command it names, run from it
//
// After EVERY step the frame must be sound (`Run::sound`): no Lisp error, no
// broken part of the frame state, no layout issue, the windows drawn are
// Lisp's windows, Lisp is back waiting for input, and a beginner reads no
// word of Emacs's (`jargon`).

#include <algorithm>
#include <chrono>
#include <thread>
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
#include <eemacs/core/palette.hpp>
#include <eemacs/core/settings.hpp>

#include <eemacs/elisp/engine.hpp>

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
    /// Every piece of text on screen, tooltips included (empty: can't tell).
    virtual std::vector<std::string> words() { return {}; }
    /// Whether the frontend runs commands of its own from the palette (Choose Theme).
    [[nodiscard]] virtual bool own_commands() const { return false; }
    virtual void shot(const std::string& path_without_extension) = 0;
};

/// The word in S only an Emacs user knows ("" if none). VISION.md: beginner
/// mode is the same program, named differently.
[[nodiscard]] inline std::string jargon(std::string s) {
    static const std::regex fine(R"(Emacs Mode|[Nn]o Lisp|Lisp command names.*|M-x with every symbol.*|^Emacs[- ]Lisp$|^[Ee]lisp$)");
    static const std::regex words(R"(\b(mini)?buffers?\b|\b(e?lisp|yank\w*|kill\w*|defun|sexps?|xref|eglot|flymake|eldoc|dired|jsonrpc)\b)"
                                  R"(|\b(major|minor) modes?\b|\b\w+-mode\b|\beemacs-[a-z]+|\bprefix arg)", std::regex::icase);
    static const std::regex keys(R"((^|[\s(`'])[CM]-[^\s]|\*[A-Z][^*]*\*)");
    s = std::regex_replace(s, fine, "");
    std::smatch m;
    if (std::regex_search(s, m, words) || std::regex_search(s, m, keys)) return m.str();
    return {};
}

struct Run {
    Engine&     e;
    Host&       h;
    bool        beginner;
    std::filesystem::path dir;   // the files the checks edit (made fresh)
    std::filesystem::path out;   // pictures of failures
    int checks = 0, failures = 0;
    std::set<std::string> read;   // jargon already reported
    bool emacs_docs = false;      // Emacs's own help is on screen: its words, not ours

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
        if (e.snapshot()->beginner && !emacs_docs) {   // not after Help > Emacs Mode
            // an extension's name and description are its author's words, not the editor's
            const auto theirs = [x = e.snapshot()->extensions](const std::string& w) {
                if (!x) return false;
                for (const auto& row : x->rows) if (w == row.name || w == row.summary || w == row.version || w == row.source) return true;
                return false;
            };
            for (const auto& w : h.words())
                if (const auto j = jargon(w); !j.empty() && !theirs(w) && read.insert(w).second)
                    ok &= expect(false, step + ": in plain words", "\"" + j + "\" in: " + w);
        }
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
        (void)lisp("(progn (mapc #'eemacs--terminal-close (eemacs--terminals))"
                   " (when (window-parameter nil 'window-side) (select-window (window-main-window)))"
                   " (eemacs-menu-close) (when (cdr (funcall tab-bar-tabs-function)) (tab-bar-close-other-tabs))"
                   " (dolist (b (buffer-list)) (when (or (buffer-file-name b) (string-match-p \"\\\\`untitled\" (buffer-name b))"
                   "   (eq (buffer-local-value 'major-mode b) 'dired-mode)) (with-current-buffer b (set-buffer-modified-p nil)) (kill-buffer b)))"
                   " (delete-other-windows) (setq eemacs--errors nil eemacs--state-errors nil))");
        std::ofstream(dir / "a.txt") << "alpha beta gamma\nsecond line\nthird line\n";
        std::ofstream(dir / "b.txt") << "bravo\n";
        std::ofstream(dir / "c.txt") << "charlie\n";
        std::string open = "(progn (setq default-directory " + str(dir.string() + "/") + ")";
        for (const char* f : {"a.txt", "b.txt", "c.txt", "a.txt"}) open += " (find-file " + str(path(f)) + ")";
        // what the last screen showed had a tab, until now
        (void)lisp(open + " (dolist (b (buffer-list)) (with-current-buffer b (setq eemacs--tabbed nil))) (goto-char 1) (deactivate-mark) (message nil))");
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
    for (const auto& f : std::filesystem::recursive_directory_iterator(lisp_dir)) {
        if (!f.is_regular_file() || f.path().extension() != ".el") continue;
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
        forms.push_back(m::completion_wheel(b));
    }
    for (auto& f : {m::drag(1, 0, 0), m::scroll_to(1, 0), m::menu_choose(0), m::menu_close(), m::menu_bar_open("file"),
                    m::mode_line_segment(1, "buffer"), m::crumb(1, "/tmp/"), m::crumb(1, ""), m::workspace_new(),
                    m::popup_insert(0), m::candidate(0), m::definition_at(1, 0, 0), m::cursor_add_at(1, 0, 0), m::column_select(1, 0, 0, 0, 0), m::select_line(1, 0)})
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
        else if (k == "Esc") k = "<escape>";
        else if (k == "Backspace") k = "<backspace>";
        else if (k == "Delete") k = "<delete>";
        else if (k == "Tab") k = "<tab>";
        else if (k == "\u2190") k = "<left>";
        else if (k == "\u2192") k = "<right>";
        else if (k == "\u2191") k = "<up>";
        else if (k == "\u2193") k = "<down>";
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
    // a beginner sees no C-x key: Ctrl+X cuts
    r.expect(shown > 20, "there are shortcuts to check", std::to_string(shown));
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
    r.expect(r.tab("a.txt") < 0 && (r.beginner || r.e.snapshot()->tabs.empty()), "the last tab closes too");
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
    if (r.beginner)   // each pane has its own tabs: the other one keeps the file
        r.expect(r.is("(and (get-buffer \"a.txt\") (not (eq (window-buffer (selected-window)) (get-buffer \"a.txt\"))))"),
                 "closing a tab in one pane leaves the file open in the other", r.lisp("(mapcar (lambda (w) (buffer-name (window-buffer w))) (window-list))"));
    else
        r.expect(r.lisp("(mapcar (lambda (w) (buffer-name (window-buffer w))) (window-list))") == "(\"b.txt\" \"b.txt\")",
                 "every window that showed the file gets the next tab");
    r.sound("close a file shown twice");

    r.reset();
    const std::string odd = "we\"ird \\ \xC3\xA9 (1).txt";
    std::ofstream(r.dir / odd) << "odd\n";
    (void)r.lisp("(progn (find-file " + Run::str(r.path(odd)) + ") (switch-to-buffer \"a.txt\"))");
    r.h.settle();
    const int at = r.tab(odd);
    r.expect(at >= 0, "the file has a tab");
    r.click("BufferTab", {w(), at});
    r.expect(r.is("(equal (buffer-file-name (window-buffer (selected-window))) " + Run::str(r.path(odd)) + ")"),
             "a name with quotes, a backslash and accents is just a name", r.buffer());
    r.click("BufferTabClose", {w(), r.tab(odd)});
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
    r.type("UNSAVED ");
    r.e.link().post("(kill-buffer \"a.txt\")");
    r.h.settle();
    if (r.beginner && r.prompting() && r.find("Candidate", {1})) {
        r.click("Candidate", {1});
        r.expect(!r.prompting(), "one click on an answer chooses it");
        r.expect(r.is("(null (get-buffer \"a.txt\"))"), "\"Close without saving\" closes the file");
    }
    r.sound("click an answer");
    if (r.beginner) {
        r.reset();
        r.e.link().post("(setq eemacs--test-read (read-string \"Name: \" \"old\"))");
        r.h.settle();
        r.keys("C-a");
        r.type("new");
        r.keys("RET");
        r.expect(r.is("(equal eemacs--test-read \"new\")"), "Ctrl+A in a prompt selects what's typed, to type over",
                 r.lisp("(and (boundp 'eemacs--test-read) eemacs--test-read)"));
        r.sound("select all in a prompt");
    }
    r.reset();
    r.keys(open);
    r.keys("C-g");
    r.expect(!r.prompting(), "C-g closes it");
    r.sound("cancel a prompt");
}

/// What Zed has around the text (lisp/editor/): folds, history, preview tabs, find's options.
inline void scenario_zed(Run& r) {
    if (!r.beginner) return;
    r.title("what a selection, a bracket and a search leave the cursor at, as every editor does");
    r.reset();
    {
        // ^ is the cursor; a line ends with /
        const auto check = [&](const char* what, std::string_view mode, std::string text, std::string_view keys, const std::string& want) {
            const auto at = text.find('^');
            text.erase(at, 1);
            (void)r.lisp("(progn (deactivate-mark) (erase-buffer) (" + std::string(mode) + ") (insert " + Run::str(text) + ") (goto-char " + std::to_string(at + 1) + ") (setq buffer-undo-list nil))");
            r.h.settle();
            r.keys(keys);
            auto s = r.lisp("(string-replace \"\n\" \"/\" (concat (buffer-substring-no-properties 1 (point)) \"^\" (buffer-substring-no-properties (point) (point-max))))");
            if (s.size() >= 2) s = s.substr(1, s.size() - 2);
            r.expect(s == want, what, s);
        };
        check("Right ends a selection at its end", "text-mode", "^abc def\n", "C-S-<right> <right> X", "abcX^ def/");
        check("Left at its start", "text-mode", "abc^ def\n", "S-<left> S-<left> <left> X", "aX^bc def/");
        check("at every cursor", "text-mode", "^foo bar foo\n", "C-d C-d <right> X", "fooX bar fooX^/");
        check("Up leaves it from its first line", "text-mode", "a\nb\n^c\nd\n", "S-<down> <up> X", "a/X^b/c/d/");
        check("a bracket goes around it, and the next around that", "js-mode", "^abc d\n", "C-S-<right> ( [", "([abc^]) d/");
        check("and typing takes its place", "js-mode", "^abc\n", "C-S-<right> ( x", "(x^)/");
        check("Escape leaves the match found selected", "text-mode", "^one two one two\n", "C-f t w o <escape> X", "one X^ one two/");
        check("a third quote brings three", "python-mode", "x = ^\n", "\" \" \" a", "x = \\\"\\\"\\\"a^\\\"\\\"\\\"/");
        check("a shell's fi goes under its if", "sh-mode", "if a; then\n    b\n    ^\n", "f i", "if a; then/    b/fi^/");
        check("and back when it was a find", "sh-mode", "if a; then\n    b\n    ^\n", "f i n d", "if a; then/    b/    find^/");
        check("Ctrl+Backspace leaves what was copied", "text-mode", "^abc def\n", "C-S-<right> C-c <end> C-<backspace> C-v", "abc abc^/");
        check("and stops at a line's start", "text-mode", "a\n^b\n", "C-<backspace>", "a^b/");
        check("two cuts are two", "text-mode", "^a\nb\nc\n", "C-x C-x C-v", "b/^c/");
        check("every cursor copies its own", "text-mode", "^one\ntwo\n", "C-M-<down> C-S-<right> C-c <end> C-v", "oneone/twotwo^/");
        check("or cuts its line", "text-mode", "^one\ntwo\nthree\n", "C-M-<down> C-x", "^three/");
        check("a bracket goes around every selection", "js-mode", "^foo foo\n", "C-d C-d ( x", "(x) (x^)/");
        check("Ctrl+End ends a selection", "text-mode", "a^b\nc", "C-a C-<end> x", "ab/cx^");
        r.keys("S-<f10>");
        r.expect(r.is("(and eemacs--menu t)"), "Shift+F10 opens the right click's menu");
        (void)r.lisp("(eemacs-menu-close)");
        r.sound("typing");
    }
    r.title("folding, back and forward, preview tabs, find options");
    r.reset();
    (void)r.lisp("(progn (erase-buffer) (insert \"def f():\\n    a = 1\\n    if a:\\n        b = 2\\n    return a\\n\\nint g() {\\n    x;\\n}\\nend\\n\")"
                 " (goto-char 1))");
    r.h.settle();
    const auto folds = [&] {
        std::string out;
        for (const auto& [line, folded] : r.e.snapshot()->selected_window()->folds) out += std::to_string(line) + (folded ? "+ " : " ");
        return out;
    };
    r.expect(folds() == "6 2 0 ", "every block has a fold arrow", folds());
    r.e.link().post("(eemacs-fold-click " + std::to_string(r.window()) + " 0)");
    r.h.settle();
    r.expect(folds() == "6 0+ ", "a click on the arrow folds the block", folds());
    r.expect(r.is("(invisible-p (save-excursion (goto-char 1) (forward-line 1) (point)))"), "its lines are hidden");
    r.keys("C-k C-0");
    r.expect(r.is("(equal (buffer-substring-no-properties (overlay-start (eemacs--fold-at (save-excursion (goto-char 1) (forward-line 6) (point))))"
                  " (overlay-end (eemacs--fold-at (save-excursion (goto-char 1) (forward-line 6) (point))))) \"\\n    x;\\n\")"),
             "Ctrl+K Ctrl+0 folds all; a closing brace stays beside the dots");
    r.keys("C-k C-j");
    r.expect(folds() == "6 2 0 ", "Ctrl+K Ctrl+J opens them", folds());
    r.sound("folds");

    r.reset();
    (void)r.lisp("(progn (goto-char (point-max)) (dotimes (_ 60) (insert \"line\\n\")) (goto-char 1) (eemacs--nav-note t))");
    r.keys("C-g");
    r.type("50");
    r.keys("RET");
    r.keys("C-M--");
    r.expect(r.lisp("(line-number-at-pos)") == "1", "Ctrl+Alt+- goes back to before the jump", r.lisp("(line-number-at-pos)"));
    r.keys("C-M-_");
    r.expect(r.lisp("(line-number-at-pos)") == "50", "and forward again", r.lisp("(line-number-at-pos)"));
    r.sound("history");

    r.reset();
    (void)r.lisp("(dolist (f '(\"p1.txt\" \"p2.txt\")) (write-region \"x\\n\" nil (expand-file-name f " + Run::str(r.dir.string()) + ")))");
    const auto open = [&](const char* f) {
        r.e.link().post("(eemacs-open-from-panel (expand-file-name \"" + std::string(f) + "\" " + Run::str(r.dir.string()) + "))");
        r.h.settle();
    };
    open("p1.txt");
    open("p2.txt");
    r.expect(r.tab("p1.txt") < 0 && r.tab("p2.txt") >= 0, "a file only looked at gives its tab to the next");
    r.type("k");
    open("p1.txt");
    r.expect(r.tab("p2.txt") >= 0 && r.tab("p1.txt") >= 0, "one that was edited keeps it");
    (void)r.lisp("(progn (with-current-buffer \"p2.txt\" (set-buffer-modified-p nil)) (kill-buffer \"p2.txt\") (kill-buffer \"p1.txt\")"
                 " (dolist (f '(\"p1.txt\" \"p2.txt\")) (delete-file (expand-file-name f " + Run::str(r.dir.string()) + "))))");
    r.sound("preview tabs");

    r.reset();
    (void)r.lisp("(progn (erase-buffer) (insert \"cat Cat concat\\n\") (goto-char 1))");
    r.keys("C-f");
    r.type("cat");
    const auto total = [&](int want) {   // isearch counts after a short pause
        for (int i = 0; i < 150; ++i) {
            r.h.settle();
            if (const auto s = r.e.snapshot(); s->find && s->find->total == want) return want;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        const auto s = r.e.snapshot();
        return s->find ? s->find->total : -1;
    };
    r.expect(total(3) == 3, "find ignores case");
    r.keys("M-c");
    r.expect(total(2) == 2 && r.e.snapshot()->find->match_case, "Alt+C minds it");
    r.keys("M-w");
    r.expect(total(1) == 1 && r.e.snapshot()->find->whole_word, "Alt+W finds whole words");
    r.keys("M-w M-c M-RET");
    r.type("dog");
    r.expect(r.text() == "\"dog dog condog\n\"", "Alt+Enter selects every match, to type over", r.text());
    r.keys("<escape>");
    r.sound("find options");

    // rows of a wrapped line: words of ten columns, forty to a row
    r.reset();
    (void)r.lisp("(progn (erase-buffer) (dotimes (_ 3) (dotimes (_ 9) (insert \"wordwordw \")) (insert \"\\n\")) (goto-char 6) (setq eemacs--wrap t)"
                 " (set-window-parameter (selected-window) 'eemacs--wrap-cols 40))");
    (void)r.lisp("(setq eemacs--test-rows (eemacs--rows-here))");
    r.expect(r.is("(equal eemacs--test-rows '(0 0 40 80))"), "a long line's rows break between words", r.lisp("eemacs--test-rows"));
    const auto at = [&](const char* form) { return r.lisp(("(progn " + std::string(form) + " (list (line-number-at-pos) (- (point) (line-beginning-position))))").c_str()); };
    const auto step = [&](const char* cmd) {
        return at(("(set-window-parameter (selected-window) 'eemacs--wrap-cols 40) (setq this-command '" + std::string(cmd) + ") (call-interactively '" + cmd +
                   ") (setq last-command '" + cmd + ")").c_str());
    };
    r.expect(step("eemacs-row-down") == "(1 45)", "Down goes to the next row, not the next line");
    r.expect(step("eemacs-row-down") == "(1 85)", "and the next");
    r.expect(step("eemacs-row-down") == "(2 5)", "then to the next line");
    r.expect(step("eemacs-row-up") == "(1 85)", "Up comes back the same way");
    r.expect(step("eemacs-row-start") == "(1 80)" && step("eemacs-row-start") == "(1 0)", "Home: the row's start, then the line's");
    r.expect(step("eemacs-row-end") == "(1 39)" && step("eemacs-row-end") == "(1 90)", "End: the row's end, then the line's");
    r.sound("rows");

    r.reset();
    (void)r.lisp("(eemacs-pin-tab (get-buffer \"c.txt\"))");
    r.h.settle();
    r.expect(r.tab("c.txt") == 0, "a pinned tab goes first");
    (void)r.lisp("(progn (switch-to-buffer \"a.txt\") (eemacs-close-others))");
    r.h.settle();
    r.expect(r.tab("c.txt") == 0 && r.tab("b.txt") < 0 && r.tab("a.txt") >= 0, "Close Others leaves it");
    (void)r.lisp("(eemacs-pin-tab (get-buffer \"c.txt\"))");
    r.sound("pins");

    // Replace in Project: open files, closed ones, ones in other encodings; and taken back
    r.reset();
    const std::string dir = Run::str((r.dir / "prj").string());
    (void)r.lisp("(let ((coding-system-for-write 'no-conversion)) (make-directory " + dir + " t)"
                 " (write-region \"foo Foo\\r\\nfoo\\r\\n\" nil (expand-file-name \"dos.txt\" " + dir + "))"
                 " (write-region (unibyte-string ?f ?o ?o 233 10) nil (expand-file-name \"latin.txt\" " + dir + "))"
                 " (write-region \"no match\\n\" nil (expand-file-name \"other.txt\" " + dir + ")))");
    const auto bytes = [&](const char* f) {
        return r.lisp("(with-temp-buffer (set-buffer-multibyte nil) (insert-file-contents-literally (expand-file-name \"" + std::string(f) + "\" " + dir + ")) (append (buffer-string) nil))");
    };
    const std::string dos = bytes("dos.txt"), latin = bytes("latin.txt");
    (void)r.lisp("(eemacs--project-replace \"foo\" \"ba\" (mapcar (lambda (f) (expand-file-name f " + dir + ")) '(\"dos.txt\" \"latin.txt\")) \"\")");
    r.expect(bytes("dos.txt") == "(98 97 32 98 97 13 10 98 97 13 10)", "every match is replaced, line ends kept", bytes("dos.txt"));
    r.expect(bytes("latin.txt") == "(98 97 233 10)", "a file that isn't UTF-8 keeps its other bytes", bytes("latin.txt"));
    (void)r.lisp("(eemacs-undo-project-replace)");
    r.expect(bytes("dos.txt") == dos && bytes("latin.txt") == latin, "and it can be taken back", bytes("dos.txt"));
    (void)r.lisp("(delete-directory " + dir + " t)");
    r.sound("replace in project");
}

/// The debugger (eemacs-debug.el), against an adapter played by the test.
inline void scenario_debug(Run& r) {
    if (!r.beginner) return;
    r.title("panes have their own tabs; a folder opens as the project");
    r.reset();
    const auto tabs_of = [&](const char* which) {
        return r.lisp(std::string("(progn (eemacs--tabs-sync (eemacs--panes) (selected-window)) (mapcar #'buffer-name (eemacs--pane-tabs ") + which + ")))");
    };
    (void)r.lisp("(progn (switch-to-buffer \"b.txt\") (switch-to-buffer \"a.txt\"))");
    r.h.settle();
    r.keys("C-\\");
    r.expect(r.e.snapshot()->windows.size() == 2 && tabs_of("(selected-window)") == "(\"a.txt\")", "a split starts with the file it shows",
             tabs_of("(selected-window)"));
    r.expect(r.is("(member \"b.txt\" (mapcar #'buffer-name (eemacs--pane-tabs (car (eemacs--panes)))))"), "the first pane keeps its tabs");
    (void)r.lisp("(find-file (expand-file-name \"c.txt\" " + Run::str(r.dir.string()) + "))");
    r.h.settle();
    r.expect(tabs_of("(selected-window)") == "(\"a.txt\" \"c.txt\")", "a file opens a tab in the pane it opened in", tabs_of("(selected-window)"));
    r.keys("C-w");
    r.expect(tabs_of("(selected-window)") == "(\"a.txt\")" && r.is("(get-buffer \"c.txt\")") , "Ctrl+W closes that tab",  tabs_of("(selected-window)"));
    r.keys("C-w");
    r.expect(r.e.snapshot()->windows.size() == 1 && r.is("(get-buffer \"a.txt\")"), "the pane closes with its last tab; the file stays open in the other");
    r.sound("panes");
    r.reset();
    (void)r.lisp("(progn (switch-to-buffer \"b.txt\") (switch-to-buffer \"a.txt\"))");
    r.h.settle();
    r.e.link().post("(eemacs-drop-tab " + std::to_string(r.window()) + " " + std::to_string(r.window()) + " \"b.txt\" 'right)");
    r.h.settle();
    r.expect(r.e.snapshot()->windows.size() == 2 && tabs_of("(selected-window)") == "(\"b.txt\")" &&
             r.is("(not (memq (get-buffer \"b.txt\") (eemacs--pane-list (car (eemacs--panes)))))"),
             "a tab dropped on a pane's right edge gets a pane of its own", tabs_of("(selected-window)"));
    r.e.link().post("(eemacs-drop-tab " + std::to_string(r.window()) + " (eemacs--window-id (car (eemacs--panes))) \"b.txt\")");
    r.h.settle();
    r.expect(r.e.snapshot()->windows.size() == 1 && r.is("(memq (get-buffer \"b.txt\") (eemacs--pane-list (selected-window)))"),
             "dropped back on the other pane it moves there, and its empty pane closes", std::to_string(r.e.snapshot()->windows.size()));
    // dropped among its own pane's tabs it takes that place: in front of a tab, or after the last
    (void)r.lisp("(progn (switch-to-buffer \"a.txt\") (eemacs--keep-tab) (switch-to-buffer \"b.txt\") (eemacs--keep-tab))");
    r.h.settle();
    const std::string was = tabs_of("(selected-window)");
    r.e.link().post("(eemacs-drop-tab " + std::to_string(r.window()) + " " + std::to_string(r.window()) + " \"b.txt\" nil \"a.txt\")");
    r.h.settle();
    r.expect(r.e.snapshot()->windows.size() == 1 && r.is("(equal (car (mapcar #'buffer-name (eemacs--pane-list (selected-window)))) \"b.txt\")"),
             "a tab dropped in front of another in its own strip goes there", was + " -> " + tabs_of("(selected-window)"));
    r.e.link().post("(eemacs-drop-tab " + std::to_string(r.window()) + " " + std::to_string(r.window()) + " \"b.txt\" nil 'end)");
    r.h.settle();
    r.expect(r.is("(equal (car (last (mapcar #'buffer-name (eemacs--pane-list (selected-window))))) \"b.txt\")"),
             "and dropped past the last tab it is the last", tabs_of("(selected-window)"));
    // every side of a pane takes a new one: left and above as well
    r.e.link().post("(eemacs-drop-tab " + std::to_string(r.window()) + " " + std::to_string(r.window()) + " \"b.txt\" 'left)");
    r.h.settle();
    r.expect(r.e.snapshot()->windows.size() == 2 && tabs_of("(selected-window)") == "(\"b.txt\")" &&
             r.is("(eq (selected-window) (car (eemacs--panes)))"),
             "a tab dropped on a pane's left edge gets a pane there, before the other", tabs_of("(selected-window)"));
    // the keyboard's way: Ctrl+K Alt+Right sends the tab to the pane on the right
    r.keys("C-k M-<right>");
    r.expect(r.e.snapshot()->windows.size() == 1 && r.is("(memq (get-buffer \"b.txt\") (eemacs--pane-list (selected-window)))"),
             "Move Tab to Pane on the Right puts it in that pane (its own, emptied, closes)", std::to_string(r.e.snapshot()->windows.size()));
    r.keys("C-k M-<down>");
    r.expect(r.e.snapshot()->windows.size() == 2 && tabs_of("(selected-window)") == "(\"b.txt\")" &&
             r.is("(window-in-direction 'above (selected-window))"),
             "with no pane that way it makes one: Move Tab to Pane Below", tabs_of("(selected-window)"));
    (void)r.lisp("(progn (delete-other-windows) (set-window-parameter (selected-window) 'eemacs-tabs (list (get-buffer \"a.txt\") (get-buffer \"b.txt\"))))");
    r.h.settle();
    // a file dragged from the project panel opens where it is dropped, to stay
    (void)r.lisp("(when (get-buffer \"c.txt\") (kill-buffer \"c.txt\"))");
    r.e.link().post("(eemacs-drop-file (expand-file-name \"c.txt\" " + Run::str(r.dir.string()) + ") " + std::to_string(r.window()) + " 'below)");
    r.h.settle();
    r.expect(r.e.snapshot()->windows.size() == 2 && tabs_of("(selected-window)") == "(\"c.txt\")" &&
             r.is("(not (buffer-local-value 'eemacs--preview (get-buffer \"c.txt\")))"),
             "a file dropped on a pane's bottom edge opens in a new pane there, as a tab that stays", tabs_of("(selected-window)"));
    (void)r.lisp("(progn (kill-buffer \"c.txt\") (delete-other-windows))");
    r.h.settle();
    r.e.link().post("(eemacs-drop-file (expand-file-name \"c.txt\" " + Run::str(r.dir.string()) + ") " + std::to_string(r.window()) + ")");
    r.h.settle();
    r.expect(r.e.snapshot()->windows.size() == 1 && r.is("(and (equal (buffer-name) \"c.txt\") (not eemacs--preview))"),
             "dropped on the middle of a pane it opens in that pane", r.lisp("(buffer-name)"));
    (void)r.lisp("(progn (kill-buffer \"c.txt\") (switch-to-buffer \"a.txt\"))");
    r.h.settle();
    r.sound("drag a tab");
    {
        const std::string dir = Run::str((r.dir / "other").string());
        (void)r.lisp("(progn (make-directory " + dir + " t) (write-region \"hi\\n\" nil (expand-file-name \"in-other.txt\" " + dir + ")))");
        (void)r.lisp("(eemacs--switch-project " + dir + ")");
        r.h.settle();
        r.expect(r.is("(and (equal (file-name-as-directory default-directory) (file-name-as-directory " + dir + ")) (null (eemacs--file-buffers)))"),
                 "Open Folder makes it the project and closes the old one's files", r.lisp("default-directory"));
        r.expect(r.is("(equal (cdr eemacs--frontend-request) (concat \"project \" (directory-file-name " + dir + ")))"), "and the window is told to show it",
                 r.lisp("eemacs--frontend-request"));
        (void)r.lisp("(progn (eemacs--switch-project " + Run::str(r.dir.string()) + ") (delete-directory " + dir + " t)"
                     " (dolist (f '(\"a.txt\" \"b.txt\" \"c.txt\")) (find-file-noselect (expand-file-name f " + Run::str(r.dir.string()) + "))))");
        r.h.settle();
        r.sound("open folder");
        // the files open in a folder come back when it is opened again
        r.reset();
        const std::string here = Run::str(r.dir.string() + "/");
        (void)r.lisp("(progn (setq eemacs--session-root " + here + " eemacs--session-file (expand-file-name \"sessions-test\" " + here + ") eemacs--session-written nil)"
                     " (switch-to-buffer \"b.txt\") (goto-char 3) (switch-to-buffer \"a.txt\") (switch-to-buffer \"b.txt\"))");
        r.h.settle();
        (void)r.lisp("(progn (eemacs--session-save) (dolist (f '(\"a.txt\" \"b.txt\" \"c.txt\")) (let ((b (get-buffer f))) (when b (with-current-buffer b (set-buffer-modified-p nil)) (kill-buffer b)))))");
        r.expect(r.is("(file-exists-p eemacs--session-file)"), "what is open is written down", r.lisp("eemacs--session-file"));
        // (the session file is found beside the settings, by its own name there)
        (void)r.lisp("(rename-file eemacs--session-file (expand-file-name \"sessions\" " + here + ") t)");
        r.expect(r.is("(eemacs--session-restore " + here + ")"), "a saved session is found", r.lisp("(list eemacs--session-root eemacs-restore-session)"));
        for (int i = 0; i < 200 && !r.is("(and (get-buffer \"a.txt\") (get-buffer \"b.txt\"))"); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        r.h.settle();
        r.expect(r.is("(and (equal (buffer-name) \"b.txt\") (= (point) 3) (get-buffer \"a.txt\"))"), "with the same file in front, the cursor where it was, and the others open",
                 r.lisp("(list (buffer-name) (point) (mapcar #'buffer-name (eemacs--file-buffers)))"));
        (void)r.lisp("(progn (ignore-errors (delete-file eemacs--session-file)) (setq eemacs--session-file nil) (find-file-noselect (expand-file-name \"c.txt\" " + here + ")))");
        r.h.settle();
        r.sound("session");
    }
    r.title("saving tidies; Enter continues a comment; what is selected shows elsewhere");
    r.reset();
    (void)r.lisp("(progn (erase-buffer) (insert \"one  \\ntwo\\t\\nlast\") (eemacs-save))");
    r.expect(r.lisp("(with-temp-buffer (insert-file-contents (expand-file-name \"a.txt\" " + Run::str(r.dir.string()) + ")) (buffer-string))") == "\"one\ntwo\nlast\n\"",
             "saving drops the spaces at the ends of lines and ends the file with a newline");
    (void)r.lisp("(progn (erase-buffer) (setq-local comment-start \"# \" comment-end \"\") (insert \"# a note\") (set-buffer-modified-p nil))");
    r.keys("RET");
    r.type("more");
    r.expect(r.text() == "\"# a note\n# more\"", "Enter on a comment line starts the next as one", r.text());
    (void)r.lisp("(progn (erase-buffer) (insert \"cat dog cat\\ncat\\n\") (goto-char 1) (push-mark 4 t t) (setq deactivate-mark nil))");
    r.h.settle();
    {
        int n = 0;
        for (const auto& o : r.e.snapshot()->selected_window()->overlays) n += o.kind == core::OverlayKind::occurrence;
        r.expect(n == 2, "the other places the selected word appears are marked", std::to_string(n));
    }
    (void)r.lisp("(progn (deactivate-mark) (kill-local-variable 'comment-start) (kill-local-variable 'comment-end))");
    r.sound("tidy, comments, occurrences");
    if (r.is("(and (executable-find \"rg\") t)")) {   // uses a language server can't see are found by searching
        r.reset();
        const std::string dir = Run::str(r.dir.string());
        (void)r.lisp("(progn (write-region \"call wibble_fn(1)\\nnot wibble_fn2\\n\" nil (expand-file-name \"uses.txt\" " + dir + ") nil 'silent)"
                     " (erase-buffer) (insert \"def wibble_fn\\n\") (eemacs-save) (goto-char 6))");
        r.expect(r.lisp("(mapcar (lambda (u) (list (file-name-nondirectory (nth 1 u)) (nth 2 u))) (eemacs--text-uses \"wibble_fn\"))") == "((\"uses.txt\" 1))",
                 "the project is searched for the name as a whole word, this line left out",
                 r.lisp("(mapcar #'car (eemacs--text-uses \"wibble_fn\"))"));
        (void)r.lisp("(delete-file (expand-file-name \"uses.txt\" " + dir + "))");
        r.sound("uses by text");
    }
    // the terminal: a shell moving the cursor right (ESC [ C) isn't asking what the terminal is (ESC [ c)
    r.expect(r.lisp("(progn (require 'term) (let (sent out) (with-temp-buffer (let ((p (make-process :name \"t\" :command '(\"cat\") :buffer (current-buffer) :noquery t)))"
                    " (cl-letf (((symbol-function 'process-send-string) (lambda (_ s) (push s sent))))"
                    "  (advice-add 'term-emulate-terminal :override (lambda (_p s) (setq out s)) '((name . probe) (depth . 100)))"
                    "  (term-emulate-terminal p \"a\\e[Cb\\e[cd\") (advice-remove 'term-emulate-terminal 'probe))"
                    " (delete-process p))) (list (equal out \"a\\e[Cb d\") (equal out \"a\\e[Cbd\") (length sent))))") == "(nil t 1)",
             "the terminal keeps a cursor move and answers one question");
    // fish, around every prompt: the keypad's modes (ESC = / ESC >), the kitty keyboard and modifyOtherKeys --
    // none of it is text, whole or cut in two by the pipe
    r.expect(r.is("(let (out) (with-temp-buffer (let ((p (make-process :name \"t\" :command '(\"cat\") :buffer (current-buffer) :noquery t)))"
                         " (advice-add 'term-emulate-terminal :override (lambda (_p s) (push s out)) '((name . probe) (depth . 100)))"
                         " (term-emulate-terminal p \"a\\e=b\\e>c\\e[>4;1md\\e[=5ue\\e[?uf\\e[<1ug\\e[>4\") (term-emulate-terminal p \";0mh\\e\") (term-emulate-terminal p \"=i\\e[1mj\")"
                         " (advice-remove 'term-emulate-terminal 'probe) (delete-process p))) (equal (apply #'concat (reverse out)) \"abcdefghi\\e[1mj\"))"),
             "the terminal prints none of a modern shell's control sequences");
    r.title("the terminal: its keys are the shell's, and floods of output are quick");
    r.reset();
    (void)r.lisp("(let ((eemacs-terminal-shell \"/bin/cat\")) (eemacs-terminal))");
    r.h.settle();
    r.expect(r.is("(and (eemacs-terminal-p) (get-buffer-process (current-buffer)) t)"), "Ctrl+` opens a terminal", r.lisp("(buffer-name)"));
    r.expect(r.lisp("(list (key-binding (kbd \"C-c\")) (key-binding (kbd \"C-a\")) (key-binding (kbd \"C-r\")) (key-binding (kbd \"C-S-c\")))") ==
                 "(eemacs-terminal-interrupt term-send-raw term-send-raw eemacs-terminal-copy)",
             "Ctrl+C interrupts, Ctrl+A and Ctrl+R are the shell's, Ctrl+Shift+C copies",
             r.lisp("(list (key-binding (kbd \"C-c\")) (key-binding (kbd \"C-a\")) (key-binding (kbd \"C-r\")) (key-binding (kbd \"C-S-c\")))"));
    r.expect(r.lisp("(list (key-binding (kbd \"C-j\")) (key-binding (kbd \"C-`\")))") == "(eemacs-terminal-toggle eemacs-terminal)",
             "Ctrl+J and Ctrl+` hide the panel from inside it", r.lisp("(key-binding (kbd \"C-j\"))"));
    r.expect(r.is("(not (memq (key-binding (kbd \"<escape>\")) '(eemacs-escape keyboard-quit)))") &&
                 r.is("(not (eq (key-binding (kbd \"<tab>\")) 'eemacs-tab))"),
             "Escape and Tab reach the program", r.lisp("(key-binding (kbd \"<escape>\"))"));
    (void)r.lisp("(let ((p (get-buffer-process (current-buffer)))) (set-process-filter p #'ignore)"
                 " (term-emulate-terminal p (mapconcat (lambda (i) (format \"line %d\\r\\n\" i)) (number-sequence 1 400) \"\"))"
                 " (term-emulate-terminal p \"\\e[1mbold\\e[0m\\r\\nlast\"))");
    r.expect(r.is("(string-suffix-p \"line 399\\nline 400\\nbold\\nlast\" (buffer-substring-no-properties (point-min) (point-max)))"),
             "400 lines at once land as they would one by one, and what follows goes on after them",
             r.lisp("(buffer-substring-no-properties (max 1 (- (point-max) 40)) (point-max))"));
    r.expect(r.is("(= (count-lines term-home-marker (point-max)) term-height)"), "the screen is the last rows",
             r.lisp("(list (count-lines term-home-marker (point-max)) term-height)"));
    (void)r.lisp("(eemacs-terminal-new)");
    r.h.settle();
    if (r.beginner) {
        r.expect(r.lisp("(list (key-binding (kbd \"C-p\")) (key-binding (kbd \"<f6>\")))") == "(eemacs-terminal-quick-open eemacs-terminal-next-pane)",
                 "Ctrl+P and F6 are the editor's in a terminal too", r.lisp("(list (key-binding (kbd \"C-p\")) (key-binding (kbd \"<f6>\")))"));
        // an agent is a program in a terminal: it is told which lines are meant
        r.expect(r.lisp("(let ((f (make-temp-file \"eemacs-send\" nil \".txt\" \"one\\ntwo\\nthree\\n\")) said)"
                        " (cl-letf (((symbol-function 'eemacs--terminal-raw) (lambda (s) (setq said s))))"
                        "  (select-window (car (eemacs--panes)))"
                        "  (find-file f) (goto-char 1) (push-mark 1 t t) (goto-char 9)"
                        "  (eemacs-send-to-terminal))"
                        " (prog1 (list (string-suffix-p (concat (file-name-nondirectory f) \":1-2 \") said) (eemacs-terminal-p) (buffer-name))"
                        "  (kill-buffer (get-file-buffer f)) (delete-file f)))") == "(t t \"*Terminal 2*\")",
                 "Ctrl+> names the file and the lines selected in the terminal shown, and goes there");
        r.expect(r.lisp("(let (sent) (cl-letf (((symbol-function 'eemacs--desktop-notify) (lambda (a b) (push (list a b) sent))))"
                        " (eemacs--terminal-wants-you \"*Terminal 2*\" \"\" \"\" \"\" t) (eemacs--terminal-wants-you \"*Terminal*\" \"agent\" \"Done\" \"\" t)"
                        " (eemacs--terminal-wants-you \"*Terminal*\" \"agent\" \"Here\" \"\" nil)) (nreverse sent))") ==
                     "((\"Terminal 2\" \"Wants your attention\") (\"Done\" \"agent\"))",
                 "a program that wants the person is heard on the desktop, only when they are elsewhere");
        r.h.settle();
    }
    r.expect(r.lisp("(mapcar #'buffer-name (eemacs--terminals))") == "(\"*Terminal*\" \"*Terminal 2*\")" && r.is("(equal (buffer-name) \"*Terminal 2*\")"),
             "a second terminal has its own tab", r.lisp("(mapcar #'buffer-name (eemacs--terminals))"));
    // a terminal's tab dragged out of the panel is one pane's tab, once; the panel keeps the others
    const std::string places = "(list (mapcar (lambda (w) (mapcar #'buffer-name (eemacs--pane-tabs w))) (cdr (eemacs--panes)))"
                               " (mapcar #'buffer-name (eemacs--panel-terminals)) (and (eemacs--terminal-window) (buffer-name (window-buffer (eemacs--terminal-window)))))";
    r.e.link().post("(eemacs-drop-tab (eemacs--window-id (eemacs--terminal-window)) (eemacs--window-id (car (eemacs--panes))) \"*Terminal 2*\" 'right)");
    r.h.settle();
    r.expect(r.lisp(places) == "(((\"*Terminal 2*\")) (\"*Terminal*\") \"*Terminal*\")", "a terminal moves to a pane of its own", r.lisp(places));
    {
        int named = 0;
        for (const auto& w : r.e.snapshot()->windows) for (const auto& t : w.tabs) named += t.name == "*Terminal 2*";
        r.expect(named == 1, "and has one tab there", std::to_string(named));
    }
    (void)r.lisp("(eemacs--terminal-dock (get-buffer \"*Terminal 2*\"))");
    r.h.settle();
    r.expect(r.lisp(places) == "(nil (\"*Terminal*\" \"*Terminal 2*\") \"*Terminal 2*\")", "and back to the panel: its pane closes", r.lisp(places));
    (void)r.lisp("(progn (eemacs--terminal-close (get-buffer \"*Terminal 2*\")) (eemacs--terminal-close (get-buffer \"*Terminal*\")))");
    r.h.settle();
    r.expect(r.is("(and (null (eemacs--terminals)) (null (eemacs--terminal-window)) (eq (key-binding (kbd \"C-c\")) 'eemacs-copy))"),
             "closing the last one closes the panel, and Ctrl+C copies again in a file", r.lisp("(list (buffer-name) (key-binding (kbd \"C-c\")))"));
    r.sound("terminal");
    // Extensions: Zed's page over package.el. A made-up catalogue and no installer: nothing here downloads.
    r.title("extensions: a search box over the catalogue, a key each to install and switch on");
    r.reset();
    (void)r.lisp("(progn (require 'package)"
                 " (advice-add 'eemacs-ext--build :override (lambda () (setq eemacs-ext--catalogue"
                 "  (list (list \"alpha-mode\" 'eemacs-accept-alpha-mode \"1.0\" \"Alpha files\" \"gnu\" \"alpha-mode alpha files\" 'language)"
                 "        (list \"beta-theme\" 'eemacs-accept-beta-theme \"2024-01-31\" \"A calm theme\" \"melpa\" \"beta-theme a calm theme\" 'theme)"
                 "        (list \"gamma\" 'eemacs-accept-gamma \"0.3\" \"Alpha and omega\" \"melpa\" \"gamma alpha and omega\" nil)))) '((name . accept)))"
                 " (advice-add 'eemacs-ext--stale-p :override #'ignore '((name . accept)))"
                 " (setq eemacs-ext--catalogue nil eemacs-ext--query \"\" eemacs-ext--filter 0))");
    r.keys("C-S-x");
    r.h.settle();
    (void)r.lisp("(when (null eemacs-ext--catalogue) (eemacs-ext--load))");   // its timer, if the harness didn't run it yet
    r.h.settle();
    r.expect(r.is("(and (equal (buffer-name) \"Extensions\") eemacs-ext--here (= (length eemacs-ext--rows) 3))"),
             "Ctrl+Shift+X opens Extensions with the catalogue", r.lisp("(list (buffer-name) (length eemacs-ext--rows) eemacs-ext--note)"));
    r.type("alpha");
    r.h.settle();
    r.expect(r.lisp("(list eemacs-ext--query (mapcar #'car eemacs-ext--rows))") == "(\"alpha\" (\"alpha-mode\" \"gamma\"))",
             "typing searches names and descriptions, names first", r.lisp("(list eemacs-ext--query (mapcar #'car eemacs-ext--rows))"));
    r.expect(r.is("(string-match-p \"> alpha-mode  1.0   \\\\[Install\\\\]\" (buffer-string))"), "the page reads as text too",
             r.lisp("(buffer-string)"));
    r.keys("<down>");
    r.expect(r.is("(= eemacs-ext--selected 1)"), "the arrows move through the list", r.lisp("eemacs-ext--selected"));
    r.keys("<backspace>");
    r.expect(r.is("(and (equal eemacs-ext--query \"alph\") (= eemacs-ext--selected 0))"), "Backspace edits the search", r.lisp("eemacs-ext--query"));
    r.keys("<escape>");
    r.keys("<tab>");
    r.keys("<tab>");
    r.expect(r.lisp("(list eemacs-ext--query eemacs-ext--filter (mapcar #'car eemacs-ext--rows))") == "(\"\" 2 (\"beta-theme\"))",
             "Escape empties the search, Tab moves to Themes", r.lisp("(list eemacs-ext--query eemacs-ext--filter (mapcar #'car eemacs-ext--rows))"));
    (void)r.lisp("(eemacs-ext-act 0)");
    r.expect(r.is("(and (null eemacs-ext--busy) (string-match-p \"can't download\" eemacs-ext--note))"),
             "without a way to download, Install says so", r.lisp("eemacs-ext--note"));
    r.expect(r.is("(and (not (eq (key-binding (kbd \"C-S-p\")) 'eemacs-ext-type)) (eq (key-binding (kbd \"C-w\")) (with-temp-buffer (key-binding (kbd \"C-w\")))))"),
             "the editor's own shortcuts still work on the page", r.lisp("(list (key-binding (kbd \"C-S-p\")) (key-binding (kbd \"C-w\")))"));
    (void)r.lisp("(progn (advice-remove 'eemacs-ext--build 'accept) (advice-remove 'eemacs-ext--stale-p 'accept)"
                 " (setq eemacs-ext--catalogue nil eemacs-ext--rows nil eemacs-ext--view nil eemacs-ext--filter 0 eemacs-ext--note \"\")"
                 " (when (get-buffer \"Extensions\") (kill-buffer \"Extensions\")))");
    r.h.settle();
    r.sound("extensions");
    if (!r.h.own_commands()) {
        // Settings in a terminal: Lisp's page (eemacs-settings.el) of the frontend's table. Nothing is written to disk here.
        r.title("settings in a terminal: a page of switches and choices under the arrow keys");
        r.reset();
        (void)r.lisp("(progn (defvar eemacs-accept--keep nil) (setq eemacs-accept--keep (list custom-file eemacs--tui-settings) custom-file nil"
                     " eemacs-settings--chosen nil eemacs-settings--tab nil"
                     " eemacs--tui-settings '((\"Editor\" \"LINES\" \"Line numbers\" \"How lines are counted.\" display-line-numbers-type"
                     "   (\"Relative\" \"Absolute\" \"Off\") ('relative t nil) 1 nil)"
                     "  (\"Editor\" \"TYPING\" \"Close brackets and quotes\" \"Typing ( adds the ).\" eemacs-auto-pairs nil (nil t) 1 t)"
                     "  (\"Window\" \"BARS\" \"Made up\" \"Not a thing Lisp knows.\" eemacs-accept-no-such-thing nil (nil t) 1 nil)"
                     "  (\"Window\" \"BARS\" \"Menu bar\" \"File, Edit, View.\" menu-bar-mode nil (nil t) 1 nil)))"
                     " (when (get-buffer \"Settings\") (kill-buffer \"Settings\")) (eemacs-show-page \"Settings\"))");
        r.h.settle();
        r.expect(r.is("(and eemacs-settings--here (string-match-p \"Line numbers +Relative +Absolute +Off\" (buffer-string))"
                      " (string-match-p \"Close brackets and quotes +. On\" (buffer-string)))"),
                 "Settings is a page of the settings, each with its choices", r.lisp("(buffer-string)"));
        r.expect(r.is("(not (assq 'eemacs-accept-no-such-thing (mapcar (lambda (r) (list (nth 4 r))) eemacs--tui-settings)))"),
                 "a setting Lisp can't act on has no row", r.lisp("(mapcar (lambda (r) (nth 4 r)) eemacs--tui-settings)"));
        r.keys("<right>");
        r.expect(r.is("(and (eql (cdr (assq 'display-line-numbers-type eemacs-settings--chosen)) 2)"
                      " (string-match-p \"display-line-numbers-type=2\" (cdr eemacs--frontend-request)))"),
                 "Right moves a choice on, and the frame is told what to draw",
                 r.lisp("(list eemacs-settings--chosen eemacs--frontend-request)"));
        r.keys("<down>");
        r.keys("<return>");
        r.expect(r.is("(and (not eemacs-auto-pairs) (not electric-pair-mode) (string-match-p \"Close brackets and quotes +. Off\" (buffer-string)))"),
                 "Down goes to the next setting; Enter flips a switch, at once", r.lisp("(list eemacs-auto-pairs electric-pair-mode)"));
        r.keys("<return>");
        r.expect(r.is("(and eemacs-auto-pairs electric-pair-mode)"), "and flips it back", r.lisp("(list eemacs-auto-pairs electric-pair-mode)"));
        r.keys("<tab>");
        r.expect(r.is("(and (equal eemacs-settings--tab \"Window\") (string-match-p \"Menu bar\" (buffer-string))"
                      " (not (string-match-p \"Line numbers\" (buffer-string))))"),
                 "Tab shows the next tab's settings", r.lisp("(list eemacs-settings--tab (buffer-string))"));
        (void)r.lisp("(progn (setq eemacs-settings--chosen nil) (eemacs-settings--publish)"
                     " (setq custom-file (car eemacs-accept--keep) eemacs--tui-settings (cadr eemacs-accept--keep) eemacs-settings--tab nil)"
                     " (put 'display-line-numbers-type 'saved-value nil)"
                     " (when (get-buffer \"Settings\") (kill-buffer \"Settings\")))");
        r.h.settle();
        r.sound("terminal settings");
    }
    // what Settings offers reaches Lisp: every one of Lisp's own is a variable that exists, with values it takes
    {
        (void)r.lisp("(setq eemacs-extensions-offline t)");   // (a switch that fetches what it needs, Vim keys, stays off the network)
        std::string missing;
        for (const auto& d : core::settings())
            if (d.lisp) {
                if (!r.is("(boundp '" + std::string(d.symbol) + ")")) missing += std::string(d.symbol) + " ";
                for (const auto v : d.values) (void)r.lisp("(eemacs--setting '" + std::string(d.symbol) + " " + std::string(v) + ")");
                (void)r.lisp("(eemacs--setting '" + std::string(d.symbol) + " " + std::string(d.values[static_cast<std::size_t>(d.fallback)]) + ")");
            }
        r.expect(missing.empty(), "every setting names a variable Lisp has", missing);
        r.sound("settings reach Lisp");
    }
    // keys a newcomer hits by accident must not be Emacs's "repeat the next key N times"
    r.reset();
    (void)r.lisp("(progn (erase-buffer) (set-buffer-modified-p nil))");
    r.keys("C-u");
    r.type("a");
    r.keys("C-5");
    r.type("b");
    r.expect(r.text() == "\"ab\"", "Ctrl+U and Ctrl+5 don't multiply what is typed next", r.text());
    r.keys("(");
    r.type("x");
    r.keys(")");
    r.expect(r.text() == "\"ab(x)\"", "a bracket closes itself, and typing the closing one goes over it", r.text());
    r.sound("no repeat counts");
    // Emacs's Alt and Ctrl+Alt chords: a slip of the hand must not delete, transpose or reflow anything
    r.reset();
    (void)r.lisp("(progn (erase-buffer) (insert \"one two three\\nfour five six\\n\") (goto-char 5) (set-buffer-modified-p nil))");
    for (const char* k : {"M-d", "M-u", "M-l", "M-q", "M-k", "M-z", "M-^", "M-\\", "C-M-k", "C-M-u", "M-;", "M-SPC", "M-j", "M-y"})
        r.keys(k);
    r.expect(r.text() == "\"one two three\\nfour five six\\n\"" || r.text() == "\"one two three\nfour five six\n\"",
             "Alt+D, Alt+U, Alt+Q, Alt+K and their kin change nothing", r.text());
    r.expect(r.is("(and (= (point) 5) (not (buffer-modified-p)) (string-match-p \"a shortcut\" (or (current-message) \"\")))"),
             "and say they are no shortcut", r.lisp("(list (point) (current-message))"));
    r.expect(r.is("(eq (key-binding (kbd \"M-x\")) 'execute-extended-command)"), "Alt+X still lists every command");
    (void)r.lisp("(goto-char 16)");
    r.keys("C-<down>");
    r.expect(r.is("(= (point) 16)"), "Ctrl+Down scrolls a line; the cursor stays (Emacs jumped a paragraph)", r.lisp("(point)"));
    r.keys("C-M-<backspace>");
    r.expect(r.is("(equal (buffer-string) \"one two three\\nour five six\\n\")"),
             "Ctrl+Alt+Backspace deletes back within the word, not an expression", r.text());
    r.sound("no Emacs chords");
    // panes: split four ways, walk between them, trade places -- Zed's keys
    r.reset();
    r.keys("C-k <down>");
    r.expect(r.is("(and (= (length (eemacs--panes)) 2) (window-in-direction 'above))"), "Ctrl+K Down splits down and goes there",
             r.lisp("(length (eemacs--panes))"));
    r.keys("C-k <left>");
    r.expect(r.is("(and (= (length (eemacs--panes)) 3) (window-in-direction 'right) (not (window-in-direction 'left)))"),
             "Ctrl+K Left puts the new pane on the left", r.lisp("(length (eemacs--panes))"));
    r.keys("C-k C-<right>");
    r.expect(r.is("(and (window-in-direction 'left) (not (window-in-direction 'right)))"), "Ctrl+K Ctrl+Right goes to the pane on the right");
    r.keys("C-k C-<right>");
    r.expect(r.is("(string-match-p \"No pane that way\" (or (current-message) \"\"))"), "and says so when there is none", r.lisp("(current-message)"));
    (void)r.lisp("(progn (find-file " + Run::str(r.path("b.txt")) + ") (goto-char (point-max)))");
    r.keys("C-k S-<left>");
    r.expect(r.is("(and (equal (buffer-name) \"b.txt\") (window-in-direction 'right) (not (window-in-direction 'left))"
                  " (not (equal (buffer-name (window-buffer (window-in-direction 'right))) \"b.txt\")))"),
             "Ctrl+K Shift+Left moves this pane's file to the left; the other comes here",
             r.lisp("(list (buffer-name) (mapcar (lambda (w) (buffer-name (window-buffer w))) (eemacs--panes)))"));
    r.keys("S-<escape>");
    r.expect(r.is("(= (length (eemacs--panes)) 1)"), "Shift+Escape zooms the pane");
    r.keys("S-<escape>");
    r.expect(r.is("(= (length (eemacs--panes)) 3)"), "and again brings the others back", r.lisp("(length (eemacs--panes))"));
    (void)r.lisp("(eemacs-pane-menu (eemacs--window-id (selected-window)))");
    r.h.settle();
    {
        const auto sn = r.e.snapshot();
        std::string labels;
        if (sn->lisp_menu) for (const auto& it : *sn->lisp_menu) labels += it.label + "|";
        r.expect(labels.starts_with("Split Right|Split Down|Split Left|Split Up|") && labels.find("Close Pane") != std::string::npos,
                 "the split button's menu offers all four sides and the pane's own commands", labels);
    }
    (void)r.lisp("(eemacs-menu-close)");
    r.sound("panes");
    r.title("the plain menus");
    const std::string lost = r.lisp("(let (bad) (dolist (m eemacs--plain-menus bad) (dolist (i (cdr m)) (when (and i (not (commandp (cdr i)))) (push (cdr i) bad)))))");
    r.expect(lost == "nil", "every item of a beginner's menus runs a command", lost);
    r.title("breakpoints and the debugger");
    r.reset();
    const std::string id = std::to_string(r.window());
    const auto marks = [&] {
        std::string out;
        for (const auto& [line, kind] : r.e.snapshot()->selected_window()->debug) out += std::to_string(line) + ":" + std::to_string(kind) + " ";
        return out;
    };
    r.e.link().post("(eemacs-debug-click " + id + " 1)");
    r.h.settle();
    r.expect(marks() == "1:1 ", "a click beside a line's number puts a breakpoint there", marks());
    (void)r.lisp("(progn (goto-char 1) (insert \"new\\n\"))");
    r.h.settle();
    r.expect(marks() == "2:1 ", "it moves with its line", marks());
    (void)r.lisp("(progn (goto-char 1) (delete-line))");
    // messages come in any pieces
    (void)r.lisp("(progn (require 'json) (defun test--dap (&rest m) (let* ((j (encode-coding-string (json-serialize m) 'utf-8))"
                 " (all (format \"Content-Length: %d\\r\\n\\r\\n%s\" (length j) j)) (k (/ (length all) 3)))"
                 " (dolist (part (list (substring all 0 k) (substring all k (* 2 k)) (substring all (* 2 k)))) (eemacs-debug--filter eemacs-debug--proc part))))"
                 " (setq eemacs-debug--status 'running eemacs-debug--proc (make-process :name \"dap\" :command '(\"cat\") :noquery t :filter #'ignore))"
                 " (test--dap :type \"event\" :event \"stopped\" :body '(:reason \"breakpoint\" :threadId 1))"
                 " (test--dap :type \"response\" :request_seq (caar eemacs-debug--waiting) :success t :body (list :stackFrames (vector (list :id 7 :name \"f\" :line 2"
                 " :source (list :path buffer-file-name)))))"
                 " (test--dap :type \"response\" :request_seq (caar eemacs-debug--waiting) :success t :body '(:scopes [(:name \"Locals\" :variablesReference 3)]))"
                 " (test--dap :type \"response\" :request_seq (caar eemacs-debug--waiting) :success t"
                 " :body '(:variables [(:name \"n\" :value \"42\" :variablesReference 0) (:name \"v\" :value \"{...}\" :variablesReference 9)])))");
    r.h.settle();
    r.expect(marks() == "1:3 " && r.e.snapshot()->debugging, "stopped there, the line says so", marks());
    r.expect(r.is("(equal (mapcar (lambda (r) (nth 2 r)) (eemacs-debug--rows)) '(\"Variables\" \"n\" \"v\" \"Call stack\" \"f\" \"Breakpoints\" \"a.txt:2\"))"),
             "the panel lists variables, the stack and breakpoints", r.lisp("(mapcar (lambda (r) (nth 2 r)) (eemacs-debug--rows))"));
    (void)r.lisp("(progn (delete-process eemacs-debug--proc) (eemacs-debug--over) (eemacs-debug-clear))");
    r.h.settle();
    r.expect(marks().empty() && !r.e.snapshot()->debugging, "and nothing is left when it ends", marks());
    r.sound("debugger");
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

inline void scenario_markdown(Run& r) {
    r.title("Markdown: lists, tables, marks, links, completion, problems, folds");
    const bool z = r.beginner;
    // d.md holding TEXT, the cursor where its ^ is
    const auto open = [&](std::string text) {
        r.reset();
        const auto at = text.find('^');
        text.erase(at, 1);
        std::ofstream(r.dir / "d.md") << text;
        (void)r.lisp("(progn (find-file " + Run::str(r.path("d.md")) + ") (goto-char " + std::to_string(at + 1) + ") (deactivate-mark))");
        r.h.settle();
    };
    // the text with the cursor as ^ and lines ended by /
    const auto see = [&] {
        auto s = r.lisp("(with-current-buffer (window-buffer (selected-window)) (string-replace \"\\n\" \"/\""
                        " (concat (buffer-substring-no-properties 1 (point)) \"^\" (buffer-substring-no-properties (point) (point-max)))))");
        return s.size() >= 2 ? s.substr(1, s.size() - 2) : s;
    };
    const auto check = [&](const char* what, const std::string& text, std::string_view keys, const std::string& want) {
        open(text);
        r.keys(keys);
        const auto got = see();
        r.expect(got == want, what, got);
    };
    const char* undo = z ? "C-z" : "C-/";

    check("Enter goes on with a list", "- a^\n", "<return>", "- a/- ^/");
    r.keys("<return>");
    r.expect(see() == "- a/^/", "and an empty item ends it", see());
    check("Enter counts on, and the rest of the list with it", "1. a^\n2. b\n", "<return>", "1. a/2. ^/3. b/");
    r.keys(undo);
    r.expect(r.text().find("3.") == std::string::npos, "in one step of Undo", see());
    check("a new task isn't done", "- [x] a^\n", "<return>", "- [x] a/- [ ] ^/");
    check("a quote goes on", "> a^\n", "<return>", "> a/> ^/");
    check("a list in a quote goes on", "> - a^\n", "<return>", "> - a/> - ^/");
    check("in code Enter is Enter", "```\n- a^\n```\n", "<return>", "```/- a/^/```/");
    check("Tab puts an item under the one above, with its own", "1. a\n2. b^\n   - k\n3. c\n", "<tab>", "1. a/   1. b^/      - k/2. c/");
    r.keys("S-<tab>");
    r.expect(see() == "1. a/2. b^/   - k/3. c/", "and Shift+Tab takes it out again", see());
    r.sound("Markdown lists");

    check("Tab lines a table up and goes to the next cell", "|a^|b|\n|-|:-:|\n|\xE6\x97\xA5\xE6\x9C\xAC|x\\|y|\n", "<tab>",
          "| a    |  ^b   |/| ---- | :--: |/| \xE6\x97\xA5\xE6\x9C\xAC | x\\\\|y |/");
    check("Tab in the last cell adds a row", "| a   | b   |\n| --- | --- |\n| 1   | 2^   |\n", "<tab>",
          "| a   | b   |/| --- | --- |/| 1   | 2   |/| ^    |     |/");
    check("Enter in a table adds a row", "| a   | b   |\n| --- | --- |\n| 1^   | 2   |\n", "<return>",
          "| a   | b   |/| --- | --- |/| 1   | 2   |/| ^    |     |/");
    r.sound("Markdown tables");

    if (z) {
        check("a numbered list counts again when a line moves", "1. a\n2. b^\n3. c\n", "M-<up>", "1. b^/2. a/3. c/");
        check("and when one is deleted", "1. a\n2. b^\n3. c\n", "C-S-k", "1. a/2. c^/");
        check("Ctrl+B makes the selection bold", "^one two\n", "C-S-<right> C-b", "**one^** two/");
        r.keys("C-b");
        r.expect(see() == "one^ two/", "and plain again", see());
        check("a * goes around the selection", "^one two\n", "C-S-<right> *", "*one^* two/");
        check("Ctrl+K I is italic", "one tw^o\n", "C-k i", "one *tw^o*/");
        check("Ctrl+K = makes a heading", "a^\n", "C-k =", "# a^/");
        check("Ctrl+K - takes it back", "# a^\n", "C-k -", "a^/");
        check("Ctrl+K X ticks a task", "- [ ] a^\n", "C-k x", "- [x] a^/");

        open("^one two\n");
        (void)r.lisp("(kill-new \"https://x.y/z\")");
        r.keys("C-S-<right> C-v");
        r.expect(see() == "[one](https://x.y/z)^ two/", "an address pasted over words makes them a link", see());

        open("[a](#two)^\n\n# One\n\n## Two\n");
        r.keys("<f12>");
        r.expect(see().find("/^## Two") != std::string::npos, "Go to Definition on a link goes to its heading", see());
        open("[b](b.txt)^\n");
        r.keys("<f12>");
        r.expect(r.buffer().find("b.txt") != std::string::npos, "and to its file", r.buffer());
        r.sound("Markdown marks and links");

        open("# Some heading\n\n^\n");
        r.type("[x](#");
        r.expect(r.is("(bound-and-true-p eemacs-popup-mode)"), "the headings are offered after (#");
        r.keys("<return>");
        r.expect(see().find("[x](#some-heading^") != std::string::npos, "and Enter takes one", see());
        open("^\n");
        r.type(":rock");
        r.expect(r.is("(bound-and-true-p eemacs-popup-mode)"), "emoji are offered by name");
        r.sound("Markdown completion");

        open("<!-- toc -->\n<!-- /toc -->\n\n# One\n\n## Tw^\n");
        r.type("o");
        r.keys("C-s");
        r.expect(see().find("- [One](#one)/  - [Two](#two)/") != std::string::npos, "saving brings the table of contents up to date", see());

        open("^# One\ntext\n\n## Two\nmore\n\n# Three\n");
        (void)r.lisp("(eemacs-fold)");
        r.expect(r.lisp("(let ((o (seq-find (lambda (o) (overlay-get o 'eemacs-fold)) (overlays-in 1 (point-max))))) (and o (line-number-at-pos (overlay-end o))))") == "5",
                 "a heading folds all that is under it");
    }
    open("[a](nowhere.md) [b](#no) [c](b.txt)\n\n```\n# no heading\n^```\n");
    r.expect(r.lisp("(length (eemacs--md-problems))") == "2", "links that go nowhere are problems, the others aren't", r.lisp("(eemacs--md-problems)"));
    r.expect(r.lisp("(eemacs--md-headings)") == "nil", "a comment in code is no heading");
    r.expect(r.is("(bound-and-true-p flymake-mode)"), "and the editor shows them");
    r.sound("Markdown problems and folds");
}

inline void scenario_edit(Run& r) {
    r.title("editing by keyboard: type, undo, redo, copy, paste, indent, find, save");
    r.reset();
    const bool z = r.beginner;
    r.type("Hi ");
    r.expect(r.text().starts_with("\"Hi alpha"), "typing types", r.text());
    r.keys(z ? "C-z" : "C-/");
    if (z) {   // a word at a time: the space first
        r.expect(r.text().starts_with("\"Hialpha"), "undo takes back a word's worth", r.text());
        r.keys("C-z");
    }
    r.expect(r.text().starts_with("\"alpha"), "undo", r.text());
    r.keys(z ? "C-S-z" : "C-?");
    if (z) r.keys("C-S-z");
    r.expect(r.text().starts_with("\"Hi alpha"), "redo", r.text());
    if (z) r.expect(r.lisp("(point)") == "4", "and the cursor is after what it brought back", r.lisp("(point)"));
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
        r.reset();
        (void)r.lisp("(progn (goto-char (point-max)) (dotimes (_ 300) (insert \"filler\\n\")) (insert \"faraway\") (goto-char 1))");
        r.keys("C-f");
        r.type("faraway");
        r.expect(r.e.snapshot()->windows.size() == 1, "finding what is off screen scrolls there, in the one pane",
                 std::to_string(r.e.snapshot()->windows.size()) + " panes");
        r.keys("<escape>");
        r.sound("find off screen");
        r.reset();
        (void)r.lisp("(progn (goto-char (point-max)) (dotimes (_ 400) (insert \"filler\\n\")) (goto-char 1))");
        r.keys("C-g");
        r.type("300");
        r.keys("RET");
        r.expect(r.is("(<= 220 (line-number-at-pos (window-start)) 300)"), "after a jump Lisp's window is where the screen is",
                 r.lisp("(line-number-at-pos (window-start))"));
        r.sound("jump");
        r.reset();
        (void)r.lisp("(goto-char (point-max))");   // the whole file, wherever the cursor is
        r.keys("C-h");
        r.type("line");
        r.keys("<tab>");
        r.type("row");
        {
            const auto s = r.e.snapshot();
            r.expect(s->find && s->find->replace && *s->find->replace == "row" && s->find->replace_active && s->find->query == "line",
                     "Ctrl+H: the find bar, with what replaces a match typed after Tab",
                     s->find ? s->find->query + " -> " + s->find->replace.value_or("(none)") : "no find bar");
        }
        r.keys("<return>");
        r.expect(r.text().find("second row") != std::string::npos && r.text().find("third line") != std::string::npos,
                 "Enter replaces the match the search is at", r.text());
        r.keys("C-M-<return>");
        r.expect(r.text().find("third row") != std::string::npos && r.text().find("line") == std::string::npos,
                 "Ctrl+Alt+Enter replaces the rest", r.text());
        r.keys("<escape>");
        r.expect(!r.e.snapshot()->find, "Escape closes the bar");
        r.keys("C-z");
        r.expect(r.text().find("third line") != std::string::npos && r.text().find("second row") != std::string::npos,
                 "one undo puts back what Replace All replaced", r.text());
        r.sound("replace");
        r.reset();
        r.type("x = f(a) ");
        r.expect(r.e.snapshot()->echo.empty(), "typing brackets says nothing", r.e.snapshot()->echo);
        r.sound("type brackets");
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

    if (r.beginner) r.e.link().post(core::mouse::workspace_new()), r.h.settle();   // Ctrl+T is Zed's: symbols
    else r.keys("C-x t 2");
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

/// The status bar and the palette do what they say, for someone new.
inline void scenario_newcomer(Run& r) {
    if (!r.beginner) return;
    r.title("a newcomer: the language in the status bar, panes, changes, a theme");
    const auto palette = [&](std::string_view name) {
        r.keys("M-x");
        r.type(name);
        r.keys("RET");
    };
    if (r.h.own_commands()) {   // the window frontend's status bar and pickers
        r.reset();
        r.click("ModeLineSeg", {r.window(), 6});
        r.expect(r.prompting(), "a click on the language asks which one");
        r.type("python");
        r.keys("RET");
        r.expect(r.is("(derived-mode-p 'python-base-mode 'python-mode)"), "and sets it", r.lisp("major-mode"));
        r.sound("choose a language");
        r.reset();
        const auto before = r.h.picture();
        palette("choose theme");
        r.h.settle();
        const auto w = r.h.words();
        r.expect(std::ranges::find(w, "Tokyo Night") != w.end(), "Choose Theme from the palette lists the themes");
        r.type("tokyo");
        r.keys("RET");
        r.h.settle();
        r.expect(r.h.picture() != before, "and picking one repaints the window");
        r.sound("choose a theme");
    }
    r.reset();
    (void)r.lisp("(progn (split-window-right 20) (select-window (frame-first-window)))");
    palette("even out panes");
    r.expect(r.is("(let ((ws (mapcar #'window-total-width (window-list)))) (<= (- (apply #'max ws) (apply #'min ws)) 1))"),
             "Even Out Panes makes them the same size", r.lisp("(mapcar #'window-total-width (window-list))"));
    r.sound("even out panes");
    r.reset();
    if (r.is("(zerop (call-process \"git\" nil nil nil \"add\" \"a.txt\"))") &&
        r.is("(zerop (call-process \"git\" nil nil nil \"-c\" \"user.email=t@t\" \"-c\" \"user.name=t\" \"commit\" \"-qm\" \"a\" \"a.txt\"))")) {
        (void)r.lisp("(progn (goto-char (point-max)) (insert \"new\\n\") (goto-char (point-min)))");
        palette("next change");
        r.expect(r.lisp("(line-number-at-pos)") == "4", "Next Change goes to the changed line", r.lisp("(line-number-at-pos)"));
        r.sound("next change");
    }
}

inline void scenario_idle(Run& r) {
    r.title("left alone, the editor does nothing: no frame drawn, no snapshot published");
    r.reset();
    (void)r.h.restless();   // what the reset set off (a pane's new width) is over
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
                                         "Palette", "Popup", "FrameRoot", "Cursor",
                                         "SidebarGround"};   // (it has a right-click menu)
    if (s.kind == "ModeLineSeg" && s.args[1] == 0) return true;   // the pane's number: selects a pane already selected
    return k.contains(s.kind);
}

/// Of a long list, the first few rows stand for the rest; menus are clicked whole.
inline bool sampled_out(const Spot& s) {
    static const std::set<std::string> rows{"SidebarRow", "Candidate", "PopupItem", "PageRecent"};
    return rows.contains(s.kind) && !s.args.empty() && s.args.back() > 2;
}

inline void crawl(Run& r) {
    // quitting is one of the things to click: note it, don't do it. (And in Emacs
    // mode nothing clicked dials out: Emacs's own Tools > Read Net News looks up a
    // host called "news", five seconds of nothing on a machine whose resolver is
    // slow. Beginner's Mail and News asks before it connects to anything.)
    (void)r.lisp("(progn (defvar eemacs-accept-quit nil) (defvar gnus-select-method)"
                 " (unless (bound-and-true-p eemacs-beginner) (setq gnus-select-method '(nnnil \"\")))"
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
        {"extensions", [&] { (void)r.lisp("(eemacs-extensions)"); }},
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
        r.emacs_docs = std::string_view(scr.name) == "help";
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
            // a menu closes on any click: what counts is the frame differing from one where it was
            // never opened (the pointer resting on the same spot), or Lisp having been asked to quit
            std::optional<std::uint64_t> untouched;
            if (menu && r.beginner) {
                const Spot at = *s;
                r.reset();
                r.h.point(at);
                r.h.settle();
                untouched = r.h.picture();
                arrive();
                s.reset();
                for (const auto& now : r.h.spots()) if (r.placed(now).same(want)) { s = now; break; }
                if (!r.expect(s.has_value(), step + ": it is there a second time")) continue;
            }
            r.h.point(*s);
            r.h.settle();
            std::string label;   // of an item in a menu Lisp built: says which one did nothing
            bool emacs_own = false;   // Emacs Mode, a menu Emacs built: an empty submenu or the current buffer does nothing there too
            if (const auto sn = r.e.snapshot(); sn->lisp_menu && s->kind == "MenuItem" && s->args.size() > 1 &&
                                                 s->args[1] >= 0 && static_cast<std::size_t>(s->args[1]) < sn->lisp_menu->size()) {
                label = (*sn->lisp_menu)[static_cast<std::size_t>(s->args[1])].label;
                emacs_own = !r.beginner;
            }
            const auto before = r.h.picture();
            const auto seq = r.e.snapshot()->seq;
            r.h.click(*s, Button::left, 1);
            r.h.settle();
            const bool acted = untouched ? r.h.picture() != *untouched || r.is("(prog1 eemacs-accept-quit (setq eemacs-accept-quit nil))")
                                         : r.e.snapshot()->seq != seq || r.h.picture() != before;
            if (s->kind == "PageSetting" || s->kind == "PageTab") {   // the option already chosen has nothing to do
                auto& c = choices[s->kind == "PageTab" ? -1 : s->args[1]];
                ++c.first;
                c.second += !acted;
            } else if (!passive(*s)) r.expect(acted || emacs_own, step + " does something", label);
            r.sound(step);
        }
        for (const auto& [row, c] : choices)
            r.expect(c.second <= 1 && c.second < c.first, std::string(scr.name) + ": every option of " +
                     (row < 0 ? "the tab strip" : "setting " + std::to_string(row)) + " but the current one does something",
                     std::to_string(c.second) + " of " + std::to_string(c.first) + " do nothing");
    }
    (void)r.lisp("(advice-remove 'kill-emacs 'accept)");
}

/// A newcomer finds a command by its plain name and runs it.
inline void palette_commands(Run& r) {
    if (!r.beginner) return;
    r.title("commands: each one the palette names, typed and run");
    (void)r.lisp("(advice-add 'kill-emacs :override #'ignore '((name . accept)))");
    for (const auto& c : core::commands()) {
        if (c.title.empty() || c.id == core::Command::toggle_profile) continue;   // Emacs Mode: the way out of plain words
        if (core::beginner_name(c.id).starts_with("eemacs-ui-") && !r.h.own_commands()) continue;
        std::string title(c.title);
        if (const auto dots = title.find("\u2026"); dots != title.npos) title.resize(dots);
        r.reset();
        r.keys("M-x");
        r.type(title);
        r.sound("palette: " + title);
        const auto snap = r.e.snapshot();
        const bool found = snap->minibuffer && !snap->minibuffer->rows.empty();
        r.expect(found, "the palette finds " + title);
        if (!found) continue;
        auto n = core::naming(core::Profile::beginner, false, false);
        n.zed_keys = true;
        if (const auto label = core::keys_for(n, c.id); !label.empty() && !c.cua.empty() && c.cua != "i")
            r.expect(core::palette_rows(*snap->minibuffer, n).front().keys == label,
                     title + " shows its shortcut, " + label, snap->minibuffer->rows.front().keys);
        r.expect(snap->minibuffer->rows.front().text == core::beginner_name(c.id), title + " is what typing it selects",
                 snap->minibuffer->rows.front().text + ", not " + std::string(core::beginner_name(c.id)));
        r.keys("RET");
        r.sound("run " + title);
    }
    r.reset();
    (void)r.lisp("(advice-remove 'kill-emacs 'accept)");
}

/// A committed git repository at OUT with a project in it: what is on screen is
/// the test's own, not the checkout the build directory happens to be in.
inline void sample_project(const std::filesystem::path& out) {
    std::filesystem::create_directories(out / "project");
    std::ofstream(out / "project" / "readme.txt") << "hello\n";
    const auto sh = "cd '" + out.string() + "' && git init -q && git add project && "
                    "git -c user.email=t@t -c user.name=t commit -qm init >/dev/null 2>&1";
    if (std::system(sh.c_str()) != 0) std::printf("no git: the sample project isn't in version control\n");
}

/// PART: "contract", "scenarios", "crawl" or "all". Returns the exit status.
inline int run(Engine& e, Host& h, bool beginner, const std::filesystem::path& out, std::string_view part,
               const std::filesystem::path& lisp_dir) {
    Run r{e, h, beginner, out / "files", out};
    std::filesystem::remove_all(r.dir);
    std::filesystem::create_directories(r.dir);
    (void)r.lisp("(setq auto-save-default nil make-backup-files nil create-lockfiles nil)");
    // the Extensions page is opened and clicked all over: nothing here may reach the network
    (void)r.lisp("(setq eemacs-extensions-offline t)");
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
        scenario_zed(r);
    scenario_debug(r);
        scenario_text(r);
        scenario_edit(r);
        scenario_markdown(r);
        scenario_panes(r);
        scenario_newcomer(r);
        scenario_idle(r);
    }
    if (part == "markdown") scenario_markdown(r);   // (by itself: it is among the scenarios too)
    if (part == "crawl" || part == "all") crawl(r);
    if (part == "commands" || part == "all") palette_commands(r);
    std::printf("%s: %d checks, %d failed, %.1f s\n", r.failures ? "NOT ACCEPTED" : "accepted", r.checks, r.failures,
                std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    return r.failures ? 1 : 0;
}

/// The status a run exits with when there is no Emacs Lisp to test: CTest
/// reports it as skipped, never as passed.
inline constexpr int kSkipped = 77;

} // namespace eemacs::elisp::acceptance
