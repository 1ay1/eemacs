#pragma once
// eemacs::core — what the engine tells a frontend to draw, and the keys a
// frontend sends it. Plain data, no engine: the engine (eemacs::elisp, on
// elispp) produces Snapshots; a frontend draws them and turns its input
// into Keys. Both frontends and their tests depend on this, never on the
// engine (VISION.md: elispp is the backend of everything; the frontends are
// redisplay and input).

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/core/display.hpp>
#include <eemacs/core/document.hpp>
#include <eemacs/core/edit.hpp>
#include <eemacs/core/overlay.hpp>

namespace eemacs::core {

/// A key press as Emacs names it: `ch` for a character (C-x is {'x',
/// ctrl}), or `name` for a function key in Emacs's spelling: "return" "tab"
/// "backspace" "escape" "delete" "up" "down" "left" "right" "home" "end"
/// "prior" "next" "insert" "f1"…"f12".
struct Key {
    char32_t    ch = 0;
    std::string name;
    bool        ctrl = false, meta = false, shift = false, super = false, hyper = false, alt = false;

    /// One key as `kbd' writes it: "C-x", "M-<return>", "RET", "a".
    [[nodiscard]] static std::optional<Key> parse(std::string_view kbd);
};

/// Keys every toolkit reports by name; each frontend maps its own enum to
/// these, and Emacs's spelling of them lives in one table (key_name).
enum class NamedKey : std::uint8_t {
    ret, tab, backtab, backspace, del, insert, escape, left, right, up, down, home, end, page_up, page_down,
    f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12,
};
/// Emacs's name for it: "return" "prior" "next" "f1"... (backtab: "backtab").
[[nodiscard]] std::string_view key_name(NamedKey k) noexcept;

/// What the engine gets for a key press: a named key with its modifiers, or
/// a character with modifiers. nullopt when the press is text (no Ctrl, Meta
/// or Super: it arrives as typed text instead) or a bare modifier (ch 0).
struct KeyMods { bool ctrl = false, meta = false, shift = false, super = false; };
[[nodiscard]] std::optional<Key> make_key(std::optional<NamedKey> named, char32_t ch, KeyMods mods);

/// A problem flymake knows about (from eglot or any backend).
struct DiagnosticView {
    enum class Severity : std::uint8_t { note, warning, error };
    TextPos     beg, end;
    Severity    severity = Severity::error;
    std::string message;   // its first line
};

/// One buffer the frame shows.
struct BufferView {
    std::uint64_t id = 0;        // stable for the buffer's life (never reused)
    std::string   name;          // "frame.cpp", "*scratch*"
    std::string   file;          // "" if it visits none
    bool          modified = false;
    bool          read_only = false;
    std::string   mode;          // "C++", "ELisp/l"
    std::string   encoding = "UTF-8";   // what its file is written in, and how its lines end:
    int           eol = 0;       // 0 LF, 1 CRLF, 2 CR
    Document      doc;           // its text: copying is O(1)
    std::vector<DiagnosticView> diagnostics;
    bool          lsp = false;   // a language server manages it (eglot)
    /// The buffer's own `display-line-numbers' when its Lisp set one locally
    /// (dashboard turns them off, a mode hook turns them on); unset: the
    /// frontend's setting applies.
    enum class Numbers : std::uint8_t { frontend, off, absolute, relative };
    Numbers       numbers = Numbers::frontend;
    /// A `special-mode' buffer: an app drawn in text (dashboard, magit, help),
    /// not text to edit, so no editing chrome (numbers, guides, fill column).
    bool          special = false;
    /// Its Lisp set `show-trailing-whitespace' to nil (which-key, help).
    bool          no_trailing = false;
    bool          wrap = false;      // long lines continue on the next row
    bool          preview = false;   // Markdown shown as a document (its text is this buffer's)
    bool          picture = false;   // a picture's file, shown as one
    bool          table = false;     // comma or tab separated text, shown as rows and columns
    bool          pages = false;     // a PDF, shown as its pages (its text is this buffer's, a form feed after each)
    bool          media = false;     // a film or a song, played
    /// It can be shown as something else: what the button for it does.
    enum class Offer : std::uint8_t { none, beside, shown, text };   // shown: its preview is open; text: this is the preview, in its text's place
    Offer         offer = Offer::none;
    /// Its own `cursor-type' when set locally (evil's states): the shape.
    enum class Cursor : std::uint8_t { frontend, block, bar, underline, none };
    Cursor        cursor = Cursor::frontend;
};

/// The completion popup at point (corfu's shape): candidates from
/// completion-at-point, `rows` the visible ones from `offset` on.
struct PopupView {
    struct Row {
        std::string text;
        std::string kind;     // eglot's :company-kind: "function" "variable" "field" ...
        std::string detail;   // the annotation: a type or signature
    };
    int              total = 0, selected = 0, offset = 0;
    std::vector<Row> rows;
    std::string      doc;     // what is known about the selected one ("" = nothing)
    std::string      typed;   // the letters the list was narrowed by
};

/// A mode line or header line as Lisp formats it (format-mode-line):
/// text and its face runs (SyntaxSpan::face ids into FaceSet::styles).
struct FormatLine {
    /// A part with a `local-map' (or `keymap'): mouse clicks there run its
    /// [mode-line mouse-1] ... bindings, like Emacs. `help` is its help-echo.
    struct Click {
        std::uint32_t beg = 0, end = 0;   // bytes of text
        int           charpos = 0;        // in the formatted string, for Lisp
        std::string   help;
        friend bool operator==(const Click&, const Click&) = default;
    };
    std::string             text;
    std::vector<SyntaxSpan> runs;
    std::vector<Click>      clicks;
    bool                    none = false;   // the format is nil: no line at all
    friend bool operator==(const FormatLine&, const FormatLine&) = default;
};

/// One window: which buffer, where point is.
/// A tab of a pane: a file open in it.
struct PaneTab {
    std::string name;
    bool        modified = false, preview = false, pinned = false;
};

struct WindowView {
    /// A web page (eww): what the browser's bar over it shows.
    struct Web {
        std::string url, title;
        bool back = false, forward = false, loading = false;
        std::string tab;   // the frontend draws it itself: the tab's name (empty: the buffer's text is the page)
    };
    std::optional<Web> web;
    /// The bar over one of Emacs's own apps (eemacs-app-bar.el): what it does, as buttons.
    struct AppButton { std::string label, icon, keys; bool enabled = true, primary = false; };
    std::vector<AppButton> app_bar;
    int                    id = 0;
    std::uint64_t          buffer = 0;
    TextPos                point{};
    int                    start_line = 0;   // window-start's line
    /// Goes up each time a command sets window-start itself (C-v, C-l): the
    /// view then shows start_line; otherwise it only follows point.
    int                    scrolled = 0;
    /// How deep in brackets start_line begins, as the buffer's syntax tables
    /// count it (-1: brackets are not coloured by level here).
    int                    bracket_depth = -1;
    int                    more_cursors = 0;   // besides point, in the whole text (the overlays have those in view)
    std::optional<TextPos> mark;             // the region's other end, while active
    std::vector<std::pair<int, bool>> folds;   // visible lines (0-based) with a fold arrow, and whether folded
    std::vector<PaneTab>              tabs;    // this pane's own, when there are several panes (else Snapshot::tabs)
    bool                              panel = false;   // the terminal panel, not a pane (its tabs are its shells)
    std::vector<std::pair<int, int>>  debug;   // lines (0-based) marked by the debugger: 1 a breakpoint, 2 stopped here, 3 both; 4 a test or a program that starts here
    /// What Lisp draws over the text here: isearch matches, the matching
    /// paren, flymake's problems (the visible part only).
    std::vector<Overlay>   overlays;
    /// What the window shows differently from the text: folds, display
    /// strings, overlay strings (null: nothing).
    std::shared_ptr<const DisplayMap> display;
    /// The images `display` shows (DisplayEdit::image is 1-based into these).
    std::vector<ImageSpec> images;
    /// Set when Lisp's mode line / header line are customized (not the
    /// stock format): draw them instead of the native status bar / crumbs.
    std::optional<FormatLine> mode_line, header_line, tab_line;
    /// Text with `mouse-face' or a `help-echo' string in the visible part:
    /// the frontend highlights the one under the pointer (with `face`, a
    /// FaceSet::styles id; 0 = the theme's hover wash) and shows `help`.
    struct HoverRegion {
        TextPos       beg{}, end{};
        std::uint16_t face = 0;
        bool          highlight = false;   // has a mouse-face
        std::string   help;
        friend bool operator==(const HoverRegion&, const HoverRegion&) = default;
    };
    std::vector<HoverRegion> hover;
    /// What Lisp puts in the window's margins and fringes (flymake's
    /// indicator, diff-hl, git-gutter): per line, a side, and either margin
    /// text or a fringe bitmap's name, with a FaceSet::styles face.
    struct Mark {
        int           line = 0;
        bool          right = false;
        bool          fringe = false;
        std::string   text;   // margin text, or the bitmap symbol's name
        std::uint16_t face = 0;
        friend bool operator==(const Mark&, const Mark&) = default;
    };
    std::vector<Mark> marks;
    /// Lisp's margin areas in columns (window-margins: left-margin-width,
    /// olivetti, set-window-margins); 0: none.
    int left_margin = 0, right_margin = 0;
};

/// The window tree: a window, or windows side by side / stacked.
struct Layout {
    enum class Kind : std::uint8_t { window, side_by_side, stacked };
    Kind                kind = Kind::window;
    int                 window = 0;
    int                 cols = 0, lines = 0;   // Lisp's total size (0: unknown)
    std::vector<Layout> kids;
};

/// One row of the minibuffer's candidate list.
struct CandidateView {
    std::string      text;
    std::string      annotation;   // a command's docstring, a buffer's mode and file
    std::string      keys;         // a command's binding ("C-x C-f"), or ""
    std::vector<int> matches;      // matched code-point indices
    bool             recent = false;   // a command run lately, listed first for it
    std::string      title = {};       // what a beginner reads in place of `text` (a command of the editor's own)
};

struct MinibufferView {
    std::string prompt;   // "Find file: "
    std::string input;    // what's typed
    int         cursor = 0;
    /// The candidate list (eemacs-complete-mode): `total` match; `rows` are
    /// those from `offset` on that are on screen; `selected` is -1 when RET
    /// would take what's typed.
    int                        total = 0;
    int                        selected = -1;
    int                        offset = 0;
    std::string                category;   // "command" "file" "buffer" ...
    std::vector<CandidateView> rows;
    bool                       completing = false;
    /// While another completion UI draws the minibuffer (vertico, icomplete,
    /// fido): its lines as that UI composes them, faces kept, and where the
    /// cursor is. Empty when the native list draws it.
    std::vector<FormatLine>    lines;
    int                        cursor_line = 0, cursor_col = 0;
    /// Its content shows elsewhere: the child frame window with this id
    /// (vertico-posframe), or -1 when hidden (window-vscroll); 0: in place.
    int                        shown_in = 0;
    int                        mark = -1;   // where a selection in `input` starts, -1: none
};

/// A face's realized colours (0xRRGGBB), as Lisp's face table has them.
struct FaceColor {
    std::string   face;                 // "default", "font-lock-keyword-face" ...
    std::uint32_t fg = 0, bg = 0;
    bool          has_fg = false, has_bg = false;   // false: unspecified
};

/// A face as text in a buffer draws: Lisp's realized attributes for one
/// `face' property value (a face, a list of faces, an anonymous face).
struct FaceStyle {
    std::uint32_t fg = 0, bg = 0;
    bool          has_fg = false, has_bg = false;
    bool          bold = false, italic = false, underline = false, strike = false;
    bool          dim = false;   // code the compiler skips: its own colours, faded
    friend bool operator==(const FaceStyle&, const FaceStyle&) = default;
};

/// The faces a frontend draws with. `tick` changes with every new set.
struct FaceSet {
    std::uint64_t          tick = 0;
    std::string            theme;           // the first of custom-enabled-themes; "" if none
    bool                   stock = false;   // no theme and an untouched default face
    std::vector<FaceColor> faces;
    /// Styles of the face values buffers use, by SyntaxSpan::face (0 = none).
    std::vector<FaceStyle> styles;
    [[nodiscard]] const FaceColor* find(std::string_view name) const noexcept {
        for (const auto& f : faces)
            if (f.face == name) return &f;
        return nullptr;
    }
};

struct Snapshot {
    /// A file buffer, for the tab bar: in the order the files were opened.
    struct Tab {
        std::string name;
        bool        modified = false;
        bool        preview = false;   // only looked at: the next one takes its place
        bool        pinned = false;
    };

