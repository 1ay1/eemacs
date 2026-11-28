#include <eemacs/tui/core/chip.hpp>

#include <maya/element/builder.hpp>

namespace eemacs::tui {

Element chip(Element e, std::optional<Target> t) {
    Element out = maya::detail::box().shrink(0.f)(std::move(e));
    if (t)
        if (auto* b = maya::as_box(out)) b->hit_id = encode(*t);
    return out;
}

Element chip(Runs r, std::optional<Target> t) { return chip(std::move(r).element(), t); }

} // namespace eemacs::tui
