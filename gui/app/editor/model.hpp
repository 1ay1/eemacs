#pragma once
// eemacs::app — the editor window's model: what every eemacs::gui widget
// draws, and the frame's own state (menus, overlays, the project panel,
// settings, workspace tabs, grabs).
//
// Buffers and windows come from the engine (backend.hpp: `snapshot`). The
// sample `buffers` and the C++ reducers that edit them are the widget
// bench, used only without an engine (`--bench` and the tests), so every
// widget can be exercised without Lisp.

#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

#include <eemacs/core/commands.hpp>
#include <eemacs/core/config.hpp>
#include <eemacs/core/edit.hpp>
#include <eemacs/core/engine_view.hpp>
#include <eemacs/core/git.hpp>
#include <eemacs/core/problems.hpp>
#include <eemacs/core/settings.hpp>
#include <eemacs/core/tabs.hpp>
#include <eemacs/core/undo.hpp>
#include <eemacs/gui/gui.hpp>

namespace eemacs::app {

using namespace eemacs::gui;

struct Buffer {
    BufferInfo                  info;
    std::shared_ptr<const Text> text;
    std::vector<FringeAt>       fringe;
    Overlays                    decorations;   // search matches: shared, line-indexed (copying is a pointer)
    std::vector<Diagnostic>     diagnostics;
    Pos                         point{};
    /// Lines changed since the last commit and what they were (the gutter's
    /// change marks are drawn from this, so they follow edits).
    std::vector<eemacs::core::LineState> changes;
    /// The sample problems' lines (parallel to sample_problems; -1 = gone).
    std::vector<int>            problem_lines;
};

enum class Reading : std::uint8_t { command, buffer, theme, file, problem };   // order = eemacs::core::PaletteFor

/// Who the UI is talking to (eemacs::core::Profile): Beginner or Emacs.
using eemacs::core::Profile;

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
struct Context { std::optional<mayag::Vec2> at; };   // nullopt: where the pointer is
struct Eldoc { WindowId window; };
struct Onboarding { int selected = 0; };   // first run: "I'm new" / "I know Emacs"
struct TreeMenu { int row = 0; };          // right-click on project panel row `row`
struct ChangeMenu { WindowId window; int line = 0; };   // right-click on a gutter change mark
struct QuitPrompt { int selected = 0; };   // quitting with unsaved edits
} // namespace overlay
using Overlay = std::variant<overlay::None, overlay::WhichKey, overlay::Magit, overlay::Corfu,
                             overlay::Context, overlay::Eldoc, overlay::Onboarding, overlay::TreeMenu,
                             overlay::ChangeMenu, overlay::QuitPrompt>;

/// What a press grabbed (drives the drags that follow).
namespace grab {
struct None {};
struct Select { WindowId window; Pos anchor; bool lines = false; };   // lines: began in the gutter
struct Seam { SplitId split; int index; Axis axis; float last = 0; };
struct Thumb { WindowId window; };
} // namespace grab
using Grab = std::variant<grab::None, grab::Select, grab::Seam, grab::Thumb>;

/// A word the pointer rests on, and where the pointer was (window coords).
struct HoverTarget {
    WindowId    window{};
    Range       word{};
    mayag::Vec2 at{};
    bool        gutter = false;   // a change mark in the gutter (word.beg.line is its line)
};

struct Model {
    /// The engine's latest picture (backend.hpp); null only on the bench.
    std::shared_ptr<const eemacs::core::Snapshot> snapshot;
    int                      engine_profile = -1;   // the profile Lisp was last told
    /// The faces Lisp last reported, and the frame theme made from them
    /// (unset: Lisp's faces are Emacs's stock ones; `theme` draws).
    std::shared_ptr<const eemacs::core::FaceSet> faces;
    std::optional<EmacsTheme> lisp_theme;
    bool                     loading_settings = false;   // custom.el / init.el being applied
    bool                     house_theme_posted = false; // the house theme was loaded in Lisp
    /// Lisp's child frames, as the frame draws them (backend.cpp).
    struct ChildFrameView { Window window; int left = 0, top = 0, width = 0, height = 0, border = 1, anchor = 0, dx = 0, dy = 0; };
    std::vector<ChildFrameView> child_frames;
    std::optional<MenuId> lisp_menu_title;
    std::set<std::string>  custom_pending;   // Customize options changed from Settings, to save
    std::uint64_t          custom_pending_tick = 0;   // the page's tick when they changed
    std::uint64_t            clipboard_seq = 0;   // the last kill copied to the OS clipboard
    std::optional<std::string> branch;          // the project's git branch (read at start)
    /// Settings that are about every window, kept here (windows come and go
    /// with Lisp; each snapshot's windows get them).
    bool                     file_tabs = true;     // tab-line-mode
    bool                     breadcrumbs = true;   // the header line
    /// git (vcs.hpp): status of the project, HEAD texts and change bars by
    /// file (relative path), recomputed when the buffer's document changes.
    std::shared_ptr<const eemacs::core::GitStatus> git;
    std::map<std::string, std::shared_ptr<const std::optional<std::vector<std::string>>>, std::less<>> git_head;
    struct Bars { std::shared_ptr<const eemacs::core::Document> doc; std::vector<FringeAt> bars; };
    std::map<std::string, Bars, std::less<>> git_bars;
    /// Lisp's images as textures (images.hpp), by (spec key, shown w, h):
    /// handle 0 while a worker decodes it; `failed` if mayag can't show it.
    struct Picture { std::uint32_t handle = 0; bool failed = false; };
    std::map<std::tuple<std::uint64_t, int, int>, Picture> pictures;
    /// Pictures apply_snapshot found missing, for the next update to decode.
    std::vector<std::tuple<eemacs::core::ImageSpec, int, int>> pictures_wanted;
    std::uint32_t            next_picture = 0x10000;
    float                    image_cell_w = 0, image_line_h = 0;   // the cell the engine was told
    int                      frame_cols = 0, frame_lines = 0;      // the frame size the engine was told
    int                      text_cols = 0;                        // of which the windows' text gets
    int                      text_left = 0;                        // starting this many columns in
    int                      snapshot_prev_modified = 0;   // file buffers modified at the last snapshot
    std::vector<Buffer>      buffers;
    WindowNode               tree;
    WindowId                 selected{1};
    std::uint16_t            next_window = 10;
    std::uint16_t            next_split = 10;