    std::uint64_t                 seq = 0;         // events consumed when it was taken
    int                           selected = 0;    // window id
    Layout                        layout;
    std::vector<Tab>              tabs;
    std::vector<WindowView>       windows;
    std::vector<BufferView>       buffers;
    std::string                   echo;            // the echo area's message
    std::optional<MinibufferView> minibuffer;
    /// The latest kill, for the OS clipboard: write it when `clipboard_seq`
    /// changes (0: nothing killed yet).
    std::uint64_t                 clipboard_seq = 0;
    std::string                   clipboard;
    std::vector<std::string>      recent;          // recent files (absolute), newest first
    /// Workspace tabs (Lisp's tab-bar: each keeps its own windows).
    std::vector<std::string>      workspaces;
    int                           workspace = 0;   // the current one
    /// Every buffer a user would switch to, most recent first.
    struct Named {
        std::string name;
        bool        modified = false;
        std::string file;
    };
    std::vector<Named>            all_buffers;
    std::optional<PopupView>      popup;           // in the selected window, at point
    /// Find in the file (isearch), with a second field while it replaces too,
    /// in the selected window: what a find bar shows. `asking`: query-replace
    /// is asking at each match instead, and `replace` is its replacement.
    struct Find {
        std::string                query;
        int                        current = 0, total = 0;
        bool                       failing = false;
        std::optional<std::string> replace;
        bool                       replace_active = false;   // typing goes to the replacement
        bool                       asking = false;
        bool                       in_selection = false;     // kept to the lines that were selected
        std::string                note;                     // said in place of "No results": "12 replaced"
        bool                       plain = false;            // what is searched is no buffer (a web page): case is its one option
        int                        caret = -1, mark = -1;    // in the field with the keys: where typing lands (-1: its end), what is selected from (-1: nothing)
        bool                       match_case = false, whole_word = false, regexp = false;
    };
    std::optional<Find>           find;
    /// A side panel Lisp fills (lisp/editor/): git's changes, an outline.
    struct SidePanel {
        struct Row {
            enum class Kind : std::uint8_t { header, file, item, leaf, open, closed };   // the last: a value, one that opens
            Kind        kind = Kind::item;
            int         depth = 0;
            std::string label, detail;
            char        letter = 0;       // git's: 'M' 'A' 'D' 'R' 'U'
            int         check = -1;       // a tick box: -1 none, 0 empty, 1 ticked, 2 partly
            bool        current = false;
        };
        struct Button { std::string label; bool primary = false; };
        std::string         kind, title, empty;   // empty: what to say without rows
        std::vector<Row>    rows;
        std::vector<Button> buttons;
    };
    std::optional<SidePanel>      panel;
    bool                          can_go_back = false, can_go_forward = false;
    bool                          debugging = false;   // a program is being debugged: F10 steps
    /// Child frames (posframe, corfu, ...): a window of `windows` drawn over
    /// the frame at a cell position, in stacking order.
    struct ChildFrame {
        int window = 0;                 // a WindowView id
        int left = 0, top = 0;          // cells, from the frame's text origin
        int width = 0, height = 0;      // cells
        int border = 1;
        /// The ordinary window it sits over and its offset, in cells, from
        /// that window's text area (0: none known): frontends lay windows out
        /// their own way, so they place it relative to that window's text.
        int anchor = 0, dx = 0, dy = 0;
        friend bool operator==(const ChildFrame&, const ChildFrame&) = default;
    };
    std::vector<ChildFrame>       child_frames;
    /// A menu Lisp built from a keymap (context-menu-map ...), while open.
    struct MenuItemView {
        enum class Kind : std::uint8_t { item, submenu, separator };
        enum class Check : std::uint8_t { none, off, on, radio_off, radio_on };
        Kind        kind = Kind::item;
        std::string label, keys;
        bool        enabled = true;
        Check       check = Check::none;
        friend bool operator==(const MenuItemView&, const MenuItemView&) = default;
    };
    std::optional<std::vector<MenuItemView>> lisp_menu;
    bool                          context_menu_mode = false;   // right-click asks Lisp
    /// Menu-bar menus Lisp adds beyond the stock ones (a mode's, easy-menu's):
    /// (menu-bar key, title).
    std::vector<std::pair<std::string, std::string>> menu_bar_extras;
    /// The Settings page's Packages tab: one Customize group's options, as
    /// defcustom declares them. Shared across snapshots until Lisp changes it.
    struct CustomPage {
        struct Item {
            enum class Kind : std::uint8_t { toggle, choice, other };
            std::string              symbol, title, doc;
            Kind                     kind = Kind::other;
            std::vector<std::string> options;   // a choice's labels
            int                      value = 0; // toggle 0/1, choice index (-1: none of them)
            std::string              text;      // the value, printed (for `other')
            bool                     changed = false;   // differs from its standard value
            std::string              lisp;      // the value as a custom-set-variables expression
        };
        std::vector<std::pair<std::string, std::string>> groups;   // (symbol, title)
        std::string                                      group;
        std::vector<Item>                                items;
        std::uint64_t                                    tick = 0;
    };
    std::shared_ptr<const CustomPage> custom;
    /// The Extensions page (eemacs-extensions.el): packages to browse, install
    /// and switch on. Shared across snapshots until Lisp changes it.
    struct Extensions {
        struct Row {
            std::string name, version, summary, source;
            int  state = 0;    // 0 to install, 1 installed, 2 installing, 4 part of the editor
            int  extra = 0;    // a second control: 0 none, 1 a theme to use, 2 a switch
            bool on = false;   // that theme is in use, that switch is on
        };
        std::string              query, note, count;
        int                      filter = 0, selected = 0;
        std::vector<std::string> filters;
        std::vector<Row>         rows;
        std::uint64_t            tick = 0;
    };
    std::shared_ptr<const Extensions> extensions;
    /// Find in Project (eemacs-find-page.el), a tab: its fields, and what was found.
    struct FindPage {
        struct Row {
            bool        file = false;        // a file's own row, its matches under it
            std::string text, detail;        // its path and how many; a match's line and its number
            bool        closed = false;      // its matches are folded away
            std::vector<std::pair<int, int>> spans;   // the match in `text`, in characters
            std::vector<SyntaxSpan> colours;   // of the text, as code
        };
        std::uint64_t tick = 0;
        std::string query, replace, files, scope, note;
        int  field = 0;                      // which has the cursor: 0 what is looked for, 1 what replaces it, 2 which files
        int  at = 0;                         // ... and where
        bool all = false;                    // it is selected whole
        bool match_case = false, whole_word = false, regexp = false, replacing = false;
        int  selected = -1;
        std::uint64_t rows_tick = 0;
        std::shared_ptr<const std::vector<Row>> rows;   // the same object while nothing new was found
    };
    std::shared_ptr<const FindPage> find_page;
    /// Lisp's faces, realized: shared across snapshots and replaced only
    /// when a face changes (load-theme, set-face-attribute ...).
    std::shared_ptr<const FaceSet> faces;
    /// Lisp asked for the frame's project panel to flip (Ctrl+B,
    /// `eemacs-toggle-panel`) this many times: the frontend flips it when it moves.
    int                           panel_toggles = 0;
    /// Lisp changed the project's files (the panel's New File, Rename, Delete)
    /// this many times: the frontend reads the folder again when it moves.
    int                           files_changed = 0;
    /// The project's server, as Lisp sees it: 0 reached some other way (TRAMP),
    /// 1 being connected to again, 2 left or lost; -1: core::remote knows.
    int                           host_state = -1;
    /// Lisp asked the frontend to run one of its own commands (Choose Theme
    /// from the palette) this many times; the last one's Lisp name.
    int                           frontend_requests = 0;
    std::string                   frontend_command;
    /// What Lisp asked of the terminals the frontend runs itself (start, end,
    /// paste...: "WHAT\tNAME\t..."), newest first, each with its number: the
    /// frontend does those above the last number it did.
    std::vector<std::pair<int, std::string>> shell_requests;
    /// Documentation for a spot the pointer rests on (eemacs-hover, eldoc's
    /// sources: the language server's hover, docstrings), once it's known.
    struct HoverDoc {
        int         window = 0, line = 0, col = 0;   // line 1-based, col 0-based
        std::string text;
        bool        markdown = false;   // `text` is Markdown (a language server's); else a signature, then words
    };
    std::optional<HoverDoc>       hover_doc;
    /// Who last changed the cursor's line (inline blame), drawn at its end.
    struct LineNote {
        int         window = 0, line = 0;   // line 1-based
        std::string text;
    };
    std::optional<LineNote>       blame;
    /// Signature help at the selected window's cursor: the call's parameters,
    /// [active_beg, active_end) the one being typed (code points; -1: none).
    struct Signature {
        int         window = 0;
        std::string text;
        int         active_beg = -1, active_end = -1;
        TextPos     open{-1, 0};   // the call's bracket: the card stays over it while its arguments are typed
    };
    std::optional<Signature>      signature;
    /// Lisp is in the Beginner profile (`eemacs-zed-mode`): frontends draw
    /// the palette, plain names and Zed keys. One answer for GUI and TUI.
    bool                          beginner = false;
    /// The keys a frontend may draw before Lisp has run them (`eemacs--plain-keys`):
    /// the characters that, typed now, go into the selected window's text at its
    /// cursor and nothing else happens (no pair closes, no line is indented again,
    /// no selection goes), and whether Backspace after one of them takes just it
    /// out. Empty: every key waits for Lisp's frame (a prompt, a chord, a mode of
    /// single-key commands).
    std::string                   plain_chars;
    bool                          plain_erase = false;
    bool                          alive = true;    // false once kill-emacs ran

