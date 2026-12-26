#pragma once
// eemacs::core — bracket levels: how deep each ( [ { of a line is nested, so a
// frontend can give each level its own colour and a bracket the colour of the
// one that closes it.
//
// A line is walked from a depth someone knows (Lisp's syntax tables, for the
// window's first line); brackets inside strings and comments (the line's
// syntax runs say where those are) are text, not structure. Nothing is kept:
// a line's levels follow from its text, its runs and the depth it starts at.

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include <eemacs/core/document.hpp>

namespace eemacs::core {

struct BracketAt {
    std::uint32_t byte = 0;    // where in the line
    std::uint16_t level = 0;   // 0 the outermost: an opening bracket and its closing one have the same
    friend constexpr bool operator==(BracketAt, BracketAt) = default;
};

namespace detail {
/// `f(byte, opening)` for each bracket of `line` that is code.
template <class F> constexpr void each_bracket(std::string_view line, std::span<const SyntaxSpan> spans, F&& f) {
    if (line.size() > 20000) return;   // a minified file's one line: nothing to tell apart by colour
    std::size_t si = 0;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        const bool open = c == '(' || c == '[' || c == '{';
        if (!open && c != ')' && c != ']' && c != '}') continue;
        while (si < spans.size() && spans[si].end <= i) ++si;
        if (si < spans.size() && spans[si].beg <= i && (spans[si].syntax == Syntax::string || spans[si].syntax == Syntax::comment))
            continue;
        f(i, open);
    }
}
} // namespace detail

/// Walk `line` from nesting `depth`: each bracket's level goes to `out` (if
/// given), and the depth after the line is returned. A closing bracket with
/// nothing to close stays at level 0.
constexpr int bracket_levels(std::string_view line, std::span<const SyntaxSpan> spans, int depth,
                             std::vector<BracketAt>* out = nullptr) {
    detail::each_bracket(line, spans, [&](std::size_t i, bool open) {
        if (!open && depth > 0) --depth;
        if (out) out->push_back({static_cast<std::uint32_t>(i), static_cast<std::uint16_t>(depth)});
        if (open) ++depth;
    });
    return depth;
}

/// Opening minus closing brackets of `line`: what it adds to the depth (to
/// walk back from a line whose depth is known).
[[nodiscard]] constexpr int bracket_net(std::string_view line, std::span<const SyntaxSpan> spans) {
    int net = 0;
    detail::each_bracket(line, spans, [&](std::size_t, bool open) { net += open ? 1 : -1; });
    return net;
}

} // namespace eemacs::core
