#pragma once
// eemacs::app — tables and PDFs in the window: what the snapshot, the mouse
// and the keys do to them (their widgets are Table and Pages).

#include <optional>
#include <string>
#include <string_view>

#include "editor/model.hpp"
#include "editor/reduce.hpp"

namespace eemacs::app {

/// The snapshot shows `w` as a table or as pages: its state, kept or new.
void table_open(Model& m, Window& w, const eemacs::core::BufferView& b, const Window* prev);
void pages_open(Model& m, Window& w, const eemacs::core::BufferView& b, const Window* prev);
/// view(): what is searched for, and the pages now in sight asked for.
void previews_decorate(const Model& m, Window& w);
/// What the PDFs' processes said since.
[[nodiscard]] Cmd pages_settle(Model& m);

[[nodiscard]] bool preview_press(Model& m, const Target& t, mayag::Vec2 local, mayag::MouseButton button, mayag::Mods mods);
[[nodiscard]] bool preview_drag(Model& m, const mayag::Dragged& g);
[[nodiscard]] bool preview_click(Model& m, const Target& t, mayag::Vec2 local, int count, mayag::MouseButton button);
[[nodiscard]] bool preview_wheel(Model& m, Window& w, mayag::Vec2 delta);
[[nodiscard]] std::optional<Cmd> preview_key(Model& m, const mayag::KeyEvent& k);
/// `how` as the picture's: a page's own size, the pane's width, a step.
[[nodiscard]] bool pages_zoom(Model& m, Window& w, int how);
/// Ctrl and the wheel: what is under the pointer stays there.
void pages_wheel_zoom(Model& m, Window& w, float by);
[[nodiscard]] bool pages_panel_wheel(Model& m, const Target& t, mayag::Vec2 delta);
/// A letter typed over a PDF: true when it does something there.
[[nodiscard]] bool pages_text(Model& m, std::string_view text);
/// The clipboard, read for a field being filled in; false: it was for something else.
[[nodiscard]] bool pages_paste(Model& m, const ShellPaste& p);
/// The button is up: the part of a page picked is copied.
void pages_release(Model& m);
/// What Lisp asked of a PDF ("pages-go" and the like, among the shells' requests).
void pages_asked(Model& m, std::string_view what, const std::string& id, std::string_view rest);
/// eemacs is leaving: where each PDF was is written down.
void pages_leave();

} // namespace eemacs::app
