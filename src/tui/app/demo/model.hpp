#pragma once
// demo — a model + reducer that exercises every eemacs::tui widget.
//
// This is NOT the editor. It is the UI's test bench: sample buffers, a
// window tree, menus, the minibuffer with vertico-style completion, corfu,
// which-key, a magit-style transient, themes, and full mouse handling, so
// every widget can be seen and poked. The real editor core will replace
// the reducer; the widgets stay as they are.

#include <chrono>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <maya/host/effects.hpp>
#include <maya/runtime.hpp>
#include <maya/terminal/input.hpp>

#include <eemacs/core/commands.hpp>
#include <eemacs/core/config.hpp>
#include <eemacs/core/edit.hpp>
#include <eemacs/core/problems.hpp>
#include <eemacs/core/settings.hpp>
#include <eemacs/core/tabs.hpp>
#include <eemacs/core/undo.hpp>
#include <eemacs/tui/tui.hpp>

namespace demo {

using namespace eemacs::tui;
using eemacs::core::Profile;

struct Buffer {
    BufferInfo              info;
    std::shared_ptr<const Text> text;
    std::vector<FringeAt>   fringe;
    Overlays                decorations;   // search matches: shared, line-indexed (copying is a pointer)
    std::vector<Diagnostic> diagnostics;
    std::vector<ScrollMark> scroll_marks;
    Pos                     point{};
    /// Lines changed since the last commit and what they were (the gutter's
    /// change marks are drawn from this, so they follow edits).
    std::vector<eemacs::core::LineState> changes;
    /// The sample problems' lines (parallel to sample_problems; -1 = gone).
    std::vector<int>        problem_lines;
};

/// What the minibuffer is reading.
enum class Reading : std::uint8_t { command, buffer, theme, file, problem };   // order = eemacs::core::PaletteFor

struct MinibufferState {
    Reading     reading = Reading::command;
    std::string input;
    int         cursor = 0;
    int         selected = 0;
    int         offset = 0;
};

/// Exactly one transient surface is up at a time (besides menus).
namespace overlay {
struct None {};
struct WhichKey { std::string prefix; };
struct Magit {};
struct Corfu { WindowId window; int selected = 0; int offset = 0; };
struct Context { Cell at; int selected = -1; };
struct TreeMenu { Cell at; int row = 0; int selected = -1; };   // right-click on a project-panel row
struct ChangeMenu { Cell at; WindowId window; int line = 0; int selected = -1; };   // right-click on a gutter change mark
struct Help { Cell at; std::string title; std::vector<std::string> body; };
struct Onboarding { int selected = 0; };   // first run: "I'm new" / "I know Emacs"
struct QuitPrompt { int selected = 0; };   // quitting with unsaved edits: "Keep editing" / "Quit without saving"
} // namespace overlay
using Overlay = std::variant<overlay::None, overlay::WhichKey, overlay::Magit, overlay::Corfu,
                             overlay::Context, overlay::TreeMenu, overlay::ChangeMenu, overlay::Help, overlay::Onboarding,
                             overlay::QuitPrompt>;

/// Captured-drag bookkeeping (what the press grabbed).
namespace grab {
struct None {};
struct Select { WindowId window; Pos anchor; Range word; int count; };
struct Seam { SplitId split; int index; Axis axis; int last; };   // last = last pointer coord
struct Thumb { WindowId window; };
} // namespace grab
using Grab = std::variant<grab::None, grab::Select, grab::Seam, grab::Thumb>;

/// A word in code the pointer rests on, and the cell its card hangs from.
struct HoverTarget {
    WindowId window{};
    int      line = 0, beg = 0, end = 0;   // the word: line, [beg, end) code-point columns
    Cell     at{};                          // screen cell of the word's first character
    bool     gutter = false;                // a change mark in the gutter, not a word
    friend bool operator==(const HoverTarget& a, const HoverTarget& b) {
        return a.window == b.window && a.line == b.line && a.beg == b.beg && a.gutter == b.gutter;
    }
};

struct Model {
    std::vector<Buffer>      buffers;
    WindowTree               tree;
    WindowId                 selected{1};
    std::uint16_t            next_window = 10;
    std::uint16_t            next_split = 10;

    /// Edits (reverted hunks), for C-/ and C-?: the whole buffer before and after.
    eemacs::core::UndoHistory<Buffer> undo;
    std::optional<eemacs::core::EditRun> edit_run;   // the keystrokes the last undo step holds
    eemacs::core::Tabs       tabs;   // workspace tabs (tab-bar-mode): names + current
    /// Each tab's window layout, keyed by Tabs::ids; the current tab's lives in `tree`.
    struct TabLayout { WindowTree tree; WindowId selected{1}; };
    std::map<int, TabLayout> tab_layouts;
    int                      shown_tab = 0;   // the tab id whose layout is in `tree`

