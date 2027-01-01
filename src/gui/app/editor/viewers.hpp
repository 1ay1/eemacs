#pragma once
// eemacs::app — looking through pictures: the one before and after in the
// folder (read ahead), turned, on the whole screen, as a slideshow, the folder
// at a glance; what a file says of itself.

#include "editor/reduce.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include <eemacs/pictures/pictures.hpp>

namespace eemacs::app {

/// A picture's file as last written, to be shown turned by `way` (pictures::way_up).
[[nodiscard]] eemacs::core::ImageSpec picture_spec(const std::string& file, std::int64_t written, int way);
/// This texture is a viewer's: given back once it is long out of sight.
void picture_kept(const std::tuple<std::uint64_t, int, int>& key);

struct PictureHeader {
    std::int64_t                           written = 0;
    std::uint64_t                          bytes = 0;
    std::optional<std::pair<float, float>> size;
    pictures::Format                       format = pictures::Format::unknown;
    bool operator==(const PictureHeader&) const = default;
};
/// A photograph so large that it is worth reading small first: how small; nothing for any other.
[[nodiscard]] std::optional<std::pair<int, int>> picture_quick(pictures::Format format, mayag::Vec2 natural);
/// One that takes long enough to read that it waits until somebody looks at it for more than a moment.
[[nodiscard]] inline bool picture_slow(mayag::Vec2 natural) { return natural.x * natural.y > 3e6f; }
/// What the start of `file` says; null until a worker has read it (the window is filled in again then).
[[nodiscard]] const PictureHeader* picture_header(const std::string& file);
/// What `pane` shows: `file`, or the one it is on its way to, before Lisp has opened that.
[[nodiscard]] std::string picture_ahead(const Model& m, WindowId pane, const std::string& file);

/// After a snapshot, before `decode_wanted`: the neighbours are asked for, what nobody looks at is let go.
/// `look`: the files may have changed.
[[nodiscard]] Cmd picture_settle(Model& m, bool look = false);
/// A worker is done, or a moment is over.
[[nodiscard]] Cmd picture_news(Model& m, const PictureNews& n);
/// The window has a new size: the whole screen may be over. The pointer is there now.
[[nodiscard]] Cmd picture_resized(Model& m);
[[nodiscard]] Cmd picture_moved(Model& m, mayag::Vec2 at);
[[nodiscard]] std::optional<Cmd> picture_click(Model& m, const Target& t, mayag::MouseButton button);
[[nodiscard]] std::optional<Cmd> picture_wheel(Model& m, const Target& t, mayag::Vec2 delta);
/// Its bar's buttons, its keys, its letters; nothing: it was not for a picture.
[[nodiscard]] std::optional<Cmd> picture_act(Model& m, WindowId pane, Do what);
[[nodiscard]] std::optional<Cmd> picture_key(Model& m, const mayag::KeyEvent& k);
[[nodiscard]] std::optional<Cmd> picture_text(Model& m, std::string_view text);
/// What Lisp asked of the picture in `pane`.
[[nodiscard]] Cmd picture_asked(Model& m, const std::string& pane, std::string_view what);

} // namespace eemacs::app
