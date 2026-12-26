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
using Msg = std::variant<EngineFrame, Key, Mouse, Paste, Resized>;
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
    /// A left press in a text area: click counting (double / triple: same
    /// cell within 400 ms, as the GUI), and selecting while the button is held.
    struct Press {
        int  window = 0, x = -1, y = -1, count = 0;
        std::chrono::steady_clock::time_point at{};
        bool dragged = false, down = false;
        bool bar = false;   // the scroll bar is held, not the text
    } press;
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

/// Does the frame, not Lisp, own the keys right now (Lisp's menu is open)?
[[nodiscard]] bool frame_owns_keys(const Model& m) noexcept;
/// A key while the frame owns them: arrows / RET / escape drive the menu.
void frame_key(Model& m, const maya::KeyEvent& k);
/// F10 with no menu open: the menu bar's first menu opens (true: the key was taken).
[[nodiscard]] bool menu_bar_key(Model& m, const maya::KeyEvent& k);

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

/// After a frame is laid out: tell the engine the frame's size and its text
/// columns (measured from the text areas' painted rects) when they changed.
void sync_frame_size(const Model& m, int cols, int lines);

} // namespace live
