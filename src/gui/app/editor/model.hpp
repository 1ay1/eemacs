#pragma once
// eemacs::app — the editor window's model: what every eemacs::gui widget
// draws, and the frame's own state (menus, overlays, the project panel,
// settings, workspace tabs, grabs).
//
// Buffers and windows come from the engine (backend.hpp: `snapshot`). The
// sample `buffers` and the C++ reducers that edit them are the widget
// bench, used only without an engine (`--bench` and the tests), so every
// widget can be exercised without Lisp.

#include <chrono>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <variant>
#include <vector>

#include <eemacs/core/commands.hpp>
#include <eemacs/core/config.hpp>
#include <eemacs/core/edit.hpp>
#include <eemacs/core/engine_view.hpp>
#include <eemacs/core/change_bars.hpp>
#include <eemacs/core/git.hpp>
#include <eemacs/core/problems.hpp>
#include <eemacs/core/settings.hpp>
#include <eemacs/core/tabs.hpp>
#include <eemacs/core/undo.hpp>
#include <eemacs/gui/gui.hpp>
#include <eemacs/pictures/pictures.hpp>

#include "editor/turns.hpp"

namespace eemacs::app {

using namespace eemacs::gui;

/// A film being read (films.hpp).
struct Reel { std::shared_ptr<pictures::Film> film; };
/// Something found out or done for a picture away from the UI thread, and what comes of it (viewers.cpp).
struct PictureThen;
struct PictureNews { std::shared_ptr<const PictureThen> then; };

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
struct Column { WindowId window; int line = 0, col = 0, to_line = 0, to_col = 0; };   // Alt+Shift+drag: a box (columns as drawn)
struct Seam { SplitId split; int index; Axis axis; float last = 0; };
struct PanelEdge { float from = 0; };   // the project panel's width when the drag began
struct Thumb { WindowId window; bool sideways = false; bool minimap = false; float grip = 0; };   // grip: ScrollBar::grip
} // namespace grab
using Grab = std::variant<grab::None, grab::Select, grab::Column, grab::Seam, grab::Thumb, grab::PanelEdge>;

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
    /// Keys drawn before Lisp ran them (ahead.cpp), oldest first: where each is in
    /// Lisp's input, and what it typed ("": Backspace). One leaves when a snapshot
    /// has it; what is left is drawn again over a snapshot that has not.
    struct Ahead { std::uint64_t seq = 0; std::string text; };
    std::vector<Ahead>       ahead;
    /// What colour Lisp gave a word or an operator drawn ahead, by what it was
    /// and what it followed (ahead.cpp), for the next time the same is typed;
    /// and the faces those colours are numbers of.
    std::unordered_map<std::string, std::uint32_t> ahead_seen;
    std::shared_ptr<const eemacs::core::FaceSet>   ahead_faces;
    /// The word the completions are for, and the widest their list has been for it.
    struct PopupOf {
        std::uint32_t                         window = 0;
        Pos                                   word{};
        eemacs::gui::CompletionPopup::Columns columns{0, false};
    };
    std::optional<PopupOf> popup_of;
    /// The cursor's line as it was drawn last, while it is typed on (ahead.cpp: steady):
    /// what a word's colour is told to be, for as long as it isn't sure.
    struct Calm {
        using Clock = std::chrono::steady_clock;
        struct Token {
            std::uint32_t     beg = 0;
            bool              turned = false;   // it has had its one change
            Clock::time_point since{};          // Lisp has said another colour from then on
            std::uint32_t     before = ~0u;     // the colour it had until `at`
            Clock::time_point at{};
        };
        std::string                            buffer, text;
        int                                    line = -1;
        std::vector<eemacs::core::SyntaxSpan>  runs, lisps;   // as drawn, and as Lisp has them
        std::vector<Token>                     tokens;
        Clock::time_point                      typed{};
        bool                                   held = false;  // a colour drawn isn't Lisp's: ColoursSettle puts that right
    } calm;
    int                      engine_profile = -1;   // the profile Lisp was last told
    bool                     profile_asked = false; // ... and hasn't shown yet (until then its own isn't followed)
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
    eemacs::core::ChangeBars bars;   // HEAD texts and diffs by file (core, shared with the terminal)
    bool                     rescan_wanted = false;   // read the folder and git again (read_wanted)
    bool                     rescanning = false;      // ... a worker is on it
    int                      heads_reading = 0;       // workers reading HEAD texts, or diffing against them
    bool                     diffing = false;
    std::string              reveal;                  // open the panel down to this file once the scan is in
    std::string shown_file;         // the selected window's, last revealed in the panel
    bool        whole_tree = false;   // the first full scan has arrived
    /// Lisp's images as textures (images.hpp), by (spec key, shown w, h):
    /// handle 0 while a worker decodes it; `failed` if mayag can't show it.
    struct Picture { std::uint32_t handle = 0; bool failed = false; int version = 0; bool coming = false; };   // a canvas's changes: the one shown or asked for
    std::map<std::tuple<std::uint64_t, int, int>, Picture> pictures;
    /// Pictures apply_snapshot found missing, for the next update to decode.
    std::vector<std::tuple<eemacs::core::ImageSpec, int, int>> pictures_wanted;
    PictureTurns               picture_turns;         // the viewers' own wait here instead
    std::vector<std::uint32_t> pictures_done;         // textures nothing shows any more
    std::uint32_t            next_picture = 0x10000;
    /// A picture's file that may move, by DocState::film (films.hpp).
    struct Moving {
        Reel reel;                                                  // empty while a worker has it
        std::optional<mayag::Shared<mayag::ImageData>> next;        // read ahead
        int  ms = 0, next_ms = 0;                                   // how long the frame on screen is shown, and the next
        std::chrono::steady_clock::time_point until{};              // when the one on screen has had its time
        bool reading = false, waiting = false;                      // a worker, a timer
        bool still = false, moves = false, paused = false, ended = false;   // (neither of the first two: not known yet)
    };
    std::map<std::uint64_t, Moving> films;
    std::optional<WindowId>  picture_whole;           // the pane whose picture has the whole screen
    mayag::Vec2              picture_whole_size{};    // how large that was
    std::optional<WindowId>  whole;                   // the pane whose film has the whole screen
    mayag::Vec2              whole_size{};            // the largest the window was since
    bool                     in_sight = true;         // someone can see the window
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
    std::shared_ptr<mayag::ScrollState> menu_scroll = std::make_shared<mayag::ScrollState>();   // the open menu, when it is taller than the window
    Overlay                  overlay = overlay::None{};
    std::optional<MinibufferState> minibuffer;
    EchoState                echo = echo::Message{echo::Severity::hint,
        "Welcome to eemacs. M-x runs a command, C-x shows its keys, F10 opens the menus. Everything is clickable."};
    /// With Lisp running the echo area: something the frame itself said (a
    /// menu's switch, About), shown until the next key or press.
    std::optional<echo::Message> said;
    std::string              keys;                 // pending prefix ("C-x")
    std::vector<bool>        magit_args{true, false, false};

    Grab                     grab = grab::None{};
    std::size_t              theme = 0;
    bool                     macro = false;
    Profile                  profile = Profile::beginner;
    /// Settings init.el sets (scanned at launch): the Settings page locks them.
    std::map<eemacs::core::Setting, eemacs::core::InitSetting> locks;
    bool                     sidebar = true;           // the dock: project panel (beginners: on), or ...
    std::string              panel = "files";          // ... "git", "outline": Lisp's
    std::shared_ptr<mayag::ScrollState> panel_scroll = std::make_shared<mayag::ScrollState>();
    /// The frame-wide settings (per-pane ones live on each Window's Display).
    /// Each is the index of its option in core's settings table.
    struct Prefs {
        bool menu_bar = true;
        int  workspace_tabs = 0;   // automatic / always / never
        int  status_bar = 0;       // one status bar / a mode line per pane
        int  hover_cards = 2;      // off / quick / normal / slow
        bool which_key = true;
        int  typing_boost = 1;     // off / on mains power / always (warm.hpp)
        int  fill_width = 1;       // 72 / 80 / 100 / 120
        int  panel_width = 1;      // narrow / medium / wide
        int  panel_px = 0;         // its width as dragged (0: as the setting above says)
        int  ui_font_size = 1;     // 12 / 13 / 14 / 16
        int  code_font_size = 2;   // 12 / 13 / 14 / 16 / 18
        int  line_spacing = 1;     // compact / normal / relaxed
        int  corners = 1;          // square / soft / round
        bool shadows = true;
        bool soft_wrap = false;
        bool restore_session = true;
        bool animations = true;
        int  cursor_style = 0;     // block / bar / underline
        int  cursor_blink = 2;     // off / on and off / fading
        int  accent = 0;           // the theme's own / one of its hues (EmacsTheme::hues, 1-based)
        int  code_font = 0;        // automatic / a family (Setting::code_font's options)
        int  panel_side = 0;       // left / right
    } prefs;
    /// Keys, text and presses so far, and when the view first drew after the last (its clock): Look::typed.
    struct Typing { std::uint64_t count = 0, seen = 0; double at = 0; };
    mutable Typing typed;
    /// The theme with the Accent setting's colour, made when either changes.
    mutable struct Tint { const EmacsTheme* of = nullptr; int accent = 0; EmacsTheme theme{}; } tint;
    /// A theme being tried on (the picker's highlighted row): drawn, not chosen.
    const EmacsTheme*        preview_theme = nullptr;
    std::map<eemacs::core::Setting, int> lisp_prefs;   // the settings that are Lisp's alone (SettingInfo::lisp)
    /// Choices about the look that need no field of their own (density, what
    /// each bar shows, the terminal's text...): Setting → option, as chosen.
    std::map<eemacs::core::Setting, int> look_opts;
    /// Text smoothing and weight as the renderer was last told (-1: not yet).
    int                      text_lcd_told = -1, text_thin_told = -1;
    int                      settings_tab = 0;   // the Settings page's open tab
    bool                     themes_expanded = false;   // ... its theme grid shows every theme
    /// The theme dropdown on the Settings page. `typing`: it is open and has
    /// the keys (they go to its search box); what was typed there, which are
    /// wanted (0 all, 1 dark, 2 light), the first row in sight, and where its
    /// button is (the Settings window and the setting's index).
    struct ThemeBrowse {
        std::string query;
        bool        typing = false;
        int         mode = 0;
        int         offset = 0;
        WindowId    window{};
        int         index = 0;
        std::chrono::steady_clock::time_point closed{};   // when it last closed
    };
    ThemeBrowse              theme_browse;
    struct TreeClip { std::string path; bool cut = false; };
    std::optional<TreeClip>  tree_clip;               // the file cut or copied in the project panel
    std::chrono::steady_clock::time_point shell_rescan{};   // the folder was last read after a terminal's output
    /// The theme whose tile the pointer is on (or the keys moved to): the
    /// window wears it while it is, and goes back when the pointer leaves.
    std::optional<std::size_t> hover_theme;
    std::vector<bool>        tree_open;                // per project_tree() node: expanded
    std::shared_ptr<mayag::ScrollState> sidebar_scroll = std::make_shared<mayag::ScrollState>();
    /// Filtering the project panel (C-x p /, the panel's search button).
    struct TreeFilterState { std::string query; bool typing = true; int cursor = 0; };
    std::optional<TreeFilterState> tree_filter;
    /// The project panel has the keys (a folder was clicked): the row they are on, among the rows shown.
    std::optional<int>       tree_cursor;
    bool                     tree_released = false;   ///< the key being dealt with took the keys from the project panel
    /// The key that finished a prefix (C-x p /) also arrives as text right after;
    /// that text is the key's, not something typed. Set by a prefix key, cleared by the next key.
    bool                     swallow_text = false;
    mayag::Keymap            keymap = mayag::native_keymap();   // which accelerator glyphs to show

    // hover cards: the pointer rests on a word → after a short delay, a card
    std::optional<HoverTarget> hover;           // the card on screen
    std::optional<mayag::Vec2> pointer;         // where it last was
    std::optional<mayag::Vec2> menu_at;         // ... at the press that opened a context menu: it stays there
    bool                       menu_by_key = false;    // a key was last: a menu Lisp opens is at the cursor, not at the pointer
    /// A file being dragged to a pane: its tab, from pane `window`; or, from
    /// the project panel, the file at `path` (`moved`: far enough to mean it).
    struct TabDrag { WindowId window{}; std::string name; bool moved = false; std::string path{}; };
    std::optional<TabDrag>     tab_drag;
    std::string                title;                  // the OS window's, as last set
    bool                       side_wheel = false;     // the wheel turning now has Shift held: sideways
    bool                       zoom_wheel = false;     // ... or Ctrl: a picture grows
    struct PictureDrag { WindowId window{}; mayag::Vec2 from{}; };   // a picture moved about in its pane, and where it was
    std::optional<PictureDrag> picture_drag;
    struct DocDrag { WindowId window{}; mayag::Vec2 from{}; float offset = 0; };   // words of a document being selected: where that began, and how far it was scrolled
    std::optional<DocDrag>     doc_drag;
    struct PreviewDrag { WindowId window{}; mayag::Vec2 from{}; };   // on a table or a PDF: where it began
    std::optional<PreviewDrag> preview_drag;
    bool                       clipboard_wordless = false;   // no text on it when we were last come back to
    bool                       menu_hovered = false;   // the open menu-bar menu opened under a moving pointer
    std::optional<HoverTarget> hover_pending;   // waiting out the delay
    std::uint32_t              hover_seq = 0;   // the latest delay's id (older timers are stale)
    /// Each window's text rect as layout last placed it (registered in view()),
    /// so a raw pointer position maps to a buffer position in update().
    mutable std::map<std::uint16_t, mayag::Tracked> text_rects;
    /// Each pane (tabs to mode line) likewise; and, while a tab is dragged,
    /// each tab's (window id << 8 | its index), for where it would land.
    mutable std::map<std::uint16_t, mayag::Tracked> pane_rects;
    mutable std::map<std::uint32_t, mayag::Tracked> tab_rects;
    /// The project panel's list, for the folder that files are dropped on.
    mutable mayag::Tracked sidebar_rect;
    /// The terminals the window runs itself (shell.hpp): the last of Lisp's
    /// requests done, where each one's cells were drawn (for the pointer),
    /// and the part of a row the wheel has turned so far.
    int                      shell_seen = 0;
    /// How code is drawn (line numbers, guides...): the Settings page's answer,
    /// kept here so it holds with no file open and for every file opened later.
    Display                  code_display{};
    mutable std::map<std::uint16_t, Terminal::Cells> term_cells;
    float                    term_wheel = 0.0f;
    std::set<std::string>    term_waiting;         // terminals whose program wants the person, not looked at since
    bool                     window_away = false;  // another application has the keyboard
    float                    list_wheel = 0.0f;   // the same, for a list that moves a selection
    std::uint64_t            term_layout = 0;   // the panes' arrangement the terminals were last fitted to
    /// Find in a terminal (Ctrl+Shift+F there): the bar over it, which has the keyboard.
    struct TermFind { std::string name, query; bool match_case = false; int current = 0, total = 0; };
    std::optional<TermFind>  term_find;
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
