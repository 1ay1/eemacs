#pragma once
// eemacs::app — films and songs in the panes: their players, frames, keys.
//
// A buffer has one player, whatever panes show it. Out of sight it
// plays on; when its buffer is closed it ends.

#include "editor/reduce.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace eemacs::app {

/// The snapshot shows `w` as a player's: its state, kept or new.
void media_open(Model& m, Window& w, const eemacs::core::BufferView& b);
/// view(): how large the frames in sight are wanted, and the one under the pointer.
void media_decorate(const Model& m, Window& w);
/// What the players said since, and their frames as textures.
[[nodiscard]] Cmd media_settle(Model& m);

[[nodiscard]] bool media_press(Model& m, const Target& t, mayag::Vec2 local, mayag::MouseButton button);
[[nodiscard]] bool media_drag(Model& m, const mayag::Dragged& g);
[[nodiscard]] bool media_release(Model& m);
/// Nothing: it was not for a player.
[[nodiscard]] std::optional<Cmd> media_click(Model& m, const Target& t, int count, mayag::MouseButton button);
[[nodiscard]] std::optional<Cmd> media_wheel(Model& m, WindowId pane, mayag::Vec2 delta);
[[nodiscard]] std::optional<Cmd> media_key(Model& m, const mayag::KeyEvent& k);
/// Letters are keys here ("k", "[", "0"): true when `text` was one.
[[nodiscard]] std::optional<Cmd> media_text(Model& m, std::string_view text);
/// Files dropped on a film: subtitles are shown with it; nothing: there were none.
[[nodiscard]] std::optional<Cmd> media_drop(Model& m, WindowId pane, const std::vector<std::string>& files);
/// The window has a new size: the whole screen may be over.
[[nodiscard]] Cmd media_resized(Model& m);
/// The pointer is at `at` in the window.
void media_moved(Model& m, mayag::Vec2 at);
/// What Lisp asked of the player in `pane`: WHAT, and with what.
[[nodiscard]] Cmd media_asked(Model& m, const std::string& pane, std::string_view what, const std::string& with);

} // namespace eemacs::app