    std::optional<MenuId>    open_menu;
    std::optional<int>       menu_sel;
    Overlay                  overlay = overlay::None{};
    std::optional<MinibufferState> minibuffer;
    EchoState                echo = echo::Message{echo::Severity::hint,
        "Welcome to eemacs \u2014 everything is clickable. M-x for commands, C-x for which-key, F10 for menus."};
    std::string              keys;            // pending prefix ("C-x-")
    std::vector<bool>        magit_args{true, false, false};

    Pointer                  pointer;
    Shape                    shape = Shape::default_;
    Grab                     grab = grab::None{};
    std::size_t              theme = 0;
    bool                     macro = false;
    eemacs::core::Profile    profile = eemacs::core::Profile::beginner;
    /// Settings init.el sets (scanned at launch): the Settings page locks them.
    std::map<eemacs::core::Setting, eemacs::core::InitSetting> locks;
    bool                     sidebar = true;    // project panel (beginners: on)
    /// The frame-wide settings (per-pane ones live on each Window's Display).
    /// Each is the index of its option in core's settings table.
    struct Prefs {
        bool menu_bar = true;
        int  workspace_tabs = 0;   // automatic / always / never
        int  status_bar = 0;       // one status bar / a mode line per pane
        int  hover_cards = 2;      // off / quick / normal / slow
        bool which_key = true;
        int  fill_width = 1;       // 72 / 80 / 100 / 120
        int  panel_width = 1;      // narrow / medium / wide
    } prefs;
    std::map<eemacs::core::Setting, int> lisp_prefs;   // the settings that are Lisp's alone (SettingInfo::lisp)
    int                      settings_tab = 0;   // the Settings page's open tab
    std::vector<bool>        tree_open;         // per project node: expanded
    int                      sidebar_top = 0;   // first visible row (wheel scrolls)
    /// Filtering the project panel (C-x p /, or click its ⌕): the query, whether
    /// keys go to it, and the keyboard row (an index into the filtered rows).
    struct TreeFilterState { std::string query; bool typing = true; int cursor = 0; };
    std::optional<TreeFilterState> tree_filter;
    int                      page_top = 0;      // Settings page scroll (the wheel)
    // hover cards: the pointer rests on a word → after a short delay, a card
    std::optional<HoverTarget> hover;           // the card on screen
    std::optional<HoverTarget> hover_pending;   // waiting out the delay
    std::uint32_t              hover_seq = 0;   // the latest delay's id (older timers are stale)
};

struct Key       { maya::KeyEvent ev; };
struct Paste     { std::string text; };   // a terminal paste, or the clipboard's reply to Paste
struct Mouse     { maya::MouseEvent ev; };
struct HoverFire { std::uint32_t seq; };   // a hover delay ran out
struct Quit      {};
using Msg = std::variant<Key, Mouse, HoverFire, Quit, Paste>;
using Cmd = maya::terminal_cmd<Msg>;

[[nodiscard]] Model initial_model();
[[nodiscard]] Cmd   update(Model& m, Key k);
[[nodiscard]] Cmd   update(Model& m, Mouse mo);
[[nodiscard]] Cmd   update(Model& m, HoverFire h);
[[nodiscard]] Cmd   update(Model& m, const Paste& p);
/// The card for a hover target (eldoc), or nothing for words the preview doesn't know.
[[nodiscard]] std::optional<Tooltip> hover_card(const Model& m, const HoverTarget& h);
[[nodiscard]] Frame frame(const Model& m);

// ── shared helpers (reducer internals, exposed for the snapshot tool) ───
[[nodiscard]] const Buffer* buffer_named(const Model& m, std::string_view name);
[[nodiscard]] Window*       selected_window(Model& m);
void show(Model& m, Window& w, const Buffer& b);
void message(Model& m, std::string text, echo::Severity s = echo::Severity::info);
/// Change marks and problems that follow edits (edit.cpp): start from the
/// sample's gutter marks, and redraw the gutter, underlines and scroll-bar
/// ticks from what's tracked.
void start_tracking(Buffer& b);
void refresh_marks(Buffer& b);
/// The sample problems still in `b`, on the lines they've moved to.
[[nodiscard]] std::vector<eemacs::core::SampleProblem> live_problems_of(const Buffer& b);
void open_minibuffer(Model& m, Reading r);
void apply_theme(Model& m, std::size_t index);
/// Columns left of the minibuffer input (count + prompt), for click → cursor.
[[nodiscard]] int minibuffer_input_offset(const Model& m);
/// The floating command palette (beginners read there instead of the minibuffer).
[[nodiscard]] Palette palette_of(const Model& m);

} // namespace demo