    [[nodiscard]] const WindowView* window(int id) const noexcept {
        for (const auto& w : windows)
            if (w.id == id) return &w;
        return nullptr;
    }
    [[nodiscard]] const BufferView* buffer(std::uint64_t id) const noexcept {
        for (const auto& b : buffers)
            if (b.id == id) return &b;
        return nullptr;
    }
    [[nodiscard]] const WindowView* selected_window() const noexcept { return window(selected); }
};

/// A frontend's handle on the engine. The apps hand one in when Emacs Lisp
/// is linked (eemacs::elisp::Engine is one); tests hand in a fake that
/// replays snapshots. Calls are thread-safe and never block on Lisp.
struct EngineLink {
    virtual ~EngineLink() = default;
    virtual void send(const Key& k) = 0;
    /// The place in Lisp's input of the last key or text handed to it (`Snapshot::seq`
    /// reaches it once Lisp has dealt with it); 0: none yet, or not counted.
    [[nodiscard]] virtual std::uint64_t keys_sent() const { return 0; }
    /// The same of anything handed to it, a key or a form (`post`): a snapshot
    /// whose `seq` has reached it is Lisp with nothing of ours left to run.
    [[nodiscard]] virtual std::uint64_t sent() const { return keys_sent(); }
    /// Each character of `utf8` as a key (typing, an IME commit).
    virtual void type(std::string_view utf8) = 0;
    [[nodiscard]] virtual std::shared_ptr<const Snapshot> snapshot() const = 0;
    /// The frame's size in character cells (what C-v scrolls by); TEXT_COLUMNS,
    /// if given, the columns the windows' text really gets on screen, from
    /// TEXT_LEFT columns in.
    virtual void resize(int columns, int lines, int text_columns = -1, int text_left = 0) = 0;
    /// Who to wake after each new snapshot (called on the engine's thread).
    virtual void set_on_publish(std::function<void()> f) = 0;
    /// Run a Lisp form between commands, as an input event would (a click,
    /// a menu item, a tab): queued in order with the keys, never waited for.
    virtual void post(std::string lisp) = 0;
    /// A frontend that draws images says how big one is (its natural size in
    /// pixels, nullopt: not an image it can show) and how big a character
    /// cell is: Lisp's `image-size' then answers, and images are displayed.
    /// Called on the engine's thread; must be cheap (read a header, not decode).
    using ImageMeasure = std::function<std::optional<std::pair<float, float>>(const ImageSpec&)>;
    virtual void set_image_measure(ImageMeasure, float /*cell_w*/, float /*cell_h*/) {}
};

} // namespace eemacs::core