    /// Edits (reverted hunks), for C-/ and C-?: the whole buffer before and after.
    eemacs::core::UndoHistory<Buffer> undo;
    std::optional<eemacs::core::EditRun> edit_run;   // the keystrokes the last undo step holds
    eemacs::core::Tabs       tabs;   // workspace tabs (tab-bar-mode): names + current
    /// Each tab's window layout, keyed by Tabs::ids; the current tab's lives in `tree`.
    struct TabLayout { WindowNode tree; WindowId selected{1}; };
    std::map<int, TabLayout> tab_layouts;
    int                      shown_tab = 0;   // the tab id whose layout is in `tree`

    std::optional<MenuId>    open_menu;
    std::optional<int>       menu_sel;
    Overlay                  overlay = overlay::None{};
    std::optional<MinibufferState> minibuffer;
    EchoState                echo = echo::Message{echo::Severity::hint,
        "Welcome to eemacs. M-x runs a command, C-x shows its keys, F10 opens the menus. Everything is clickable."};
    std::string              keys;                 // pending prefix ("C-x")
    std::vector<bool>        magit_args{true, false, false};

    Grab                     grab = grab::None{};
    std::size_t              theme = 0;
    bool                     macro = false;
    Profile                  profile = Profile::beginner;
    /// Settings init.el sets (scanned at launch): the Settings page locks them.
    std::map<eemacs::core::Setting, eemacs::core::InitSetting> locks;
    bool                     sidebar = true;           // project panel (beginners: on)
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
        int  ui_font_size = 1;     // 12 / 13 / 14 / 16
        int  code_font_size = 2;   // 12 / 13 / 14 / 16 / 18
        int  line_spacing = 1;     // compact / normal / relaxed
        int  corners = 1;          // square / soft / round
        bool shadows = true;
        bool animations = true;
        int  cursor_style = 0;     // block / bar / underline
    } prefs;
    int                      settings_tab = 0;   // the Settings page's open tab
    std::vector<bool>        tree_open;                // per project_tree() node: expanded
    std::shared_ptr<mayag::ScrollState> sidebar_scroll = std::make_shared<mayag::ScrollState>();
    /// Filtering the project panel (C-x p /, the panel's search button).
    struct TreeFilterState { std::string query; bool typing = true; int cursor = 0; };
    std::optional<TreeFilterState> tree_filter;
    /// The key that finished a prefix (C-x p /) also arrives as text right after;
    /// that text is the key's, not something typed. Set by a prefix key, cleared by the next key.
    bool                     swallow_text = false;
    mayag::Keymap            keymap = mayag::native_keymap();   // which accelerator glyphs to show

    // hover cards: the pointer rests on a word → after a short delay, a card
    std::optional<HoverTarget> hover;           // the card on screen
    std::optional<HoverTarget> hover_pending;   // waiting out the delay
    std::uint32_t              hover_seq = 0;   // the latest delay's id (older timers are stale)
    /// Each window's text rect as layout last placed it (registered in view()),
    /// so a raw pointer position maps to a buffer position in update().
    mutable std::map<std::uint16_t, mayag::Tracked> text_rects;
    mayag::Vec2              size{1440, 900};

    /// Derived per frame by view() (the measured font metrics), like a
    /// ScrollState's viewport: recomputed every frame, never authoritative.
    mutable Look             look{};
};

[[nodiscard]] Model initial_model();
[[nodiscard]] Frame frame(const Model& m);
[[nodiscard]] const EmacsTheme& current_theme(const Model& m);

// ── shared helpers ───────────────────────────────────────────────────────
[[nodiscard]] const Buffer* buffer_named(const Model& m, std::string_view name);
[[nodiscard]] Window*       selected_window(Model& m);
[[nodiscard]] Window*       window(Model& m, WindowId id);
void show(Window& w, const Buffer& b);
void message(Model& m, std::string text, echo::Severity s = echo::Severity::info);
/// Change marks and problems that follow edits (edit.cpp): start from the
/// sample's gutter marks, and redraw the gutter and underlines from what's tracked.
void start_tracking(Buffer& b);
void refresh_marks(Buffer& b);
/// The sample problems still in `b`, on the lines they've moved to.
[[nodiscard]] std::vector<eemacs::core::SampleProblem> live_problems_of(const Buffer& b);
void open_minibuffer(Model& m, Reading r);
void apply_theme(Model& m, std::size_t index);
/// Lisp reported new faces: draw with them (load-theme, set-face-attribute).
void apply_faces(Model& m, std::shared_ptr<const eemacs::core::FaceSet> faces);
void dismiss(Model& m);
/// Scroll so point is visible (after keyboard motion).
void reveal(Window& w, const Look& l);

} // namespace eemacs::app
