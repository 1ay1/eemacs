#pragma once
// eemacs::app — the faces web pages are drawn in: a CSS font-family is a list
// of names, and the first one installed here wins. A tab's process measures
// text with the same choice (web_text_width) the window draws it in.

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <mayag/core/font_family.hpp>

#include <eemacs/elisp/engine.hpp>

namespace mayag::typo { class FontStack; }

namespace eemacs::app {

/// The installed family a CSS font-family list means ("" the desktop's own
/// UI face, "mono" the code face).
[[nodiscard]] std::string web_family(std::string_view css);
/// The role a CSS family is drawn as, asked for (web_faces_wanted) when it is new.
[[nodiscard]] mayag::FontFamily web_face(std::string_view css);
/// A face to load: an installed family's name or a web font's files
/// (mayag's load_files), and what its text falls back to.
struct WebFace { mayag::FontFamily role{}; std::string family, fallbacks; };
/// The faces to load since last asked. The roles are few: one that no page has
/// asked for lately is played by another face then.
[[nodiscard]] std::vector<WebFace> web_faces_wanted();
[[nodiscard]] bool web_faces_waiting() noexcept;
/// eemacs::elisp::g_text_width, for a tab's process: a font stack of its own.
[[nodiscard]] eemacs::elisp::TextMetrics web_text_metrics(const std::string& family, int weight, bool italic);
/// The font stack of a tab's process, and the role `family` has in it.
struct WebText { const mayag::typo::FontStack* stack = nullptr; mayag::FontFamily face{}; };
[[nodiscard]] WebText web_text(const std::string& family);
[[nodiscard]] std::string web_unpack_font(const std::string& bytes);
[[nodiscard]] double web_text_width(const std::string& text, const std::string& family, double size, int weight, bool italic);

} // namespace eemacs::app
