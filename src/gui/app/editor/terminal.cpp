// eemacs::app — the terminal panel's glue (terminal.hpp).

#include "editor/terminal.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <string>

#include <eemacs/core/remote.hpp>
#include <eemacs/core/mouse.hpp>
#include <eemacs/core/palette.hpp>

#include "editor/backend.hpp"
#include "editor/commands.hpp"
#include "editor/fonts.hpp"
#include "editor/shell.hpp"
#include "editor/players.hpp"
#include "editor/previews.hpp"
#include "editor/viewers.hpp"
#include "editor/web.hpp"
#include "editor/web_tab.hpp"

namespace eemacs::app {

namespace {

/// The terminal each window showed when it was last drawn: view() can only
/// say "window 7 holds 132 x 30 cells", the shell is known by its name.
std::map<std::uint16_t, std::string> g_shown;

[[nodiscard]] std::uint32_t hex(Rgb c) noexcept {
    const auto ch = [](float v) { return static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    return ch(c.c0) << 16 | ch(c.c1) << 8 | ch(c.c2);
}
[[nodiscard]] Rgb mix(Rgb a, Rgb b, float t) noexcept { return mayag::mix(a, b, t); }

/// What programs draw in, from the window's theme: its own reds and greens
/// (readable on its ground), black and white from its surfaces.
[[nodiscard]] shell::Scheme scheme_of(const EmacsTheme& t) {
    shell::Scheme s;
    s.fg = hex(t.fg_default);
    s.bg = hex(t.bg_window);
    s.cursor = hex(t.cursor);
    s.selection = hex(mix(t.bg_window, t.fg_accent, 0.32f));
    // black is the dark end and white the light one on any theme (a program's
    // black-on-cyan bar reads either way); between them, the theme's own hues
    const bool dark = mayag::contrast_ratio(t.bg_window, mayag::colors::white) > mayag::contrast_ratio(t.bg_window, mayag::colors::black);
    const Rgb darkest = dark ? mix(t.bg_window, mayag::colors::black, 0.35f) : t.fg_default;
    const Rgb lightest = dark ? t.fg_default : mix(t.bg_window, mayag::colors::white, 0.5f);
    const Rgb normal[8] = {darkest, t.fg_error, t.fg_success, t.fg_warning, t.hues[0], t.hues[7], t.hues[1], mix(lightest, darkest, 0.16f)};
    for (std::size_t i = 0; i < 8; ++i) {
        s.ansi[i] = hex(normal[i]);
        // the bright ones: a step toward the text colour (lighter on a dark theme, darker on a light one)
        s.ansi[i + 8] = hex(i == 0 ? mix(t.bg_window, t.fg_default, 0.45f) : i == 7 ? lightest : mix(normal[i], t.fg_default, 0.28f));
    }
    return s;
}

void fitted(WindowId id, int cols, int rows) {
    const auto it = g_shown.find(std::to_underlying(id));
    if (it != g_shown.end()) shell::want_size(it->second, cols, rows);
}

struct Cell { int row = 0, col = 0; };
[[nodiscard]] Cell cell_at(const Model& m, WindowId id, mayag::Vec2 local) {
    const auto it = m.term_cells.find(std::to_underlying(id));
    if (it == m.term_cells.end()) return {};
    const auto& c = it->second;
    return {static_cast<int>(std::floor((local.y - c.y) / c.cell_h)), static_cast<int>(std::floor((local.x - c.x) / c.cell_w))};
}

[[nodiscard]] shell::Mods mods_of(mayag::Mods md) noexcept { return {md.shift, md.ctrl, md.alt}; }

void to_lisp(const std::string& form) {
    if (g_engine) g_engine->post(form);
}

/// Copy: Lisp's kill ring has it, and so the OS clipboard (as any copy).
void copy_out(std::string_view name) {
    std::string text = shell::selection(name);
    // (Select All takes the rows under the prompt too: they aren't text)
    if (const auto last = text.find_last_not_of(" \t\r\n"); last != std::string::npos &&
        std::count(text.begin() + static_cast<std::ptrdiff_t>(last), text.end(), '\n') > 1)
        text.erase(last + 1);
    if (text.empty()) return;
    to_lisp("(kill-new " + eemacs::core::mouse::lisp_str(text) + ")");
    shell::clear_selection(name);
}

[[nodiscard]] Cmd paste_into(std::string_view name) {
    // on a server, a picture as well: an agent there can't look at this computer's clipboard
    if (!shell::host(name).empty())
        return mayag::ReadClipboardData<Msg>{{"text/plain", "image/png"}, [n = std::string(name)](mayag::ClipboardData d) -> Msg {
            ShellPaste p{n, {}, {}};
            for (auto& i : d.items) (i.mime == "image/png" ? p.picture : p.text) = std::move(i.data);
            if (!p.text.empty()) p.picture.clear();
            return p;
        }};
    return mayag::ReadClipboard<Msg>{[n = std::string(name)](std::string s) -> Msg { return ShellPaste{n, std::move(s), {}}; }};
}

[[nodiscard]] std::string_view focused_terminal(const Model& m) {
    if (m.snapshot && m.snapshot->minibuffer) return {};   // a prompt has the keyboard
    return terminal_of(m, m.selected);
}

// ── find ────────────────────────────────────────────────────────────────

void find_again(Model& m) {
    auto& f = *m.term_find;
    const shell::Found got = shell::find(f.name, f.query, f.match_case);
    f.current = got.current;
    f.total = got.total;
}
void find_step(Model& m, bool forward) {
    auto& f = *m.term_find;
    const shell::Found got = shell::find_step(f.name, forward);
    f.current = got.current;
    f.total = got.total;
}
void find_close(Model& m) {
    shell::find_end(m.term_find->name);
    m.term_find.reset();
}

/// A key while the find bar is up: it is the bar's.
[[nodiscard]] Cmd find_key(Model& m, const mayag::KeyEvent& k) {
    using K = mayag::Key;
    auto& f = *m.term_find;
    const bool plain = !k.mods.ctrl && !k.mods.alt;
    if (k.key == K::escape) find_close(m);
    else if (k.key == K::enter || k.key == K::f3) find_step(m, !k.mods.shift);
    else if (plain && k.key == K::down) find_step(m, true);
    else if (plain && k.key == K::up) find_step(m, false);
    else if (plain && k.key == K::backspace) {
        while (!f.query.empty() && (static_cast<unsigned char>(f.query.back()) & 0xC0) == 0x80) f.query.pop_back();
        if (!f.query.empty()) f.query.pop_back();
        find_again(m);
    } else if (k.mods.alt && k.key == K::c) {
        f.match_case = !f.match_case;
        find_again(m);
    } else if (k.mods.ctrl && k.key == K::v) return paste_into(f.name);   // into the bar (terminal_paste)
    else if (k.mods.ctrl && k.key == K::g) find_step(m, !k.mods.shift);
    return {};
}

/// `file` as the terminal's own computer calls it.
std::string as_there(std::string_view name, const std::string& file) {
    const auto at = eemacs::core::remote::place(file);
    return at && at->host == shell::host(name) ? at->path : file;
}

// ── a Ctrl+click on a name ──────────────────────────────────────────────

/// Open what `token` names: a link in the browser, a file ("src/main.py:12:5")
/// in the editor, at its line. False: it names nothing here.
bool open_token(std::string_view name, std::string token) {
    if (token.empty()) return false;
    for (const std::string_view scheme : {"http://", "https://", "mailto:", "ftp://"})
        if (token.starts_with(scheme)) {
            const std::string host = shell::host(name);   // ("localhost" is the server's own, there)
            to_lisp(host.empty() ? "(browse-url " + eemacs::core::mouse::lisp_str(token) + ")"
                                 : "(eemacs-remote-browse " + eemacs::core::mouse::lisp_str(token) + " " + eemacs::core::mouse::lisp_str(host) + ")");
            return true;
        }
    if (token.starts_with("file://")) {
        token.erase(0, 7);
        if (const auto slash = token.find('/'); slash != std::string::npos) token.erase(0, slash);
    }
    // file:LINE[:COL] (a compiler, grep -n, a stack trace)
    int nums[2] = {0, 0}, got = 0;
    std::string path = token;
    for (int i = 0; i < 2; ++i) {
        const auto colon = path.rfind(':');
        if (colon == std::string::npos || colon + 1 >= path.size()) break;
        const std::string_view tail = std::string_view(path).substr(colon + 1);
        if (!std::ranges::all_of(tail, [](char ch) { return ch >= '0' && ch <= '9'; }) || tail.size() > 7) break;
        nums[1] = nums[0];
        nums[0] = std::stoi(std::string(tail));
        ++got;
        path.erase(colon);
    }
    namespace fs = std::filesystem;
    std::error_code ec;
    const auto found = [&](std::string p) -> std::optional<fs::path> {
        namespace remote = eemacs::core::remote;
        if (const auto at = remote::place(shell::cwd(name))) {
            if (const auto i = remote::info(at->host); i && p.starts_with("~/")) p = i->home + p.substr(1);
            const std::string there = (p.starts_with("/") ? fs::path(p) : fs::path(at->path) / p).lexically_normal().string();
            const auto from = std::chrono::steady_clock::now();   // (a click waits for a far server, but not for ever)
            const bool is = remote::stat(at->host, there, [&] { return std::chrono::steady_clock::now() - from > std::chrono::seconds(3); }).regular();
            return is ? std::optional(fs::path(remote::name(at->host, there))) : std::nullopt;
        }
        if (p.starts_with("~/"))
            if (const char* home = std::getenv("HOME")) p = std::string(home) + p.substr(1);
        fs::path full = p;
        if (full.is_relative()) full = fs::path(shell::cwd(name)) / full;
        return fs::is_regular_file(full, ec) ? std::optional(full.lexically_normal()) : std::nullopt;
    };
    auto file = found(path);
    if (!file && (path.starts_with("a/") || path.starts_with("b/"))) file = found(path.substr(2));   // a diff's names
    if (!file) return false;
    to_lisp("(eemacs-terminal-open " + eemacs::core::mouse::lisp_str(file->string()) + " " +
            (got > 0 ? std::to_string(nums[0]) : std::string("nil")) + " " + (got > 1 ? std::to_string(nums[1]) : std::string("nil")) + ")");
    return true;
}

} // namespace

std::string_view terminal_of(const Model& m, WindowId id) {
    if (!on_engine(m)) return {};
    const Window* w = find_window(m.tree, id);
    return w && shell::has(w->buffer.name) ? std::string_view(w->buffer.name) : std::string_view();
}

std::optional<WindowId> terminal_at(const Model& m, std::uint64_t node) {
    for (const auto& [id, name] : g_shown)
        if (Terminal::node(WindowId{id}) == node && !terminal_of(m, WindowId{id}).empty()) return WindowId{id};
    return std::nullopt;
}

void terminal_decorate(const Model& m, Window& w) {
    const std::string& name = w.buffer.name;
    const shell::Scheme scheme = scheme_of(current_theme(m));
    shell::set_scheme(scheme);
    const auto* grid = shell::grid(name);
    if (!grid) return;
    const auto id = std::to_underlying(w.id);
    g_shown[id] = name;
    const shell::Colours ink = shell::colours(name);
    const shell::Depth deep = shell::depth(name);
    Terminal t;
    t.grid = grid;
    t.fg = ink.fg;
    t.bg = ink.bg;
    t.cursor = ink.cursor;
    t.selection = scheme.selection;
    const EmacsTheme& theme = current_theme(m);
    t.match = hex(mix(theme.bg_window, theme.fg_warning, 0.38f));
    t.match_current = hex(theme.fg_warning);
    t.history = deep.history;
    t.offset = deep.offset;
    t.font_key = code_font_generation();
    constexpr float kDelta[] = {-1.5f, 0.0f, 1.5f};
    t.text_delta = kDelta[std::clamp(look_opt(m, eemacs::core::Setting::term_text_size), 0, 2)];
    shell::set_cursor(std::clamp(m.prefs.cursor_style, 0, 2));   // (until a program asks for another)
    t.cells = &m.term_cells[id];
    t.fitted = &fitted;
    w.terminal = t;
    w.header_line = false;
    w.lisp_header_line.reset();
    w.lisp_mode_line.reset();
}

std::optional<Cmd> terminal_key(Model& m, const mayag::KeyEvent& k) {
    const std::string name(focused_terminal(m));
    if (name.empty()) return std::nullopt;
    using K = mayag::Key;
    const bool c = k.mods.ctrl, s = k.mods.shift, a = k.mods.alt;
    if (k.mods.super) return std::nullopt;   // the desktop's, or the editor's on a Mac
    // the editor's own, from in here (and from its find bar)
    if (c && s && !a) switch (k.key) {
        case K::p: case K::e: case K::g: case K::w: case K::x: case K::grave: case K::tab: case K::equal: case K::n: case K::b:
            return std::nullopt;
        default: break;
    }
    if (c && !s && !a) switch (k.key) {
        // (Ctrl+J shows the panel, so it hides it too: Enter is the shell's newline.  Ctrl+1..9 go to a pane.)
        case K::grave: case K::j: case K::comma: case K::equal: case K::minus: case K::n0: case K::page_up: case K::page_down: case K::tab:
        case K::n1: case K::n2: case K::n3: case K::n4: case K::n5: case K::n6: case K::n7: case K::n8: case K::n9:
            return std::nullopt;
        case K::p:   // a file by its name (a full-screen program's own key, where one has the screen)
            if (!shell::depth(name).fullscreen) return std::nullopt;
            break;
        default: break;
    }
    if (!c && !a && k.key == K::f6 && !shell::depth(name).fullscreen) return std::nullopt;   // the next pane (Shift: the one before)
    if (m.term_find && m.term_find->name == name) return find_key(m, k);
    const shell::Depth deep = shell::depth(name);
    if (c && s && !a) switch (k.key) {
        case K::f: m.term_find = Model::TermFind{.name = name}; return Cmd{};   // find in what it printed
        case K::c: copy_out(name); return Cmd{};
        case K::v: return paste_into(name);
        case K::a: shell::select_all(name); return Cmd{};
        case K::l: shell::clear(name); return Cmd{};
        default: break;
    }
    if (c && !s && !a) switch (k.key) {
        case K::c:   // copies what is selected; with nothing selected it interrupts, as in any terminal
            if (shell::has_selection(name)) { copy_out(name); return Cmd{}; }
            break;
        case K::v: return paste_into(name);
        case K::insert: copy_out(name); return Cmd{};
        default: break;
    }
    if (s && !c && !a) switch (k.key) {
        case K::insert: return paste_into(name);
        // what scrolled away (a full-screen program has none: the keys are its own)
        case K::page_up:   if (!deep.fullscreen) { shell::scroll_pages(name, 1); return Cmd{}; } break;
        case K::page_down: if (!deep.fullscreen) { shell::scroll_pages(name, -1); return Cmd{}; } break;
        case K::home:      if (!deep.fullscreen) { shell::scroll_to(name, true); return Cmd{}; } break;
        case K::end:       if (!deep.fullscreen) { shell::scroll_to(name, false); return Cmd{}; } break;
        case K::up:        if (!deep.fullscreen) { shell::scroll(name, 1); return Cmd{}; } break;
        case K::down:      if (!deep.fullscreen) { shell::scroll(name, -1); return Cmd{}; } break;
        default: break;
    }
    if (const auto key = emacs_key(k)) shell::key(name, *key);
    return Cmd{};   // a letter by itself comes as text
}

bool terminal_text(Model& m, std::string_view text) {
    const std::string_view name = focused_terminal(m);
    if (name.empty()) return false;
    if (m.term_find && m.term_find->name == name) {
        m.term_find->query += text;
        find_again(m);
        return true;
    }
    shell::text(name, text);
    return true;
}

std::optional<Cmd> terminal_press(Model& m, const mayag::Pressed& p) {
    const auto id = terminal_at(m, p.node);
    if (!id) return std::nullopt;
    const std::string name(terminal_of(m, *id));
    if (m.term_find && m.term_find->name == name) find_close(m);   // a click in the terminal: typing is the program's again
    if (m.selected != *id) to_lisp("(eemacs-focus-pane " + std::to_string(std::to_underlying(*id)) + ")");
    const Cell at = cell_at(m, *id, p.local);
    const int button = p.button == mayag::MouseButton::left ? 0 : p.button == mayag::MouseButton::middle ? 1 : 2;
    // Ctrl+click (⌘ on a Mac) on a file's name or a link opens it, unless the program wants the mouse
    if (button == 0 && (m.keymap == mayag::Keymap::mac ? p.mods.super : p.mods.ctrl) && !shell::takes_mouse(name) &&
        open_token(name, shell::token_at(name, at.row, at.col)))
        return Cmd{};
    if (shell::press(name, at.row, at.col, button, p.count, mods_of(p.mods))) return Cmd{};   // the program's
    if (p.button == mayag::MouseButton::middle) return paste_into(name);
    if (p.button == mayag::MouseButton::right) {
        m.lisp_menu_title.reset();   // at the pointer
        to_lisp("(eemacs-terminal-menu " + eemacs::core::mouse::lisp_str(name) + ")");
    }
    return Cmd{};
}

bool terminal_drag(Model& m, const mayag::Dragged& d) {
    const auto id = terminal_at(m, d.node);
    if (!id) return false;
    const Cell at = cell_at(m, *id, d.local);
    shell::drag(terminal_of(m, *id), at.row, at.col);
    return true;
}

std::optional<Cmd> terminal_release(Model& m, const mayag::Released& r) {
    const auto id = terminal_at(m, r.node);
    if (!id) return std::nullopt;
    const std::string name(terminal_of(m, *id));
    const Cell at = cell_at(m, *id, r.local);
    shell::release(name, at.row, at.col, r.button == mayag::MouseButton::left ? 0 : r.button == mayag::MouseButton::middle ? 1 : 2);
    // Settings › Terminal › Copy on select
    const auto it = m.lisp_prefs.find(eemacs::core::Setting::term_copy_on_select);
    if (it != m.lisp_prefs.end() && it->second != 0 && r.button == mayag::MouseButton::left)
        if (const std::string text = shell::selection(name); !text.empty())
            to_lisp("(kill-new " + eemacs::core::mouse::lisp_str(text) + ")");
    return Cmd{};
}

bool terminal_wheel(Model& m, const mayag::Scrolled& s) {
    // the wheel comes to the pane (its scroll viewport), which is the text area's node
    const auto t = decode(s.node);
    const auto* ta = t ? std::get_if<target::TextArea>(&*t) : nullptr;
    if (!ta || terminal_of(m, ta->window).empty()) return false;
    const std::optional<WindowId> id = ta->window;
    const auto it = m.term_cells.find(std::to_underlying(*id));
    const float row_h = it != m.term_cells.end() && it->second.cell_h > 0 ? it->second.cell_h : 18.0f;
    m.term_wheel += s.delta.y / row_h;
    const int rows = static_cast<int>(m.term_wheel);   // whole rows; the rest waits for the next turn
    if (rows == 0) return true;
    m.term_wheel -= static_cast<float>(rows);
    const Cell at = cell_at(m, *id, s.local);
    shell::wheel(terminal_of(m, *id), at.row, at.col, rows, {});
    return true;
}

Cmd terminal_asked(Model& m) {
    if (!m.snapshot) return {};
    const auto& asked = m.snapshot->shell_requests;   // newest first
    std::vector<Cmd> cmds;
    for (auto it = asked.rbegin(); it != asked.rend(); ++it) {
        if (it->first <= m.shell_seen) continue;
        m.shell_seen = it->first;
        std::string_view rest = it->second;
        const auto field = [&] {
            const auto tab = rest.find('\t');
            const std::string_view f = rest.substr(0, tab);
            rest = tab == std::string_view::npos ? std::string_view() : rest.substr(tab + 1);
            return f;
        };
        const std::string_view what = field();
        const std::string name(field());
        if (what == "start") {
            shell::Start st{.name = name, .cwd = std::string(field()), .program = std::string(field())};
            const std::string_view lines = field();
            int n = 0;
            for (const char ch : lines)
                if (ch >= '0' && ch <= '9') n = n * 10 + (ch - '0');
            if (n > 0) st.scrollback = n;
            st.token = std::string(field());
            st.again = field() == "again";
            if (!shell::g_allowed.load() || !shell::start(st)) to_lisp("(eemacs--terminal-failed " + eemacs::core::mouse::lisp_str(name) + ")");
        } else if (what == "end") shell::end(name);
        else if (what == "leave") shell::end(name, true);
        else if (what == "edited") shell::edited(name, rest);
        else if (what == "send") shell::raw(name, rest);
        else if (what == "insert") shell::paste(name, rest);
        else if (what == "run") {   // a task: DIR, then the command; never typed into a program that runs there (an agent, an editor)
            const std::string dir(field()), command(rest);
            using eemacs::core::mouse::lisp_str;
            if (!shell::running(name).label.empty()) to_lisp("(eemacs--terminal-run-new " + lisp_str(command) + " " + lisp_str(dir) + ")");
            else {
                const auto slashed = [](std::string p) { return p.ends_with('/') ? p : p + "/"; };
                const std::string there = as_there(name, dir);
                shell::raw(name, (slashed(shell::cwd(name)) == slashed(dir) ? std::string() : "cd " + eemacs::core::remote::sh_quote(there) + " && ") + command + "\r");
            }
        }
        else if (what == "mention") {   // a file, as the program there would name it
            const std::string file(field());
            const auto rel = std::filesystem::path(file).lexically_relative(shell::cwd(name)).string();
            shell::raw(name, (rel.empty() || rel.starts_with("..") ? as_there(name, file) : rel) + std::string(rest) + " ");
        }
        else if (what == "copy") copy_out(name);
        else if (what == "paste") cmds.push_back(paste_into(name));
        else if (what == "select-all") shell::select_all(name);
        else if (what == "clear") { shell::clear_selection(name); shell::clear(name); }   // (what was selected is gone with the rest)
        else if (what == "top") shell::scroll_to(name, true);
        else if (what == "bottom") shell::scroll_to(name, false);
        else if (what == "media") {   // what is played: "media" PANE WHAT WITH
            const std::string of(field());
            cmds.push_back(media_asked(m, name, of, std::string(rest)));
        }
        else if (what == "picture") cmds.push_back(picture_asked(m, name, rest));
        else if (what.starts_with("web-")) web_asked(m, what, name, rest);   // the browser's tabs come the same way
        else if (what.starts_with("pages-")) pages_asked(m, what, name, rest);
        else if (what == "find") m.term_find = Model::TermFind{.name = name};
    }
    return Cmd::batch(std::move(cmds));
}

Cmd terminal_settle(Model& m) {
    shell::Asked a = shell::settle();
    for (const auto& name : a.ended) {
        if (m.term_find && m.term_find->name == name) m.term_find.reset();
        to_lisp("(eemacs--terminal-ended " + eemacs::core::mouse::lisp_str(name) + ")");
    }
    if (a.clipboard) to_lisp("(kill-new " + eemacs::core::mouse::lisp_str(*a.clipboard) + ")");
    for (const auto& e : a.edits) {
        using eemacs::core::mouse::lisp_str;
        std::string form = "(eemacs--terminal-edit " + lisp_str(e.name) + " " + lisp_str(e.id) + (e.wait ? " t" : " nil");
        for (std::size_t i = 0; i + 1 < e.files.size(); i += 2)
            form += " " + lisp_str(eemacs::core::remote::name(shell::host(e.name), e.files[i])) + " " + lisp_str(e.files[i + 1]);
        to_lisp(form + ")");
    }
    // a program wants the person: nothing to say when its terminal is the one in use
    const std::string here(m.window_away ? std::string_view() : terminal_of(m, m.selected));
    for (const auto& n : a.notices) {
        if (n.name == here) continue;
        // (a bell rung again and again says one thing)
        const bool new_ = m.term_waiting.insert(n.name).second;
        if ((n.title.empty() && !new_) || (n.only_away && !m.window_away)) continue;
        using eemacs::core::mouse::lisp_str;
        to_lisp("(eemacs--terminal-wants-you " + lisp_str(n.name) + " " + lisp_str(shell::running(n.name).label) + " " + lisp_str(n.title) + " " +
                lisp_str(n.body) + (m.window_away ? " t)" : " nil)"));
    }
    for (const auto& name : a.ended) m.term_waiting.erase(name);
    terminal_tabs(m);
    return {};
}

void terminal_tabs(Model& m) {
    if (!m.window_away)
        if (const std::string_view here = terminal_of(m, m.selected); !here.empty()) m.term_waiting.erase(std::string(here));   // seen
    std::erase_if(m.term_waiting, [](const std::string& n) { return !shell::has(n); });
    for_each_window(m.tree, [&](Window& w) {
        if (!w.tabs) return;
        for (auto& t : *w.tabs) {
            if (!shell::has(t.name)) continue;
            const shell::Running run = shell::running(t.name);
            t.label = run.label.empty() ? eemacs::core::plain_buffer_name(t.name) : run.label;
            t.waiting = m.term_waiting.contains(t.name);
            t.busy = run.busy && !t.waiting;
            t.tip = t.waiting ? t.label + " wants your attention" : t.busy ? t.label + " is working" : std::string();
        }
    });
}

bool terminal_drop(Model& m, WindowId id, const std::vector<std::string>& paths) {
    const std::string name(terminal_of(m, id));
    if (name.empty()) return false;
    if (const std::string host = shell::host(name);   // this computer's files, on a server's terminal: it is given copies
        !host.empty() && std::ranges::none_of(paths, [&](const auto& p) { return eemacs::core::remote::place(p).has_value(); })) {
        std::string form = "(eemacs--terminal-upload " + eemacs::core::mouse::lisp_str(name) + " " + eemacs::core::mouse::lisp_str(host) + " (list";
        for (const auto& p : paths) form += " " + eemacs::core::mouse::lisp_str(p);
        to_lisp(form + "))");
        if (m.selected != id) to_lisp("(eemacs-focus-pane " + std::to_string(std::to_underlying(id)) + ")");
        return true;
    }
    std::string typed;
    for (const auto& given : paths) {   // as a shell reads a name: quoted when it has to be
        const std::string p = as_there(name, given);
        const bool plain = !p.empty() && std::ranges::all_of(p, [](char ch) {
            return (static_cast<unsigned char>(ch) >= 0x80) || std::isalnum(static_cast<unsigned char>(ch)) || std::string_view("/._-+,:@%=").contains(ch);
        });
        if (plain) typed += p;
        else {
            typed += '\'';
            for (const char ch : p) typed += ch == '\'' ? std::string("'\\''") : std::string(1, ch);
            typed += '\'';
        }
        typed += ' ';
    }
    shell::paste(name, typed);
    if (m.selected != id) to_lisp("(eemacs-focus-pane " + std::to_string(std::to_underlying(id)) + ")");
    return true;
}

void terminal_paste(Model& m, const ShellPaste& p) {
    if (m.term_find && m.term_find->name == p.name) {   // into the find bar: its first line
        m.term_find->query += p.text.substr(0, p.text.find('\n'));
        find_again(m);
        return;
    }
    if (web::find(p.name) != nullptr) web::tell(p.name, "(paste " + eemacs::core::mouse::lisp_str(p.text) + ")");
    // no text to paste (a picture was copied): the program gets the key, and an
    // agent that knows what to do with it reads the clipboard itself
    else if (!p.picture.empty()) {   // ... on a server it is sent there, and the program gets its name
        std::error_code ec;
        const char* run = std::getenv("XDG_RUNTIME_DIR");
        const auto dir = (run && *run ? std::filesystem::path(run) : std::filesystem::temp_directory_path(ec)) / ("eemacs-pasted-" + std::to_string(::getpid()));
        std::filesystem::create_directories(dir, ec);
        std::filesystem::permissions(dir, std::filesystem::perms::owner_all, ec);
        const std::string file = (dir / "picture.png").string();
        std::ofstream(file, std::ios::binary) << p.picture;
        to_lisp("(eemacs--terminal-upload " + eemacs::core::mouse::lisp_str(p.name) + " " + eemacs::core::mouse::lisp_str(shell::host(p.name)) + " (list " +
                eemacs::core::mouse::lisp_str(file) + "))");
    }
    else if (p.text.empty() && shell::inline_program(p.name)) shell::raw(p.name, "\x16");
    else shell::paste(p.name, p.text);
}

bool terminal_find_click(Model& m, std::uint64_t node) {
    if (!m.term_find) return false;
    const auto t = decode(node);
    const auto* fs = t ? std::get_if<target::FindStep>(&*t) : nullptr;
    if (!fs) return false;
    if (fs->step == 0) find_step(m, false);
    else if (fs->step == 1) find_step(m, true);
    else if (fs->step == 2) find_close(m);
    else if (fs->step == 6) { m.term_find->match_case = !m.term_find->match_case; find_again(m); }
    return true;
}

std::optional<std::pair<FindBar, WindowId>> terminal_find_bar(const Model& m) {
    if (!m.term_find) return std::nullopt;
    const auto& f = *m.term_find;
    std::optional<WindowId> over;
    for_each_window(m.tree, [&](const Window& w) { if (w.buffer.name == f.name) over = w.id; });
    if (!over) return std::nullopt;
    return std::pair{FindBar{.query = f.query, .cursor = col_count(f.query), .current = f.current, .total = f.total,
                             .failing = !f.query.empty() && f.total == 0, .match_case = f.match_case, .plain_text = true},
                     *over};
}

void terminal_focus(Model& m, bool focused) {
    m.window_away = !focused;
    if (focused) terminal_tabs(m);
    if (const std::string_view name = terminal_of(m, m.selected); !name.empty()) shell::focus(name, focused);
}

Cmd terminal_refit(Model& m, bool force) {
    bool shown = false;
    std::uint64_t sig = 1469598103934665603ull;
    const auto add = [&](std::uint64_t v) { sig = (sig ^ v) * 1099511628211ull; };
    for_each_window(m.tree, [&](const Window& w) {
        shown = shown || shell::has(w.buffer.name);
        add(std::to_underlying(w.id));
    });
    if (!shown) return {};
    if (m.snapshot) {
        const auto walk = [&](this const auto& self, const eemacs::core::Layout& l) -> void {
            add(static_cast<std::uint64_t>(l.kind));
            add(static_cast<std::uint64_t>(l.window));
            add(static_cast<std::uint64_t>(l.cols));
            add(static_cast<std::uint64_t>(l.lines));
            for (const auto& k : l.kids) self(k);
        };
        walk(m.snapshot->layout);
    }
    add(m.sidebar);
    add(static_cast<std::uint64_t>(m.size.x));
    add(static_cast<std::uint64_t>(m.size.y));
    if (!force && sig == m.term_layout) return {};
    m.term_layout = sig;
    // the panes get their new places when this frame is laid out: look again
    // then (and once more, should a panel still be sliding)
    return Cmd::batch(Cmd::after(mayag::TaskKey{"terminal-fit"}, std::chrono::milliseconds(40), Msg{ShellOut{}}),
                      Cmd::after(mayag::TaskKey{"terminal-fit-late"}, std::chrono::milliseconds(320), Msg{ShellOut{}}));
}

} // namespace eemacs::app
