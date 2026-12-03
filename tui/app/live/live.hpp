#pragma once
// live — the terminal frame drawing the real engine (elispp), as the GUI does.
//
// The engine publishes immutable Snapshots; apply_snapshot turns the latest
// into the widget tree with core's frame_plan rules (shared with the GUI), so
// both frontends draw Lisp's frame the same way. Keys, wheel and clicks go
// back to the engine; the text area's size goes back as the frame size.

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <maya/host/effects.hpp>
#include <maya/terminal/input.hpp>

#include <eemacs/core/engine_view.hpp>
#include <eemacs/core/project.hpp>
#include <eemacs/tui/tui.hpp>

namespace live {

using namespace eemacs::tui;

/// The engine the frame draws (null: none, the demo runs instead).
inline eemacs::core::EngineLink* g_engine = nullptr;
/// The project the engine started in (breadcrumbs).
inline std::shared_ptr<const eemacs::core::Project> g_project;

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
};

/// Draw the latest snapshot.
void apply_snapshot(Model& m, std::shared_ptr<const eemacs::core::Snapshot> snap);

/// The widget tree for the model.
[[nodiscard]] Frame frame(const Model& m);

/// A terminal key press to the engine: a named / modified key, or typed text.
void send_key(const maya::KeyEvent& k);

/// Wheel scrolls the window under the pointer; a left press moves point there.
void send_mouse(const Model& m, const maya::MouseEvent& e);

/// After a frame is laid out: tell the engine the frame's size and its text
/// columns (measured from the text areas' painted rects) when they changed.
void sync_frame_size(const Model& m, int cols, int lines);

} // namespace live
