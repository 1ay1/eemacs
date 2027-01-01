#pragma once
// eemacs::office — what the readers of texts with signs in them (Org,
// reStructuredText and the like) share: lines, and what Markdown calls things.

#include "words.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace eemacs::office {

using Lines = std::vector<std::string>;

/// `text`'s lines without their ends, tabs as the spaces they stand for.
[[nodiscard]] Lines lines(std::string_view text);
[[nodiscard]] bool blank(std::string_view line);
[[nodiscard]] std::size_t indent(std::string_view line);
/// Lines `from` up to `to`, moved left by what they all are indented, but for `keep`; none of the empty ones around them.
[[nodiscard]] Lines moved(const Lines& in, std::size_t from, std::size_t to, std::size_t keep = 0);
[[nodiscard]] std::string joined(const Lines& in, std::string_view with = "\n");

/// Markdown under a list's mark: "- " and what the item holds.
[[nodiscard]] std::string hung(std::string_view mark, std::string_view markdown);
/// Set in, as an item whose mark Markdown doesn't know.
[[nodiscard]] std::string set_in(std::string_view markdown);
/// A box: note, tip, important, warning or caution.
[[nodiscard]] std::string boxed(std::string_view kind, std::string_view markdown);
/// What a heading's words are as a link's target, as `eemacs--md-slug' has it.
[[nodiscard]] std::string slug(std::string_view words);
[[nodiscard]] std::string anchor(std::string_view id);
/// `tex` between dollars; `block`: on lines of its own.
[[nodiscard]] std::string math(std::string_view tex, bool block);
/// Is it a file of a picture, by its name?
[[nodiscard]] bool pictured(std::string_view file);
/// How much of `s` is a web address it starts with; 0 for none.
[[nodiscard]] std::size_t web_address(std::string_view s);
/// \alpha, \rarr: the sign of that name, as Org, HTML and LaTeX call it; "" for none.
[[nodiscard]] std::string_view sign(std::string_view name);
/// The word a block of code is of a language by; nothing that ends its line.
[[nodiscard]] std::string language(std::string_view name);

} // namespace eemacs::office
