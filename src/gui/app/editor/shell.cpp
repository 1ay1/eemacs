// eemacs::app — the terminal panel's shells (shell.hpp): a pty and a toe
// model each, read on a thread of its own, shown as a mayag TermGrid.

#include "shell.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

#include <eemacs/core/remote.hpp>
#include <eemacs/core/program_title.hpp>
#include <mayag/widget/terminal_view.hpp>
#include <toe/input/keymap.hpp>
#include <toe/input/mouse.hpp>
#include <toe/term/update.hpp>

#if defined(__unix__) || defined(__APPLE__)
#  define EEMACS_HAS_PTY 1
#  include <cerrno>
#  include <csignal>
#  include <fcntl.h>
#  include <poll.h>
#  include <sys/ioctl.h>
#  include <sys/wait.h>
#  include <termios.h>
#  include <unistd.h>
#  if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
#    include <util.h>
#    if defined(__APPLE__)
#      include <libproc.h>
#    endif
#  else
#    include <pty.h>
#  endif
extern char** environ;
#else
#  define EEMACS_HAS_PTY 0
#endif

namespace eemacs::app::shell {

#if EEMACS_HAS_PTY

namespace {

using mayag::dsl::TermCell;
using mayag::dsl::TermGrid;
using Screen = toe::term::Screen;

std::mutex            g_wake_mu;
std::function<void()> g_wake;        // (g_wake_mu)
std::atomic<bool>     g_woken{false};   // a wake the UI has not answered yet: one is enough
Scheme                g_scheme;
std::uint64_t         g_scheme_gen = 1;
int                   g_cursor = 0;   // the cursor a terminal draws by itself (set_cursor)

void put_utf8(std::string& out, char32_t cp) {
    if (cp < 0x80) out += static_cast<char>(cp);
    else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

[[nodiscard]] constexpr toe::Rgb rgb_of(std::uint32_t v) noexcept {
    return toe::rgb(static_cast<std::uint8_t>(v >> 16), static_cast<std::uint8_t>(v >> 8), static_cast<std::uint8_t>(v));
}
[[nodiscard]] constexpr std::uint32_t hex_of(toe::Rgb c) noexcept {
    return static_cast<std::uint32_t>(c.r) << 16 | static_cast<std::uint32_t>(c.g) << 8 | c.b;
}

void apply_scheme(Screen& s, const Scheme& sc) {
    std::array<toe::Rgb, 16> ansi;
    for (std::size_t i = 0; i < 16; ++i) ansi[i] = rgb_of(sc.ansi[i]);
    s.set_base_palette(ansi, rgb_of(sc.fg), rgb_of(sc.bg), rgb_of(sc.cursor), rgb_of(sc.selection));
}

[[nodiscard]] toe::term::Config config_of(const Start& st) {
    toe::term::Config c;
    c.default_fg = rgb_of(g_scheme.fg);
    c.default_bg = rgb_of(g_scheme.bg);
    c.scrollback_lines = std::max(0, st.scrollback);
    c.allow_resize_requests = false;   // a panel is the size the window gives it
    c.entropy = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    return c;
}

void put_field(std::string& out, std::string_view f) {
    for (const int s : {24, 16, 8, 0}) out += static_cast<char>(f.size() >> s & 0xFF);
    out += f;
}

/// One terminal. The model is the reader thread's and the UI's by turns
/// (`mu`); `out` is what waits to be written to the program.
struct Session {
    std::string name, started_in;
    int         master = -1, wake_r = -1, wake_w = -1;
    pid_t       pid = -1;

    std::mutex        mu;
    toe::term::Model  model;
    std::atomic<bool> ui_waits{false}, stop{false}, dead{false};
    std::atomic<std::uint64_t> seq{1};   // goes up with every chunk folded in
    std::optional<std::string> clipboard;   // (mu)
    std::vector<Asked::Notice> notices;     // (mu)
    std::string                title;       // (mu) the last title set, and by which program (its process group)
    pid_t                      title_by = 0;
    toe::Progress              progress;    // (mu)
    pid_t                      progress_by = 0;
    Running                    running;     // the UI thread's own: settle()

    // a shell on a server: what /proc says here, its helper says there (mu)
    std::string   far_host, far_token, far_cwd, far_front;   // the program in front ("": the shell)
    std::vector<std::string> far_line;
    std::string   far_title;                // the title as it was when `far_title_by` was in front
    std::string   far_title_by;
    bool          far_asking = false;
    std::uint64_t far_seq = 0;

    // ... held there by the hub (remote_hub.py): `master` is a socket to it, and comes and goes with the connection
    std::atomic<bool> hub{false}, away{false};
    bool          attached = false;         // (out_mu) the hub knows us: what is typed can go
    std::string   typed;                    // (out_mu) typed, and not known to have arrived
    std::uint64_t typed_at = 0;             // (out_mu) ... where in all that was typed it starts
    int           there_cols = 0, there_rows = 0;   // (out_mu) the size it was told
    std::uint64_t had = 0, replay_ends = 0; // (mu) how much of its output is in the model; up to where it is old
    bool          replaying = false;        // (mu)
    std::vector<Asked::Edit> edits;         // (mu)

    std::mutex  out_mu;
    std::string out;
    std::string early;   // (out_mu) sent before the shell said anything: it waits for its prompt

    // the UI thread's own
    TermGrid                   grid;
    std::vector<std::uint64_t> row_seen;   // toe's row_version each line was read at
    std::uint64_t              seen_seq = 0, seen_scheme = 0, seen_palette = ~0ull;
    int                        seen_offset = -1;
    bool                       seen_selection = false, seen_finding = false;
    int                        want_cols = 0, want_rows = 0;
    std::atomic<int>           want_cols_now{0}, want_rows_now{0};   // (the same, for the reader's thread)
    std::atomic<bool>          leaving{false};
    bool                       ended_told = false;
    int                        held = -1;   // the mouse button the program was told is down
    bool                       clicked = false;   // a press that has not moved: selects nothing
    std::uint32_t              fg = 0, bg = 0, cursor = 0;

    Session(const Start& st, int cols, int rows) : name(st.name), started_in(st.cwd), model(config_of(st), toe::Extent{cols, rows}) {}
    ~Session() {
        if (wake_r >= 0) ::close(wake_r);
        if (wake_w >= 0) ::close(wake_w);
    }

    /// The model, for the UI: the reader steps aside as soon as it can.
    struct Lock {
        Session& s;
        std::unique_lock<std::mutex> lk;
        explicit Lock(Session& ss) : s(ss), lk(ss.mu, std::defer_lock) {
            s.ui_waits.store(true, std::memory_order_relaxed);
            lk.lock();
            s.ui_waits.store(false, std::memory_order_relaxed);
        }
    };

    void poke() const {
        const char b = 1;
        if (wake_w >= 0) (void)!::write(wake_w, &b, 1);
    }
    /// Bytes for the program: now if the pty takes them, else when it does
    /// (the reader writes them; the UI never waits on a program that isn't reading).
    void send(std::string_view bytes) {
        if (bytes.empty() || dead.load(std::memory_order_relaxed)) return;
        std::lock_guard lk(out_mu);
        if (hub.load(std::memory_order_relaxed)) {   // (kept until the hub says it has it: typed once, whatever the connection does)
            if (typed.size() > (16u << 20)) return;
            typed.append(bytes);
            if (attached) frame('i', bytes);
            return;
        }
        if (out.empty()) {
            const ssize_t n = ::write(master, bytes.data(), bytes.size());
            if (n > 0) bytes.remove_prefix(static_cast<std::size_t>(n));
            if (bytes.empty()) return;
        }
        out.append(bytes);
        poke();
    }
    /// (out_mu held) The size its program is told, there: once each.
    void tell_size(int cols, int rows) {
        if (!attached || (cols == there_cols && rows == there_rows)) return;
        there_cols = cols, there_rows = rows;
        std::string m;
        put_field(m, std::to_string(cols));
        put_field(m, std::to_string(rows));
        frame('w', m);
    }
    /// (out_mu held) A message for the hub.
    void frame(char kind, std::string_view body) {
        std::string m(1, kind);
        for (const int s : {24, 16, 8, 0}) m += static_cast<char>(body.size() >> s & 0xFF);
        m += body;
        std::string_view rest = m;
        if (out.empty() && master >= 0)
            if (const ssize_t n = ::write(master, rest.data(), rest.size()); n > 0) rest.remove_prefix(static_cast<std::size_t>(n));
        if (rest.empty()) return;
        out.append(rest);
        poke();
    }
};

std::map<std::string, std::shared_ptr<Session>, std::less<>> g_sessions;

[[nodiscard]] Session* find(std::string_view name) noexcept {
    const auto it = g_sessions.find(name);
    return it == g_sessions.end() ? nullptr : it->second.get();
}

void wake() {
    if (g_woken.exchange(true)) return;
    std::lock_guard lk(g_wake_mu);
    if (g_wake) g_wake();
}

/// What the program wrote goes into the model; what the terminal answers goes back.
void fold(Session& s, std::string_view bytes) {
    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    std::string reply;
    {
        while (s.ui_waits.load(std::memory_order_relaxed)) std::this_thread::yield();
        std::lock_guard lk(s.mu);
        const bool old = s.replaying;   // (said before, to an editor that answered it then)
        const pid_t by = s.far_host.empty() ? ::tcgetpgrp(s.master) : 0;
        for (auto& cmd : toe::term::feed_output(s.model, bytes, now)) {
            if (auto* t = std::get_if<toe::SetTitle>(&cmd)) {
                s.title = std::move(t->title);
                s.title_by = by;
            } else if (old) continue;
            else if (auto* w = std::get_if<toe::WriteChild>(&cmd)) reply += w->bytes;
            else if (auto* c = std::get_if<toe::SetClipboard>(&cmd)) s.clipboard = std::move(c->text);
            else if (std::holds_alternative<toe::RingBell>(cmd)) {
                if (s.notices.size() < 16) s.notices.push_back({s.name, {}, {}, false});
            } else if (auto* n = std::get_if<toe::Notify>(&cmd)) {
                if (!n->close && s.notices.size() < 16)
                    s.notices.push_back({s.name, std::move(n->title), std::move(n->body), n->when != toe::Notify::When::always});
            } else if (auto* p = std::get_if<toe::Progress>(&cmd)) {
                s.progress = *p;
                s.progress_by = by;
            }
        }
    }
    s.seq.fetch_add(1, std::memory_order_relaxed);
    {
        std::lock_guard lk(s.out_mu);
        reply += std::exchange(s.early, {});
    }
    s.send(reply);
    wake();
}

/// The reader: everything the program writes, in as large pieces as the pty has ready.
void read_loop(const std::shared_ptr<Session>& sp) {
    Session& s = *sp;
    std::string buf(1u << 20, '\0');
    while (!s.stop.load(std::memory_order_relaxed)) {
        bool pending;
        {
            std::lock_guard lk(s.out_mu);
            pending = !s.out.empty();
        }
        pollfd fds[2] = {{s.master, static_cast<short>(POLLIN | (pending ? POLLOUT : 0)), 0}, {s.wake_r, POLLIN, 0}};
        const int r = ::poll(fds, 2, -1);
        if (r < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (fds[1].revents & POLLIN) {
            char junk[64];
            (void)!::read(s.wake_r, junk, sizeof junk);
        }
        if (fds[0].revents & POLLOUT) {
            std::lock_guard lk(s.out_mu);
            const ssize_t n = ::write(s.master, s.out.data(), s.out.size());
            if (n > 0) s.out.erase(0, static_cast<std::size_t>(n));
        }
        if (fds[0].revents & (POLLIN | POLLHUP | POLLERR)) {
            // all that is ready, as one piece: a build's output is folded in
            // by the megabyte, not by the 4 KiB a pty hands over at a time
            std::size_t got = 0;
            bool gone = false;
            while (got < buf.size()) {
                const ssize_t n = ::read(s.master, buf.data() + got, buf.size() - got);
                if (n > 0) { got += static_cast<std::size_t>(n); continue; }
                if (n < 0 && errno == EINTR) continue;
                if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
                gone = true;   // EIO: the program and all it started are gone
                break;
            }
            if (got > 0) fold(s, std::string_view(buf.data(), got));
            if (gone) break;
        }
    }
    // the window closed on it: the hang-up, then no patience
    ::close(s.master);
    int st = 0;
    bool reaped = false;
    for (int i = 0; i < 50 && !reaped; ++i) {
        reaped = ::waitpid(s.pid, &st, WNOHANG) != 0;
        if (!reaped) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (!reaped) {
        ::kill(s.pid, SIGKILL);
        ::waitpid(s.pid, &st, 0);
    }
    s.dead.store(true);
    wake();
}

// ── the grid ────────────────────────────────────────────────────────────

void read_row(const Screen& sc, int r, mayag::dsl::TermRowView& line, int cols) {
    using toe::term::Attr;
    namespace ta = mayag::dsl::term_attr;
    const auto cells = sc.row(toe::Row{r});
    const auto& pal = sc.palette();
    line.cells.resize(static_cast<std::size_t>(cols));
    line.blinks = false;
    for (int c = 0; c < cols; ++c) {
        TermCell& out = line.cells[static_cast<std::size_t>(c)];
        if (static_cast<std::size_t>(c) >= cells.size()) { out = TermCell{}; continue; }
        const toe::term::Cell& in = cells[static_cast<std::size_t>(c)];
        out.text.clear();
        if (in.width != 0) {
            put_utf8(out.text, in.cp == 0 ? U' ' : in.cp);
            for (const char32_t mk : sc.marks_of(in)) put_utf8(out.text, mk);
        }
        out.width = static_cast<std::uint8_t>(in.width);
        std::uint16_t f = 0;
        const auto colour = [&](toe::term::Color col, std::uint32_t& rgb, bool& dflt, std::uint16_t true_flag, bool fore) {
            if (const auto i = col.as<toe::term::IndexedColor>()) {
                rgb = hex_of(pal.by_index(i->index));
                dflt = false;
                if (fore && i->index >= 16) f |= ta::exact;
            } else if (const auto t = col.as<toe::term::TrueColor>()) {
                rgb = hex_of(t->rgb);
                dflt = false;
                f |= true_flag;
                if (fore) f |= ta::exact;
            } else {
                rgb = 0;
                dflt = true;
            }
        };
        colour(in.pen.fg, out.fg, out.default_fg, ta::rgb_fg, true);
        colour(in.pen.bg, out.bg, out.default_bg, ta::rgb_bg, false);
        const Attr a = in.pen.attr;
        if (has(a, Attr::Bold)) f |= ta::bold;
        if (has(a, Attr::Faint)) f |= ta::dim;
        if (has(a, Attr::Italic)) f |= ta::italic;
        if (has(a, Attr::Reverse)) f |= ta::inverse;
        if (has(a, Attr::Hidden)) f |= ta::hidden;
        if (has(a, Attr::Strike)) f |= ta::strike;
        if (has(a, Attr::Overline)) f |= ta::overline;
        if (has(a, Attr::Blink)) { f |= ta::blink; line.blinks = true; }
        if (in.link != 0) f |= ta::link;
        out.flags = f;
        out.link = in.link;
        out.ul_style = static_cast<mayag::dsl::TermUnderline>(std::to_underlying(in.pen.underline));
        out.ul_color = 0;
        if (const auto i = in.pen.underline_color.as<toe::term::IndexedColor>()) out.ul_color = 0x01000000u | hex_of(pal.by_index(i->index));
        else if (const auto t = in.pen.underline_color.as<toe::term::TrueColor>()) out.ul_color = 0x01000000u | hex_of(t->rgb);
    }
}

/// Bring `s.grid` up to date (the model locked): only what changed is read.
void sync(Session& s) {
    const Screen& sc = s.model.screen;
    const toe::Extent size = sc.size();
    const std::uint64_t seq = s.seq.load(std::memory_order_relaxed);
    const int offset = sc.scroll_offset();
    const bool selected = sc.has_selection();
    const bool finding = sc.searching();
    const bool recolour = s.seen_scheme != g_scheme_gen || s.seen_palette != sc.palette_epoch();
    const bool resized = s.grid.cols != size.cols || s.grid.rows != size.rows;
    if (!recolour && !resized && seq == s.seen_seq && offset == s.seen_offset && !selected && !s.seen_selection && !finding && !s.seen_finding) return;

    TermGrid& g = s.grid;
    g.cols = size.cols;
    g.rows = size.rows;
    g.lines.resize(static_cast<std::size_t>(size.rows));
    s.row_seen.resize(static_cast<std::size_t>(size.rows), 0);
    const bool content = recolour || resized || seq != s.seen_seq || offset != s.seen_offset;
    if (content)
        for (int r = 0; r < size.rows; ++r) {
            const auto i = static_cast<std::size_t>(r);
            const std::uint64_t v = sc.row_version(r);
            if (v != 0 && v == s.row_seen[i] && !recolour && !resized) continue;
            read_row(sc, r, g.lines[i], size.cols);
            s.row_seen[i] = v;
            // the view keeps a row it drew by this number: the same cells in
            // other colours are another row
            g.lines[i].version = v == 0 ? 0 : (v * 0x9E3779B97F4A7C15ull) ^ (g_scheme_gen * 0xC2B2AE3D27D4EB4Full + sc.palette_epoch());
            if (v != 0 && g.lines[i].version == 0) g.lines[i].version = 1;
        }

    const toe::Pos at = sc.cursor();
    g.cursor_row = at.row.get();
    g.cursor_col = at.col.get();
    g.cursor_visible = sc.cursor_shown() && sc.cursor_visible();
    switch (sc.cursor_style().shape) {
        case Screen::CursorShape::block:   // a terminal's own: as Settings says
            g.cursor_shape = g_cursor == 1 ? mayag::dsl::TermCursorShape::beam
                           : g_cursor == 2 ? mayag::dsl::TermCursorShape::underscore : mayag::dsl::TermCursorShape::block;
            break;
        case Screen::CursorShape::underline: g.cursor_shape = mayag::dsl::TermCursorShape::underscore; break;
        case Screen::CursorShape::bar:       g.cursor_shape = mayag::dsl::TermCursorShape::beam; break;
    }

    g.selection.clear();
    g.matches.clear();
    g.current_match = -1;
    const std::int64_t top_abs = static_cast<std::int64_t>(sc.history_rows()) - offset;
    if (finding)
        for (int r = 0; r < size.rows; ++r) {
            int from = -1;
            bool current = false;
            for (int c = 0; c <= size.cols; ++c) {
                const bool in = c < size.cols && sc.is_search_match(top_abs + r, c);
                // two matches side by side are two: the current one starts its own span
                const bool cur = in && sc.is_current_search_match(top_abs + r, c);
                if (from >= 0 && (!in || cur != current)) {
                    if (current) g.current_match = static_cast<int>(g.matches.size());
                    g.matches.push_back({r, from, c - from});
                    from = -1;
                }
                if (in && from < 0) { from = c; current = cur; }
            }
        }
    if (selected) {
        const std::int64_t top = static_cast<std::int64_t>(sc.history_rows()) - offset;
        if (const auto range = sc.selection_range())
            for (int r = 0; r < size.rows; ++r) {
                const std::int64_t abs = top + r;
                if (abs < range->first.row || abs > range->second.row) continue;
                int from = -1;
                for (int c = 0; c <= size.cols; ++c) {
                    const bool in = c < size.cols && sc.is_selected(abs, c);
                    if (in && from < 0) from = c;
                    if (!in && from >= 0) { g.selection.push_back({r, from, c - from}); from = -1; }
                }
            }
    }

    const auto& pal = sc.palette();
    s.fg = hex_of(pal.default_fg());
    s.bg = hex_of(pal.default_bg());
    s.cursor = hex_of(pal.cursor_color());
    s.seen_seq = seq;
    s.seen_offset = offset;
    s.seen_selection = selected;
    s.seen_finding = finding;
    s.seen_scheme = g_scheme_gen;
    s.seen_palette = sc.palette_epoch();
}

[[nodiscard]] Screen::AbsPos abs_at(const Screen& sc, int row, int col) noexcept {
    const toe::Extent size = sc.size();
    return {static_cast<std::int64_t>(sc.history_rows()) - sc.scroll_offset() + std::clamp(row, 0, std::max(0, size.rows - 1)),
            std::clamp(col, 0, std::max(0, size.cols - 1))};
}

void report_mouse(Session& s, int code, int row, int col, bool release) {
    toe::MouseBuf buf;
    const auto bytes = toe::encode_mouse({code, col + 1, row + 1, release}, s.model.screen.mouse_context(), buf);
    s.send(std::string_view(bytes.data(), bytes.size()));
}

[[nodiscard]] int mod_bits(Mods m) noexcept { return (m.shift ? 4 : 0) | (m.alt ? 8 : 0) | (m.ctrl ? 16 : 0); }

void send_key(Session& s, const toe::KeyEvent& ev) {
    toe::KeyBuf buf;
    const toe::KeyContext ctx{s.model.screen.app_cursor_keys(), s.model.screen.kitty_keyboard_flags()};
    const auto bytes = toe::encode_key(ev, ctx, buf);
    s.send(std::string_view(bytes.data(), bytes.size()));
}

/// The view follows the program again (a key, a paste): as every terminal.
void to_bottom(Session& s) {
    if (s.model.screen.scroll_offset() != 0) s.model.screen.scroll_to_bottom();
}

/// (mu held) A program other than the shell has the terminal, and not all of its screen.
[[nodiscard]] bool inline_now(const Session& s) {
    if (!s.far_host.empty()) return !s.far_front.empty() && !s.model.screen.on_alt_screen();
    const pid_t fg = s.dead.load() ? 0 : ::tcgetpgrp(s.master);
    return fg > 0 && fg != s.pid && !s.model.screen.on_alt_screen();
}

/// The command line of process `pid`, or its name alone where that is all there is.
[[nodiscard]] std::vector<std::string> command_line(pid_t pid) {
    std::vector<std::string> argv;
#if defined(__APPLE__)
    char name[256];
    if (const int n = ::proc_name(pid, name, sizeof name); n > 0) argv.emplace_back(name, static_cast<std::size_t>(n));
#else
    std::ifstream in("/proc/" + std::to_string(pid) + "/cmdline", std::ios::binary);
    for (std::string a; argv.size() < 8 && std::getline(in, a, '\0');) argv.push_back(std::move(a));
#endif
    return argv;
}

/// (mu held) What has the terminal now: the shell at its prompt, or a program
/// it runs. A title counts while the one that set it is still there: a shell's
/// own ("me@host: ~/src") says less than the tab's name does.
[[nodiscard]] Running running_now(const Session& s) {
    Running r;
    if (!s.far_host.empty()) {
        if (s.away.load() && !s.dead.load()) {
            const std::string program = s.far_front.empty() ? std::string() : eemacs::core::program_name(s.far_line);
            r.label = program.empty() ? "reconnecting…" : program + " (reconnecting…)";
            return r;
        }
        if (s.dead.load() || s.far_front.empty()) return r;
        const std::string program = eemacs::core::program_name(s.far_line);
        if (s.far_title_by == s.far_front) {
            auto t = eemacs::core::program_title(s.title);
            // (a shell says where it is and what it is about to run, "[box] make test", "me@box: ~", and nobody
            // there can tell us it was the shell)
            const std::string_view text = t.text;
            const bool shells = (text.starts_with('[') && text.contains("] ")) || (text.contains('@') && text.find('@') < text.find(' ') && text.contains(':'));
            const auto own = [&](std::string_view p) { return !p.empty() && text.starts_with(p) && (text.size() == p.size() || text[p.size()] == ' '); };
            const std::string argv0 = s.far_line.empty() ? std::string() : std::filesystem::path(s.far_line.front()).filename().string();
            if (!shells && !own(program) && !own(argv0)) r.label = std::move(t.text), r.busy = t.busy;
        }
        if (r.label.empty()) r.label = program;
        using P = toe::Progress::State;
        r.busy = r.busy || s.progress.state == P::normal || s.progress.state == P::indeterminate;
        return r;
    }
    const pid_t fg = s.dead.load() ? 0 : ::tcgetpgrp(s.master);
    if (fg <= 0 || fg == s.pid) return r;
    if (s.title_by == fg) {
        auto t = eemacs::core::program_title(s.title);
        r.label = std::move(t.text);
        r.busy = t.busy;
    }
    if (r.label.empty()) r.label = eemacs::core::program_name(command_line(fg));
    using P = toe::Progress::State;
    if (s.progress_by == fg) r.busy = r.busy || s.progress.state == P::normal || s.progress.state == P::indeterminate;
    return r;
}

} // namespace

namespace {

/// Ask the server what this terminal is doing; again once it has said, if more was printed meanwhile.
void ask_far(const std::shared_ptr<Session>& sp) {
    {
        std::lock_guard lk(sp->mu);
        const auto seq = sp->seq.load();
        if (sp->far_host.empty() || sp->far_asking || sp->far_seq == seq || sp->dead.load()) return;
        sp->far_asking = true;
        sp->far_seq = seq;
    }
    eemacs::core::remote::post(sp->far_host, {"term", sp->far_token}, [w = std::weak_ptr(sp)](eemacs::core::remote::Reply r) {
        const auto me = w.lock();
        if (!me) return;
        {
            std::lock_guard lk(me->mu);
            me->far_asking = false;
            if (!r.ok || r.fields.size() < 3) return;
            me->far_cwd = std::move(r.fields[0]);
            me->far_line.clear();
            for (std::string_view rest = r.fields[1]; !rest.empty() && me->far_line.size() < 8;) {
                const auto end = rest.find('\0');
                me->far_line.emplace_back(rest.substr(0, end));
                rest = end == std::string_view::npos ? std::string_view() : rest.substr(end + 1);
            }
            me->far_front = std::move(r.fields[2]);
            if (me->title != me->far_title) me->far_title = me->title, me->far_title_by = me->far_front;
            if (me->far_front.empty()) me->progress = {};
        }
        wake();
    });
}

/// A program on a pty of its own, in `dir`. Everything the child needs is made before the fork: after
/// it, only calls that are safe between fork and exec.
[[nodiscard]] bool spawn(Session& s, const std::string& program, std::vector<std::string> args, const std::string& dir) {
    std::vector<std::string> env;
    static constexpr std::string_view kDrop[] = {
        "TERM=", "COLORTERM=", "TERM_PROGRAM=", "TERM_PROGRAM_VERSION=", "COLUMNS=", "LINES=", "TERMCAP=", "WINDOWID=",
        "KITTY_WINDOW_ID=", "KITTY_PID=", "KITTY_LISTEN_ON=", "ALACRITTY_WINDOW_ID=", "ALACRITTY_SOCKET=", "ALACRITTY_LOG=",
        "WEZTERM_PANE=", "WEZTERM_UNIX_SOCKET=", "VTE_VERSION=", "TERM_SESSION_ID=", "ITERM_SESSION_ID=", "INSIDE_EMACS=",
    };
    for (char** e = environ; e && *e; ++e) {
        const std::string_view v = *e;
        if (std::ranges::none_of(kDrop, [&](std::string_view d) { return v.starts_with(d); })) env.emplace_back(v);
    }
    env.emplace_back("TERM=xterm-256color");
    env.emplace_back("COLORTERM=truecolor");
    env.emplace_back("TERM_PROGRAM=eemacs");
    std::vector<char*> envp;
    for (auto& e : env) envp.push_back(e.data());
    envp.push_back(nullptr);
    std::vector<char*> argv;
    for (auto& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);

    winsize ws{};
    {
        std::lock_guard lk(s.mu);
        ws.ws_col = static_cast<unsigned short>(s.model.screen.size().cols);
        ws.ws_row = static_cast<unsigned short>(s.model.screen.size().rows);
    }
    int master = -1;
    const pid_t pid = ::forkpty(&master, nullptr, nullptr, &ws);
    if (pid < 0) return false;
    if (pid == 0) {
        for (int sig = 1; sig < 32; ++sig) ::signal(sig, SIG_DFL);
        sigset_t none;
        sigemptyset(&none);
        ::sigprocmask(SIG_SETMASK, &none, nullptr);
        for (int fd = 3; fd < 1024; ++fd) ::close(fd);
        if (!dir.empty()) (void)!::chdir(dir.c_str());
        environ = envp.data();
        ::execvp(program.c_str(), argv.data());
        ::_exit(127);
    }
    ::fcntl(master, F_SETFD, FD_CLOEXEC);
    ::fcntl(master, F_SETFL, ::fcntl(master, F_GETFL) | O_NONBLOCK);
    s.pid = pid;
    s.master = master;
    return true;
}

/// A shell on the server in an ssh of its own: it ends with the connection.
[[nodiscard]] bool spawn_ssh(Session& s, const std::string& dir) {
    namespace remote = eemacs::core::remote;
    auto args = remote::ssh_command(s.far_host);
    if (args.empty()) return false;
    std::erase(args, "-T");
    args.insert(args.begin() + 1, {"-q", "-tt"});
    args.push_back(remote::shell_argument("cd " + remote::sh_quote(dir) + " 2>/dev/null; export EEMACS_TERM=" + s.far_token +
                                          " TERM_PROGRAM=eemacs COLORTERM=truecolor; exec \"${SHELL:-/bin/sh}\" -l"));
    const std::string program = args[0];
    return spawn(s, program, std::move(args), "/");
}

[[nodiscard]] std::size_t u32_at(std::string_view b, std::size_t at) {
    std::size_t n = 0;
    for (std::size_t i = 0; i < 4; ++i) n = n << 8 | static_cast<unsigned char>(b[at + i]);
    return n;
}
[[nodiscard]] std::vector<std::string> fields_of(std::string_view b) {
    std::vector<std::string> f;
    for (std::size_t at = 0; at + 4 <= b.size();) {
        const std::size_t n = u32_at(b, at);
        f.emplace_back(b.substr(at + 4, n));
        at += 4 + n;
    }
    return f;
}
template <class T> [[nodiscard]] T number(std::string_view s) {
    T v{};
    (void)std::from_chars(s.data(), s.data() + s.size(), v);
    return v;
}

/// The reader of a shell the server's hub holds. The connection may go and come back (a train, a night
/// asleep): the hub is told how much of the output is here, and says the rest; the program never knew.
void far_loop(const std::shared_ptr<Session>& sp, const Start st) {
    namespace remote = eemacs::core::remote;
    using namespace std::chrono;
    Session& s = *sp;
    std::string buf(1u << 18, '\0'), in;
    bool met = false, fresh = !st.again, over = false, blank = !fresh;   // blank: the model has nothing the hub could go on from
    const auto pause = [&](int ms) {
        pollfd p{s.wake_r, POLLIN, 0};
        if (::poll(&p, 1, ms) == 1) {
            char junk[64];
            (void)!::read(s.wake_r, junk, sizeof junk);
        }
    };
    steady_clock::time_point closing{};   // the tab was closed: until when it is still worth telling the server
    const auto given_up = [&] {
        if (!s.stop.load()) return false;
        if (!met) return true;
        if (closing == steady_clock::time_point{}) closing = steady_clock::now() + minutes(10);
        return steady_clock::now() > closing;
    };
    while (!over && !given_up()) {
        bool never = false;
        const int fd = remote::terminals(s.far_host, never);
        if (fd < 0) {
            if (never && !met) {   // a server that won't carry it: a plain ssh, as everyone has
                std::string typed;
                {
                    std::lock_guard lk(s.out_mu);
                    s.hub.store(false);
                    typed = std::exchange(s.typed, {});
                }
                if (!spawn_ssh(s, s.far_cwd)) break;
                {
                    std::lock_guard lk(s.out_mu);
                    s.out = typed + s.out;
                }
                return read_loop(sp);
            }
            if (!s.away.exchange(met)) wake();
            pause(250);
            continue;
        }
        ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
        std::string hello;
        {
            std::lock_guard lk(s.mu);
            const toe::Extent size = s.model.screen.size();
            // (one that isn't shown yet has no size of its own: what runs there keeps the one it has)
            const bool own = s.want_cols_now.load() > 0 || fresh;
            const int cols = s.want_cols_now.load() > 0 ? s.want_cols_now.load() : own ? size.cols : 0, rows = s.want_rows_now.load() > 0 ? s.want_rows_now.load() : own ? size.rows : 0;
            for (const std::string& f : {s.far_token, blank ? std::string() : std::to_string(s.had), std::to_string(cols), std::to_string(rows), s.far_cwd,
                                         st.cwd, st.program, std::string(fresh ? "1" : "0")})
                put_field(hello, f);
        }
        {
            std::lock_guard lk(s.out_mu);
            s.master = fd;
            s.out.clear();
            s.there_cols = s.there_rows = 0;
            s.frame('A', hello);
        }
        in.clear();
        bool told_end = false;
        for (bool live = true; live && !over;) {
            bool pending;
            {
                std::lock_guard lk(s.out_mu);
                if (s.stop.load() && s.attached && !told_end) {
                    told_end = true;
                    s.frame(s.leaving.load() ? 'q' : 'k', {});
                }
                pending = !s.out.empty();
            }
            pollfd p[2] = {{fd, static_cast<short>(POLLIN | (pending ? POLLOUT : 0)), 0}, {s.wake_r, POLLIN, 0}};
            const int r = ::poll(p, 2, told_end ? 2000 : -1);
            if (r == 0) break;
            if (r < 0 && errno != EINTR) break;
            if (p[1].revents & POLLIN) {
                char junk[64];
                (void)!::read(s.wake_r, junk, sizeof junk);
            }
            if (p[0].revents & POLLOUT) {
                std::lock_guard lk(s.out_mu);
                const ssize_t n = ::write(fd, s.out.data(), s.out.size());
                if (n > 0) s.out.erase(0, static_cast<std::size_t>(n));
            }
            if (p[0].revents & (POLLIN | POLLHUP | POLLERR)) {
                const ssize_t n = ::read(fd, buf.data(), buf.size());
                if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) live = false;
                if (n > 0) in.append(buf.data(), static_cast<std::size_t>(n));
            }
            // what came, in pieces as large as they are ready
            std::size_t at = 0;
            std::string output;
            const auto flush = [&] {
                for (std::string_view rest = output; !rest.empty();) {
                    std::size_t n = rest.size();
                    {
                        std::lock_guard lk(s.mu);
                        s.replaying = s.had < s.replay_ends;
                        if (s.replaying) n = std::min<std::size_t>(n, s.replay_ends - s.had);
                        s.had += n;
                    }
                    fold(s, rest.substr(0, n));
                    rest.remove_prefix(n);
                }
                output.clear();
                bool was;
                {
                    std::lock_guard lk(s.mu);
                    was = std::exchange(s.replaying, s.had < s.replay_ends) && !s.replaying;
                }
                if (was) wake();   // (its size here can be told now)
            };
            while (in.size() - at >= 5 && in.size() - at - 5 >= u32_at(in, at + 1)) {
                const char kind = in[at];
                const std::string_view body = std::string_view(in).substr(at + 5, u32_at(in, at + 1));
                at += 5 + body.size();
                if (kind == 'o') { output += body; continue; }
                flush();
                const auto f = fields_of(body);
                if (kind == 'S' && f.size() >= 6) {
                    const auto from = number<std::uint64_t>(f[0]);
                    bool again;
                    {
                        std::lock_guard lk(s.mu);
                        again = (blank && !fresh) || (met && s.had != from);
                        s.had = from;
                        s.replay_ends = number<std::uint64_t>(f[1]);
                        s.replaying = again;
                        if (again) toe::term::resize(s.model, toe::Extent{std::max(2, number<int>(f[3])), std::max(1, number<int>(f[4]))});
                    }
                    if (again) fold(s, "\x1b" "c\x1b[3J" + f[5]);
                    {
                        std::lock_guard lk(s.mu);
                        s.replaying = s.had < s.replay_ends;
                    }
                    blank = fresh = false;
                    std::lock_guard lk(s.out_mu);
                    const auto got = number<std::uint64_t>(f[2]);
                    if (met && got > s.typed_at) s.typed.erase(0, std::min<std::size_t>(s.typed.size(), got - s.typed_at));
                    met = true;
                    s.typed_at = got;
                    s.attached = true;
                    // (its size may have changed since it was asked for)
                    if (const int cols = s.want_cols_now.load(), rows = s.want_rows_now.load(); cols > 0 && rows > 0) s.tell_size(cols, rows);
                    if (!s.typed.empty()) s.frame('i', s.typed);
                    if (s.away.exchange(false)) wake();
                } else if (kind == 'p' && !f.empty()) {
                    std::lock_guard lk(s.out_mu);
                    const auto got = number<std::uint64_t>(f[0]);
                    if (got > s.typed_at) s.typed.erase(0, std::min<std::size_t>(s.typed.size(), got - s.typed_at)), s.typed_at = got;
                    s.frame('P', {});
                } else if (kind == 'e' && f.size() >= 3) {
                    std::lock_guard lk(s.mu);
                    s.edits.push_back({s.name, f[0], f[1] == "1", {f.begin() + 3, f.end()}});
                    wake();
                } else if (kind == 'x') over = true;
                else if (kind == 'n') {   // the server was started again, say: what ran there is gone, and a new shell takes its place
                    if (st.again && !met) { over = true; break; }
                    fold(s, "\x1b[?1049l\x1b[?1000l\x1b[?1002l\x1b[?1003l\x1b[?2004l\x1b[?25h\x1b[<9u\x1b[0m\r\n\x1b[2m"
                            "What ran here ended: " + std::string(remote::host_label(s.far_host)) + " was restarted. This is a new shell.\x1b[0m\r\n\r\n");
                    std::lock_guard lk(s.mu);
                    s.had = s.replay_ends = 0;
                    s.far_front.clear();
                    std::lock_guard out(s.out_mu);
                    s.typed.clear();
                    s.typed_at = 0;
                    fresh = true;
                    live = false;
                }
            }
            flush();
            in.erase(0, at);
        }
        {
            std::lock_guard lk(s.out_mu);
            s.master = -1;
            s.attached = false;
            s.out.clear();
        }
        ::close(fd);
        if (told_end) break;
    }
    s.dead.store(true);
    wake();
}

} // namespace

bool available() noexcept { return true; }

bool start(const Start& st) {
    if (find(st.name)) return true;
    auto s = std::make_shared<Session>(st, 80, 24);
    apply_scheme(s->model.screen, g_scheme);
    int pipefd[2];
    if (::pipe(pipefd) != 0) return false;
    s->wake_r = pipefd[0];
    s->wake_w = pipefd[1];
    for (const int fd : pipefd) {
        ::fcntl(fd, F_SETFD, FD_CLOEXEC);
        ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
    }
    if (const auto far = eemacs::core::remote::place(st.cwd)) {
        static std::atomic<unsigned> count{0};
        if (eemacs::core::remote::ssh_command(far->host).empty()) return false;
        s->far_host = far->host;
        s->far_token = !st.token.empty() ? st.token
                                         : std::to_string(::getpid()) + "." + std::to_string(++count) + "." +
                                               std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
        s->far_cwd = far->path;
        s->hub.store(true);
        g_sessions.emplace(st.name, s);
        Start there = st;
        there.cwd = far->path;
        there.program.clear();   // (the shell chosen here is one of this computer's)
        std::thread([s, there] { far_loop(s, there); }).detach();
        return true;
    }
    std::string program = st.program;
    if (program.empty())
        if (const char* e = std::getenv("SHELL"); e && *e) program = e;
    if (program.empty()) program = "/bin/sh";
    std::string arg0 = program.substr(program.rfind('/') == std::string::npos ? 0 : program.rfind('/') + 1);
#if defined(__APPLE__)
    arg0 = "-" + arg0;   // a Mac's terminal runs a login shell
#endif
    if (!spawn(*s, program, {arg0}, st.cwd)) return false;
    g_sessions.emplace(st.name, s);
    std::thread([s] { read_loop(s); }).detach();
    return true;
}

void end(std::string_view name, bool leave) {
    const auto it = g_sessions.find(name);
    if (it == g_sessions.end()) return;
    it->second->leaving.store(leave);
    it->second->stop.store(true);
    it->second->poke();
    g_sessions.erase(it);
}

void leave_all() {
    std::vector<std::shared_ptr<Session>> far;
    for (auto& [name, s] : g_sessions) {
        s->leaving.store(true);
        s->stop.store(true);
        s->poke();
        if (s->hub.load() && !s->away.load()) far.push_back(s);
    }
    g_sessions.clear();
    // (what runs on a server stays: a shell with nothing in it is told to go, and has a moment to hear it)
    for (int i = 0; i < 30 && std::ranges::any_of(far, [](const auto& s) { return !s->dead.load(); }); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

void edited(std::string_view name, std::string_view id) {
    if (Session* s = find(name); s && s->hub.load()) {
        std::lock_guard lk(s->out_mu);
        if (s->attached) s->frame('d', id);
    }
}

void end_all() {
    for (auto& [name, s] : g_sessions) {
        s->stop.store(true);
        s->poke();
    }
    g_sessions.clear();
}

bool has(std::string_view name) noexcept { return find(name) != nullptr; }

void on_wake(std::function<void()> w) {
    std::lock_guard lk(g_wake_mu);
    g_wake = std::move(w);
    g_woken.store(false);
}

const mayag::dsl::TermGrid* grid(std::string_view name) {
    Session* s = find(name);
    if (!s) return nullptr;
    Session::Lock lk(*s);
    sync(*s);
    return &s->grid;
}

void want_size(std::string_view name, int cols, int rows) {
    Session* s = find(name);
    if (!s || cols < 2 || rows < 1) return;
    if (s->want_cols == cols && s->want_rows == rows) return;
    s->want_cols = cols;
    s->want_rows = rows;
    s->want_cols_now.store(cols);
    s->want_rows_now.store(rows);
    wake();
}

Asked settle() {
    Asked a;
    g_woken.store(false);
    for (auto& [name, sp] : g_sessions) {
        Session& s = *sp;
        if (s.dead.load() && !std::exchange(s.ended_told, true)) a.ended.push_back(name);
        if (!s.far_host.empty()) ask_far(sp);
        Session::Lock lk(s);
        const toe::Extent size = s.model.screen.size();
        if (s.want_cols > 0 && s.hub.load() && !s.dead.load()) {
            std::lock_guard out(s.out_mu);
            s.tell_size(s.want_cols, s.want_rows);
        }
        if (s.want_cols > 0 && (size.cols != s.want_cols || size.rows != s.want_rows) && !s.dead.load() && !s.replaying) {
            toe::term::resize(s.model, toe::Extent{s.want_cols, s.want_rows});
            if (!s.hub.load()) {
                winsize ws{};
                ws.ws_col = static_cast<unsigned short>(s.want_cols);
                ws.ws_row = static_cast<unsigned short>(s.want_rows);
                ::ioctl(s.master, TIOCSWINSZ, &ws);
            }
            s.seq.fetch_add(1, std::memory_order_relaxed);
        }
        for (auto& e : std::exchange(s.edits, {})) a.edits.push_back(std::move(e));
        if (s.clipboard) a.clipboard = std::exchange(s.clipboard, std::nullopt);
        for (auto& n : std::exchange(s.notices, {})) a.notices.push_back(std::move(n));
        s.running = running_now(s);
    }
    return a;
}

void set_scheme(const Scheme& sc) {
    if (sc == g_scheme) return;
    g_scheme = sc;
    ++g_scheme_gen;
    for (auto& [name, s] : g_sessions) {
        Session::Lock lk(*s);
        apply_scheme(s->model.screen, sc);
    }
}

void set_cursor(int shape) {
    if (shape == g_cursor) return;
    g_cursor = shape;
    ++g_scheme_gen;   // every terminal is read again
}

bool key(std::string_view name, const eemacs::core::Key& k) {
    Session* s = find(name);
    if (!s) return false;
    toe::KeyEvent ev;
    ev.mods = toe::Modifiers{.ctrl = k.ctrl, .alt = k.meta || k.alt, .shift = k.shift, .super = k.super};
    if (!k.name.empty()) {
        using S = toe::SpecialKey;
        static constexpr std::pair<std::string_view, S> kNamed[] = {
            {"return", S::Enter}, {"tab", S::Tab}, {"backtab", S::Tab}, {"backspace", S::Backspace}, {"delete", S::Delete},
            {"insert", S::Insert}, {"escape", S::Escape}, {"left", S::Left}, {"right", S::Right}, {"up", S::Up}, {"down", S::Down},
            {"home", S::Home}, {"end", S::End}, {"prior", S::PageUp}, {"next", S::PageDown},
            {"f1", S::F1}, {"f2", S::F2}, {"f3", S::F3}, {"f4", S::F4}, {"f5", S::F5}, {"f6", S::F6},
            {"f7", S::F7}, {"f8", S::F8}, {"f9", S::F9}, {"f10", S::F10}, {"f11", S::F11}, {"f12", S::F12},
        };
        const auto it = std::ranges::find(kNamed, std::string_view(k.name), &std::pair<std::string_view, S>::first);
        if (it == std::end(kNamed)) return false;
        ev.key = it->second;
        if (k.name == "backtab") ev.mods.shift = true;
    } else if (k.ch != 0) {
        toe::TextInput t;
        put_utf8(t.utf8, k.ch);
        ev.key = std::move(t);
        const char32_t lower = k.ch >= U'A' && k.ch <= U'Z' ? k.ch + 32 : k.ch;
        ev.code = lower;
        if (lower != k.ch) { ev.shifted = k.ch; ev.mods.shift = true; }
    } else
        return false;
    Session::Lock lk(*s);
    to_bottom(*s);
    s->model.screen.selection_clear();
    // Shift+Enter is a new line to an agent or a REPL. One that asked for the
    // kitty keyboard is told the key; to the others it is Alt+Enter, what
    // terminals are set up to send for it. (Not to a full-screen program, where
    // it would be Escape, nor a shell: there it runs the line, as Enter does.)
    if (k.name == "return" && k.shift && !k.ctrl && !ev.mods.alt && s->model.screen.kitty_keyboard_flags() == 0 && inline_now(*s)) {
        s->send("\x1b\r");
        return true;
    }
    send_key(*s, ev);
    return true;
}

void text(std::string_view name, std::string_view utf8) {
    Session* s = find(name);
    if (!s || utf8.empty()) return;
    Session::Lock lk(*s);
    to_bottom(*s);
    s->model.screen.selection_clear();
    if (s->model.screen.kitty_keyboard_flags() != 0 && utf8.size() <= 8) {
        toe::KeyEvent ev;
        ev.key = toe::TextInput{std::string(utf8)};
        send_key(*s, ev);
    } else
        s->send(utf8);
}

void raw(std::string_view name, std::string_view bytes) {
    Session* s = find(name);
    if (!s) return;
    Session::Lock lk(*s);
    to_bottom(*s);
    {   // a command for a shell only just started: typed at its prompt, not echoed before it too
        std::lock_guard out(s->out_mu);
        if (s->seq.load(std::memory_order_relaxed) == 1) {
            s->early.append(bytes);
            return;
        }
    }
    s->send(bytes);
}

void paste(std::string_view name, std::string_view text_) {
    Session* s = find(name);
    if (!s || text_.empty()) return;
    std::string body;
    body.reserve(text_.size());
    for (std::size_t i = 0; i < text_.size(); ++i) {
        const char ch = text_[i];
        if (ch == '\r' && i + 1 < text_.size() && text_[i + 1] == '\n') continue;   // CRLF: one Return
        if (ch == '\x1b') continue;   // pasted text never ends the paste, or is a key
        body += ch == '\n' ? '\r' : ch;
    }
    Session::Lock lk(*s);
    to_bottom(*s);
    if (s->model.screen.bracketed_paste()) s->send("\x1b[200~" + body + "\x1b[201~");
    else s->send(body);
}

void focus(std::string_view name, bool focused) {
    Session* s = find(name);
    if (!s) return;
    Session::Lock lk(*s);
    s->send(s->model.screen.report_focus(focused));
}

bool press(std::string_view name, int row, int col, int button, int count, Mods mods) {
    Session* s = find(name);
    if (!s) return false;
    Session::Lock lk(*s);
    Screen& sc = s->model.screen;
    if (sc.mouse_mode() != Screen::MouseMode::off && !mods.shift) {   // Shift: the terminal's own, as in xterm
        s->held = button;
        report_mouse(*s, button | mod_bits(mods), row, col, false);
        return true;
    }
    if (button != 0) return false;
    const auto at = abs_at(sc, row, col);
    s->clicked = false;
    if (mods.shift && sc.has_selection()) sc.selection_extend(at);
    else if (count >= 3) sc.selection_line(at);
    else if (count == 2) sc.selection_word(at);
    else {
        sc.selection_begin(at, mods.alt ? Screen::SelectMode::block : Screen::SelectMode::character);
        s->clicked = true;
    }
    return false;
}

void drag(std::string_view name, int row, int col) {
    Session* s = find(name);
    if (!s) return;
    Session::Lock lk(*s);
    Screen& sc = s->model.screen;
    if (s->held >= 0) {
        report_mouse(*s, s->held | 32, row, col, false);
        return;
    }
    s->clicked = false;
    sc.selection_extend(abs_at(sc, row, col));
}

void release(std::string_view name, int row, int col, int button) {
    Session* s = find(name);
    if (!s) return;
    Session::Lock lk(*s);
    if (s->held >= 0) {
        report_mouse(*s, std::exchange(s->held, -1), row, col, true);
        return;
    }
    (void)button;
    if (std::exchange(s->clicked, false)) s->model.screen.selection_clear();   // a click selects nothing
}

void wheel(std::string_view name, int row, int col, int rows, Mods mods) {
    Session* s = find(name);
    if (!s || rows == 0) return;
    Session::Lock lk(*s);
    Screen& sc = s->model.screen;
    const int n = std::abs(rows);
    if (sc.mouse_mode() != Screen::MouseMode::off && !mods.shift) {
        for (int i = 0; i < n; ++i) report_mouse(*s, (rows > 0 ? 64 : 65) | mod_bits(mods), row, col, false);
    } else if (sc.on_alt_screen()) {   // a pager, an editor: the wheel moves its lines
        toe::KeyEvent ev;
        ev.key = rows > 0 ? toe::SpecialKey::Up : toe::SpecialKey::Down;
        for (int i = 0; i < n; ++i) send_key(*s, ev);
    } else
        sc.scroll(rows);
}

void scroll(std::string_view name, int rows) {
    Session* s = find(name);
    if (!s) return;
    Session::Lock lk(*s);
    s->model.screen.scroll(rows);
}
void scroll_pages(std::string_view name, int pages) {
    Session* s = find(name);
    if (!s) return;
    Session::Lock lk(*s);
    s->model.screen.scroll(pages * std::max(1, s->model.screen.size().rows - 1));
}
void scroll_to(std::string_view name, bool top) {
    Session* s = find(name);
    if (!s) return;
    Session::Lock lk(*s);
    if (top) s->model.screen.scroll(s->model.screen.history_rows());
    else s->model.screen.scroll_to_bottom();
}

bool has_selection(std::string_view name) {
    Session* s = find(name);
    if (!s) return false;
    Session::Lock lk(*s);
    return s->model.screen.has_selection() && !s->model.screen.selected_text().empty();
}
std::string selection(std::string_view name) {
    Session* s = find(name);
    if (!s) return {};
    Session::Lock lk(*s);
    return s->model.screen.has_selection() ? s->model.screen.selected_text() : std::string();
}
void select_all(std::string_view name) {
    Session* s = find(name);
    if (!s) return;
    Session::Lock lk(*s);
    Screen& sc = s->model.screen;
    const toe::Extent size = sc.size();
    sc.selection_begin({0, 0}, Screen::SelectMode::character);
    sc.selection_extend({static_cast<std::int64_t>(sc.history_rows()) + size.rows - 1, size.cols - 1});
}
void clear_selection(std::string_view name) {
    Session* s = find(name);
    if (!s) return;
    Session::Lock lk(*s);
    s->model.screen.selection_clear();
}

void clear(std::string_view name) {
    Session* s = find(name);
    if (!s) return;
    Session::Lock lk(*s);
    // what scrolled away, and the screen: then the shell draws its prompt again
    (void)toe::term::feed_output(s->model, "\x1b[H\x1b[2J\x1b[3J");
    s->seq.fetch_add(1, std::memory_order_relaxed);
    s->send("\x0c");
}

Depth depth(std::string_view name) {
    Session* s = find(name);
    if (!s) return {};
    Session::Lock lk(*s);
    const Screen& sc = s->model.screen;
    return {sc.history_rows(), sc.scroll_offset(), sc.size().rows, sc.on_alt_screen()};
}

std::string cwd(std::string_view name) {
    Session* s = find(name);
    if (!s) return {};
    Session::Lock lk(*s);
    if (!s->far_host.empty()) return eemacs::core::remote::name(s->far_host, s->far_cwd);
#if defined(__linux__)
    // the program's own word for it: not every shell says where it is
    if (const pid_t fg = s->dead.load() ? 0 : ::tcgetpgrp(s->master); fg > 0) {
        char at[4096];
        const std::string link = "/proc/" + std::to_string(fg) + "/cwd";
        if (const ssize_t n = ::readlink(link.c_str(), at, sizeof at); n > 0 && at[0] == '/') return std::string(at, static_cast<std::size_t>(n));
    }
#endif
    std::string_view d = s->model.working_dir;
    if (d.starts_with("file://")) {   // file://host/path
        d.remove_prefix(7);
        const auto slash = d.find('/');
        d = slash == std::string_view::npos ? std::string_view() : d.substr(slash);
    }
    return d.empty() ? s->started_in : std::string(d);
}

std::string host(std::string_view name) {
    Session* s = find(name);
    return s ? s->far_host : std::string();
}

bool takes_mouse(std::string_view name) {
    Session* s = find(name);
    if (!s) return false;
    Session::Lock lk(*s);
    return s->model.screen.mouse_mode() != Screen::MouseMode::off;
}

Running running(std::string_view name) {
    const Session* s = find(name);
    return s ? s->running : Running{};
}

bool inline_program(std::string_view name) {
    Session* s = find(name);
    if (!s) return false;
    Session::Lock lk(*s);
    return inline_now(*s);
}

Colours colours(std::string_view name) {
    Session* s = find(name);
    if (!s) return {g_scheme.fg, g_scheme.bg, g_scheme.cursor};
    return {s->fg, s->bg, s->cursor};
}

Found find(std::string_view name, std::string_view query, bool match_case) {
    Session* s = find(name);
    if (!s) return {};
    Session::Lock lk(*s);
    Screen& sc = s->model.screen;
    if (query.empty()) { sc.search_clear(); return {}; }
    const auto n = sc.search(query, match_case);
    return {static_cast<int>(sc.search_current()), static_cast<int>(n)};
}
Found find_step(std::string_view name, bool forward) {
    Session* s = find(name);
    if (!s) return {};
    Session::Lock lk(*s);
    Screen& sc = s->model.screen;
    if (forward) sc.search_next(); else sc.search_prev();
    return {static_cast<int>(sc.search_current()), static_cast<int>(sc.search_count())};
}
void find_end(std::string_view name) {
    Session* s = find(name);
    if (!s) return;
    Session::Lock lk(*s);
    s->model.screen.search_clear();
}

std::string token_at(std::string_view name, int row, int col) {
    Session* s = find(name);
    if (!s) return {};
    Session::Lock lk(*s);
    const Screen& sc = s->model.screen;
    const toe::Extent size = sc.size();
    if (row < 0 || row >= size.rows || col < 0 || col >= size.cols) return {};
    if (const std::string_view link = sc.link_at(row, col); !link.empty()) return std::string(link);
    const auto cells = sc.row(toe::Row{row});
    // a word ends at a blank or at what wraps one: quotes, brackets
    const auto breaks = [&](int c) {
        if (c < 0 || static_cast<std::size_t>(c) >= cells.size()) return true;
        const char32_t cp = cells[static_cast<std::size_t>(c)].cp;
        return cp <= U' ' || cp == U'"' || cp == U'\'' || cp == U'`' || cp == U'(' || cp == U')' || cp == U'[' || cp == U']' ||
               cp == U'<' || cp == U'>' || cp == U'{' || cp == U'}' || cp == U'|' || cp == 0x2502;
    };
    if (breaks(col)) return {};
    int from = col, to = col;
    while (!breaks(from - 1)) --from;
    while (!breaks(to + 1)) ++to;
    std::string out;
    for (int c = from; c <= to; ++c)
        if (const auto& cell = cells[static_cast<std::size_t>(c)]; cell.width != 0) put_utf8(out, cell.cp);
    while (!out.empty() && (out.back() == '.' || out.back() == ',' || out.back() == ';' || out.back() == ':')) out.pop_back();
    return out;
}

#else   // no pty here: the panel's terminals stay Lisp's

bool available() noexcept { return false; }
bool start(const Start&) { return false; }
void end(std::string_view, bool) {}
void end_all() {}
void leave_all() {}
void edited(std::string_view, std::string_view) {}
bool has(std::string_view) noexcept { return false; }
void on_wake(std::function<void()>) {}
std::string host(std::string_view) { return {}; }
const mayag::dsl::TermGrid* grid(std::string_view) { return nullptr; }
void want_size(std::string_view, int, int) {}
Asked settle() { return {}; }
void set_scheme(const Scheme&) {}
void set_cursor(int) {}
bool key(std::string_view, const eemacs::core::Key&) { return false; }
void text(std::string_view, std::string_view) {}
void raw(std::string_view, std::string_view) {}
void paste(std::string_view, std::string_view) {}
void focus(std::string_view, bool) {}
bool press(std::string_view, int, int, int, int, Mods) { return false; }
void drag(std::string_view, int, int) {}
void release(std::string_view, int, int, int) {}
void wheel(std::string_view, int, int, int, Mods) {}
void scroll(std::string_view, int) {}
void scroll_pages(std::string_view, int) {}
void scroll_to(std::string_view, bool) {}
bool has_selection(std::string_view) { return false; }
std::string selection(std::string_view) { return {}; }
void select_all(std::string_view) {}
void clear_selection(std::string_view) {}
void clear(std::string_view) {}
Depth depth(std::string_view) { return {}; }
std::string cwd(std::string_view) { return {}; }
bool takes_mouse(std::string_view) { return false; }
Running running(std::string_view) { return {}; }
bool inline_program(std::string_view) { return false; }
Colours colours(std::string_view) { return {}; }
Found find(std::string_view, std::string_view, bool) { return {}; }
Found find_step(std::string_view, bool) { return {}; }
void find_end(std::string_view) {}
std::string token_at(std::string_view, int, int) { return {}; }

#endif

} // namespace eemacs::app::shell
