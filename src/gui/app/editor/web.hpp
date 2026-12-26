#pragma once
// eemacs::app — the browser's glue: a window whose buffer is a tab
// (eemacs-web.el) draws that tab's page, and hands it the mouse and the keys.

#include <optional>
#include <string>
#include <string_view>

#include "editor/model.hpp"
#include "editor/reduce.hpp"

namespace eemacs::app {

/// The tab window `id` shows ("" when it shows something else).
[[nodiscard]] std::string_view web_tab_of(const Model& m, WindowId id);
/// The selected pane's page shown larger (`by` 1), smaller (-1) or as it is (0); false: it shows no page.
bool web_zoom(Model& m, int by);
/// Is `node` a page? (Its press and release said all there is to a click.)
[[nodiscard]] bool web_at(const Model& m, std::uint64_t node);
/// view(): draw `w`'s page instead of its buffer's text.
void web_decorate(const Model& m, Window& w);

[[nodiscard]] std::optional<Cmd> web_key(Model& m, const mayag::KeyEvent& k);
bool web_text(Model& m, std::string_view text);
bool web_press(Model& m, const mayag::Pressed& p);
bool web_drag(Model& m, const mayag::Dragged& d);
bool web_release(Model& m, const mayag::Released& r);
bool web_wheel(Model& m, const mayag::Scrolled& s);
void web_moved(const Model& m, mayag::Vec2 at);

/// What Lisp asked of a tab ("web-start" and the like, among the shells' requests).
void web_asked(Model& m, std::string_view what, const std::string& tab, std::string_view rest);
/// WebOut: new pages to show, what they asked; the pictures and faces they need.
[[nodiscard]] Cmd web_settle(Model& m);

} // namespace eemacs::app
