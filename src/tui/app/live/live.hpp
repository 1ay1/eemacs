#pragma once
// live — the terminal frame drawing the real engine (elispp), as the GUI does.
//
// The engine publishes immutable Snapshots; apply_snapshot turns the latest
// into the widget tree with core's frame_plan rules (shared with the GUI), so
// both frontends draw Lisp's frame the same way. Keys, wheel and clicks go
// back to the engine; the text area's size goes back as the frame size.

#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <maya/host/effects.hpp>
#include <maya/terminal/input.hpp>

#include <eemacs/core/engine_view.hpp>
#include <eemacs/core/project.hpp>
#include <eemacs/core/change_bars.hpp>
#include <eemacs/tui/tui.hpp>

namespace live {

using namespace eemacs::tui;

/// The engine the frame draws (null: none, the demo runs instead).
inline eemacs::core::EngineLink* g_engine = nullptr;
/// The project the engine started in (breadcrumbs).
inline std::shared_ptr<const eemacs::core::Project> g_project;
/// How code is drawn (line numbers, the current line, the guide ...): the
/// Settings page's choices, as Lisp last told them.
inline Display g_display{};

struct EngineFrame {};   // the engine published
struct Key     { maya::KeyEvent ev; };
struct Mouse   { maya::MouseEvent ev; };
struct Paste   { std::string text; };
struct Resized { int cols = 0, lines = 0; };
struct Focused { bool focused = false; };   // the terminal gained or lost the keyboard
struct HoverFire { std::uint32_t seq = 0; };   // the pointer has rested long enough
using Msg = std::variant<EngineFrame, Key, Mouse, Paste, Resized, Focused, HoverFire>;
using Cmd = maya::terminal_cmd<Msg>;

struct Model {
    std::shared_ptr<const eemacs::core::Snapshot> snapshot;
    WindowNode              tree{};
    std::vector<ChildFrame> child_frames;
    EchoState               echo = echo::Idle{};
    /// Lisp's split proportions as last sent, per split (a dragged divider keeps its own).
    std::map<std::uint16_t, std::vector<float>> lisp_weights;
    int cols = 0, lines = 0;   // the terminal
    int frontend_requests = 0; // Lisp's requests of the frame, as last answered
    std::uint64_t clipboard_seq = 0;   // the last kill given to the system clipboard
    std::string   title;               // the terminal window's title, as last set
    /// The project panel (Ctrl+B): the folder's files as a tree. Shown from
    /// the start for a beginner (unset: before the first snapshot said who).
    std::optional<bool> sidebar;
    int                 sidebar_top = 0;                       // its first row (the wheel)
    int                 panel_toggles = 0, files_changed = 0;  // Lisp's counts, as last followed
    std::shared_ptr<const eemacs::core::Project> tree_project; // the scan `tree_open` and `tree_rows` are of
    std::vector<bool>   tree_open;                             // per node: a folder shown open
    std::vector<int>    tree_rows;                             // the nodes on its rows (core::visible_rows)
    std::string         shown_file;                            // the selected pane's file ...
    std::optional<std::size_t> shown_node;                     // ... and its node, lit in the panel
    /// Filtering the panel (a click on its header): the letters typed, whether
    /// the keys still go to it, and the row the arrows are on.
    struct TreeFilter {
        std::string query;
        bool        typing = true;
        int         cursor = 0;
    };
    std::optional<TreeFilter> tree_filter;
    /// The word the pointer rests on: asked about once it has rested (`pending`
    /// until then), its card drawn when Lisp's answer is for it.
    struct Hover {
        int window = 0, line = 0, col = 0;   // where the word begins
        friend bool operator==(const Hover&, const Hover&) = default;
    };
    std::optional<Hover> hover, hover_pending;
    std::uint32_t        hover_seq = 0;
    /// The folder read again off the UI thread (a file was made, the terminal
    /// got the keyboard back): the next snapshot takes it.
    struct Scan {
        std::mutex                                   mu;
        std::shared_ptr<const eemacs::core::Project> done;
    };
    std::shared_ptr<Scan> scan = std::make_shared<Scan>();
    /// A left press in a text area: click counting (double / triple: same
    /// cell within 400 ms, as the GUI), and selecting while the button is held.
    struct Press {
        int  window = 0, x = -1, y = -1, count = 0;
        std::chrono::steady_clock::time_point at{};
        bool dragged = false, down = false;
        bool bar = false;   // the scroll bar is held, not the text
    } press;
    bool chord = false;   // the last key began a chord (C-x, C-k): the next is Lisp's, not a document's
    /// Lisp's open menu (context-menu-mode / a menu-bar menu).
    std::optional<int>    menu_sel;          // keyboard selection
    std::optional<Cell>   menu_at;           // a context menu: the click's cell
    std::optional<MenuId> lisp_menu_title;   // a menu-bar menu: its title
    /// git, read off the UI thread: the branch and the change bars (core).
    struct Vc {
        std::mutex                 mu;
        eemacs::core::ChangeBars   bars;
        std::optional<std::string> branch;
    };
    std::shared_ptr<Vc> vc = std::make_shared<Vc>();
};

/// Read git status and the branch for g_project on a worker thread (sync
/// for tests); the next snapshot draws them.
void refresh_vc(Model& m, bool async = true);
/// Read the project's folder again on a worker thread; the next snapshot shows it.
void rescan_project(Model& m);

/// Does the frame, not Lisp, own the keys right now (Lisp's menu is open)?
[[nodiscard]] bool frame_owns_keys(const Model& m) noexcept;
/// A key while the frame owns them: arrows / RET / escape drive the menu.
void frame_key(Model& m, const maya::KeyEvent& k);
/// F10 with no menu open: the menu bar's first menu opens (true: the key was taken).
[[nodiscard]] bool menu_bar_key(Model& m, const maya::KeyEvent& k);

/// A key for the Markdown preview that has the keyboard: arrows and pages scroll it, Tab
/// and Enter go through what can be clicked (true: the key was taken).
[[nodiscard]] bool document_key(Model& m, const maya::KeyEvent& k);

/// `w` shows `b` as a picture, if that is what its file is; a document's pictures are named from its file (pictures.cpp).
void picture_open(const Model& m, Window& w, const eemacs::core::BufferView& b);

/// `w` shows `b` as a table, if that is what it is; a key and a press on it (tables.cpp).
void table_open(const Model& m, Window& w, const eemacs::core::BufferView& b, const Window* prev);
[[nodiscard]] bool table_key(const Window& w, const maya::KeyEvent& k);
/// `w` plays `b`, if it is a film or a song; its keys, a press on it; what the players and Lisp said since (players.cpp).
void media_open(Window& w, const eemacs::core::BufferView& b);
void media_settle(Model& m);
[[nodiscard]] bool media_key(const Window& w, const maya::KeyEvent& k);
void media_press(const Window& w, Cell local, bool right);
void media_on_ready(std::function<void()> ring);
void media_end();
void table_press(Model& m, Window& w, int x, int y, Cell local, bool right, bool shift);

/// The start-up Lisp of the terminal frame: a colour display, the theme
/// catalogue on `custom-theme-load-path', and the themes' names for the picker.
[[nodiscard]] std::string faces_lisp();

/// Draw the latest snapshot.
void apply_snapshot(Model& m, std::shared_ptr<const eemacs::core::Snapshot> snap);

/// The widget tree for the model.
[[nodiscard]] Frame frame(const Model& m);

/// A terminal key press to the engine: a named / modified key, or typed text.
void send_key(const maya::KeyEvent& k);

/// The mouse into Lisp, as the GUI sends it (core::mouse builds every form).
void send_mouse(Model& m, const maya::MouseEvent& e);
/// The pointer moved with no button held: the number to wait under when it
/// came to a new word (its card is asked for if it is still there after the
/// wait), nothing otherwise. A press or the wheel puts the card away.
[[nodiscard]] std::optional<std::uint32_t> hover_moved(Model& m, const maya::MouseEvent& e);
/// The wait is over: ask Lisp about the word, if the pointer is still on it.
void hover_fire(Model& m, std::uint32_t seq);

/// After a frame is laid out: tell the engine the frame's size and its text
/// columns (measured from the text areas' painted rects) when they changed.
void sync_frame_size(const Model& m, int cols, int lines);

} // namespace live
