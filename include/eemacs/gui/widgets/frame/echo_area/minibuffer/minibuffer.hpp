#pragma once
// Frame › EchoArea › Minibuffer
//
// The prompt: `3/31  M-x [input▏]  (default foo)`. The count is vertico's;
// the input sits in a field with an accent focus ring and a bar caret.
// `target::Minibuffer` — a click places the caret.

#include <optional>
#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct Minibuffer {
    Look                       look{};
    std::string                prompt = "M-x";
    std::string                input;
    int                        cursor = 0;   // code points into input
    std::optional<std::string> default_value;
    std::optional<std::string> count;        // "12/340"

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
