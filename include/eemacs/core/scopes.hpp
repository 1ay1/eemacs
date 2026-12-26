#pragma once
// eemacs::core — the blocks a line of code is in, read from its indentation.
//
// Sticky scroll pins the lines that open the function and blocks the top of
// a view is inside. Which lines those are is read from the indentation alone:
// right at once in every language, nothing to wait for from a parser, and
// nothing to keep up to date while typing. Both frontends and the engine ask
// here (the engine colours the pinned lines, which are never on screen).

#include <string>
#include <string_view>
#include <vector>

#include <eemacs/core/document.hpp>

namespace eemacs::core {

/// The lines that open the blocks `line` is nested in, outermost first.
/// A brace on a line of its own names the line it follows (past a long
/// signature); comments, preprocessor lines at the margin and C++'s access
/// labels open nothing.
[[nodiscard]] std::vector<int> scope_lines(const Document& d, int line, int tab);

/// What a line that opens a block defines, by name: "Store" for `class Store:`,
/// "KeyRepeat::press" for `void KeyRepeat::press(int key) {`; "" for one that
/// defines nothing (an `if`, a `for`, a lambda).
[[nodiscard]] std::string scope_name(std::string_view line);
/// Where `line` is, as a breadcrumb reads it: the names of the definitions
/// around it (and its own, when it is one), outermost first, " \u203A " between.
[[nodiscard]] std::string scope_path(const Document& d, int line, int tab);

/// The lines pinned over a view whose first row shows line `first`, at most
/// `most`: each has scrolled under the rows pinned before it.
[[nodiscard]] std::vector<int> sticky_lines(const Document& d, int first, int tab, int most);

} // namespace eemacs::core
