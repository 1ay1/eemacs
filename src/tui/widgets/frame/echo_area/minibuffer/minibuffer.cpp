#include <eemacs/tui/widgets/frame/echo_area/minibuffer/minibuffer.hpp>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/core/text.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

int Minibuffer::input_offset() const noexcept {
    return (count ? width_of(*count) + 1 : 0) + width_of(prompt);
}

Element Minibuffer::view() const {
    Runs r;
    if (count) r.add(*count, Face::minibuffer_count).add(" ");
    r.add(prompt, Face::minibuffer_prompt);
    const std::size_t at = byte_of_col(input, cursor);
    r.add(std::string_view(input).substr(0, at), Face::minibuffer_input);
    if (at < input.size()) {
        std::size_t next = at;
        (void)maya::decode_utf8(input, next);
        r.add(std::string_view(input).substr(at, next - at), focus_caret(style(Face::minibuffer_input)));
        r.add(std::string_view(input).substr(next), Face::minibuffer_input);
    } else {
        r.add(" ", focus_caret(maya::Style{}));
    }
    if (default_value && input.empty())
        r.add(" (default " + *default_value + ")", Face::minibuffer_default);
    using namespace maya::dsl;
    return (h(std::move(r).element(), spacer()) | height(1) | region(target::Minibuffer{})).build();
}

} // namespace eemacs::tui
