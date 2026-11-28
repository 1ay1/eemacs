#include <eemacs/tui/frame/echo_area/echo_area.hpp>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/glyphs.hpp>
#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

namespace {

struct Look { std::string_view icon; Face face; };

[[nodiscard]] constexpr Look look(echo::Severity s) noexcept {
    switch (s) {
        case echo::Severity::info:    return {"", Face::echo_info};
        case echo::Severity::hint:    return {"", Face::echo_hint};
        case echo::Severity::warning: return {glyph::warning, Face::echo_warning};
        case echo::Severity::error:   return {glyph::error, Face::echo_error};
    }
    return {"", Face::echo_info};
}

template <class... F> struct overloaded : F... { using F::operator()...; };

} // namespace

int EchoArea::height() const noexcept {
    if (const auto* p = std::get_if<echo::Prompt>(&state))
        return 1 + (p->completions ? p->completions->height() : 0);
    return 1;
}

Element EchoArea::view() const {
    using namespace maya::dsl;
    const auto one_row = maya::dsl::height(1);   // EchoArea::height() shadows the pipe
    Runs keys_r;
    if (!keys.empty()) keys_r.add(keys, Face::echo_hint).add(" ");

    return std::visit(overloaded{
        [&](const echo::Idle&) -> Element {
            return (h(spacer(), std::move(keys_r).element()) | one_row |
                    region(target::EchoArea{})).build();
        },
        [&](const echo::Message& m) -> Element {
            const Look l = look(m.severity);
            Runs r;
            if (!l.icon.empty()) r.add(l.icon, l.face).add(" ");
            r.add(m.text, l.face);
            return (h(std::move(r).element(), spacer(), std::move(keys_r).element()) | one_row |
                    region(target::EchoArea{})).build();
        },
        [&](const echo::Prompt& p) -> Element {
            Minibuffer mb = p.minibuffer;
            mb.ix = ix;
            if (!p.completions) return mb.view();
            Completions c = *p.completions;
            c.ix = ix;
            return v(mb, c).build();
        },
    }, state);
}

} // namespace eemacs::tui
