#pragma once
// eemacs::elisp — JavaScript's text as a tree of lists, the one
// lisp/web/web-js-parse.el describes and builds itself where this isn't there.

#include <cstdint>
#include <string>
#include <string_view>

#include "core/value.hpp"

namespace eemacs::elisp {

/// What is wrong with a script, and the character it is wrong at.
struct JsSyntax {
    std::string  what;
    std::int64_t at = 0;
};

/// The statements of `utf8` (all of it `ascii`?); a `module`'s may await.
/// Throws JsSyntax. Nothing may be collected meanwhile (gc_inhibit).
[[nodiscard]] el::Value parse_js(std::string_view utf8, bool ascii, bool module);

/// May `c`, which isn't ASCII, be in a name? (engine.cpp asks Lisp.)
[[nodiscard]] bool js_name_char(std::uint32_t c);

} // namespace eemacs::elisp
