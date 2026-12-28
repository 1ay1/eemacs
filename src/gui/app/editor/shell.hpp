#pragma once
// eemacs::app — the terminal panel's shells, run natively.
//
// A beginner's terminal is a real one: each tab is a program on a pty, its
// output folded into a grid by toe (the terminal library) on a thread of its
// own and drawn by mayag's terminal view, a row at a time, only where it
// changed. Keys go straight to the program: nothing waits for Lisp, which
// only owns the panel (its window, its tabs, which one shows).
//
// Emacs Mode keeps term.el (its terminal is a buffer, with a buffer's keys).

#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/core/engine_view.hpp>

namespace mayag::dsl {
struct TermGrid;
}

namespace eemacs::app::shell {

/// Set by the real program only: a test's terminal stays Lisp's (no ptys,
/// no threads, the same text every run).
inline std::atomic<bool> g_allowed{false};

/// The colours programs draw in: text, ground, cursor, selection and the 16
/// ANSI slots (0xRRGGBB), from the window's theme.
struct Scheme {
    std::uint32_t fg = 0xC0CAF5, bg = 0x1A1B26, cursor = 0xC0CAF5, selection = 0x33467C;
    std::uint32_t ansi[16]{};
    friend bool operator==(const Scheme&, const Scheme&) = default;
};

struct Start {
    std::string name;      ///< the panel's name for it ("*Terminal*"): its key everywhere here
    std::string cwd;       ///< where it starts (the project)
    std::string program;   ///< "": $SHELL, else /bin/sh
    int         scrollback = 10000;
    std::string token;     ///< what a server's is called there, to be gone back to ("": a name is made up)
    bool        again = false;   ///< ... which this is: it still runs there
};

/// Can this build run one (a pty to open)?
[[nodiscard]] bool available() noexcept;
/// Start `s.name`'s program unless it runs already. False if it couldn't.
bool start(const Start& s);
/// End it: its program hears the hang-up a closed window sends. `leave`: one that runs on a server goes on there.
void end(std::string_view name, bool leave = false);
void end_all();
/// The window closes for good: every terminal here ends, and so do a server's shells with nothing in
/// them. A program that runs on a server goes on, for the next window to come back to.
void leave_all();
/// The file(s) `eemacs --wait` asked for (Asked::Edit) are done with.
void edited(std::string_view name, std::string_view id);
/// Is there one by this name (its program may have just ended)?
[[nodiscard]] bool has(std::string_view name) noexcept;

/// Called from any thread when a terminal has something new to show, its
/// program ended, or a size it was asked for waits to be applied.
void on_wake(std::function<void()> wake);

// ── from here on: the UI thread only ───────────────────────────────────

/// What to draw for `name`, brought up to date with its program's output
/// (only rows that changed are read again). Null: no such terminal. The
/// grid lives as long as the terminal does.
[[nodiscard]] const mayag::dsl::TermGrid* grid(std::string_view name);
/// The server its shell runs on ("": this computer).
[[nodiscard]] std::string host(std::string_view name);
/// The window has room for this many cells: applied by settle().
void want_size(std::string_view name, int cols, int rows);
/// Apply the sizes asked for, and collect what the programs asked of the
/// window since the last call.
struct Asked {
    std::vector<std::string>   ended;      ///< terminals whose program ended
    std::optional<std::string> clipboard;  ///< a program set the clipboard (OSC 52)
    /// A program wants the person: it rang the bell (no title), or sent a
    /// notification (OSC 9, 777, 99).
    struct Notice { std::string name, title, body; bool only_away = false; };
    std::vector<Notice>        notices;
    /// `eemacs FILE` was run in a server's terminal: FILE, LINE or "", ... to open here. It waits for `edited`.
    struct Edit { std::string name, id; bool wait = false; std::vector<std::string> files; };
    std::vector<Edit>          edits;
};
[[nodiscard]] Asked settle();
void set_scheme(const Scheme& s);
/// The cursor a terminal draws until its program asks for another: 0 block, 1 bar, 2 underline.
void set_cursor(int shape);

/// A key with a name or a modifier (what Lisp would get as a Key). False:
/// nothing to send for it.
bool key(std::string_view name, const eemacs::core::Key& k);
void text(std::string_view name, std::string_view utf8);
/// Bytes as they are (a control character a command sends).
void raw(std::string_view name, std::string_view bytes);
void paste(std::string_view name, std::string_view text);
void focus(std::string_view name, bool focused);

/// The mouse, in cells of the visible grid. `button` 0 left, 1 middle,
/// 2 right. True when the program took it (it asked to hear the mouse).
struct Mods { bool shift = false, ctrl = false, alt = false; };
bool press(std::string_view name, int row, int col, int button, int count, Mods mods);
void drag(std::string_view name, int row, int col);
void release(std::string_view name, int row, int col, int button);
/// The wheel, `rows` up (+) or down (-): the program's when it asked for
/// the mouse or runs full-screen, else the scrollback.
void wheel(std::string_view name, int row, int col, int rows, Mods mods);
void scroll(std::string_view name, int rows);   ///< the scrollback, + into history
void scroll_pages(std::string_view name, int pages);
void scroll_to(std::string_view name, bool top);

[[nodiscard]] bool        has_selection(std::string_view name);
[[nodiscard]] std::string selection(std::string_view name);   ///< "" when none
void select_all(std::string_view name);
void clear_selection(std::string_view name);
/// Forget what scrolled away and ask the shell for a fresh screen.
void clear(std::string_view name);
/// History rows above the screen, how far up the view is (0: at the bottom),
/// and whether a full-screen program has the screen (it has no history).
struct Depth { int history = 0, offset = 0, rows = 0; bool fullscreen = false; };
[[nodiscard]] Depth depth(std::string_view name);
/// The directory what runs in it is in (on Linux the process's own; else the one its shell says, OSC 7), else where it started.
[[nodiscard]] std::string cwd(std::string_view name);
/// Does the program on screen take the mouse / run full-screen?
[[nodiscard]] bool takes_mouse(std::string_view name);
/// What is running in it, for its tab: the program's own title, else its
/// name; "" at the shell's prompt. As of the last settle().
struct Running { std::string label; bool busy = false; };
[[nodiscard]] Running running(std::string_view name);
/// A program is at the prompt's place and draws in line with what was printed
/// (an agent, a REPL): not the shell, nor one that has the whole screen.
[[nodiscard]] bool inline_program(std::string_view name);
/// Its text, ground and cursor colours as last drawn (grid()): the theme's,
/// unless its program set its own (OSC 10/11/12).
struct Colours { std::uint32_t fg = 0, bg = 0, cursor = 0; };
[[nodiscard]] Colours colours(std::string_view name);

/// Search what is on screen and what scrolled away; the view goes to the
/// match. `current` counts from 1 (0: none).
struct Found { int current = 0, total = 0; };
Found find(std::string_view name, std::string_view query, bool match_case);
Found find_step(std::string_view name, bool forward);
void find_end(std::string_view name);
/// What a Ctrl+click on a cell would open: the link a program put there
/// (OSC 8), else the word around it (a path, "file.py:12", a URL). "" on blank.
[[nodiscard]] std::string token_at(std::string_view name, int row, int col);

} // namespace eemacs::app::shell
