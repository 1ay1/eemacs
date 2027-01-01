#pragma once
// eemacs::app — pictures that move (GIF, animated WebP and PNG).
//
// A worker reads the next frame while this one is on screen; a timer puts it
// there when its time comes, into the same texture. One that is paused, over,
// in no pane, or in a window nobody can see has no timer and no worker.

#include "editor/reduce.hpp"

#include <string_view>

namespace eemacs::app {

/// Whatever the films in the panes need next. Cheap, and safe to call again.
[[nodiscard]] Cmd films_settle(Model& m);
[[nodiscard]] Cmd film_read(Model& m, FilmRead r);
[[nodiscard]] Cmd film_due(Model& m, const FilmDue& d);

/// Pause the film in `pane`, or play it (again, once it is over); false when nothing moves there.
bool film_toggle(Model& m, WindowId pane);
/// Space does so in the selected pane; false when it isn't for a film.
bool film_text(Model& m, std::string_view text);

} // namespace eemacs::app
