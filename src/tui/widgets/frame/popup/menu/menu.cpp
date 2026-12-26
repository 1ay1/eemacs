#include <eemacs/tui/widgets/frame/popup/menu/menu.hpp>

#include <algorithm>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/glyphs.hpp>
#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/face/face.hpp>

namespace eemacs::tui {

namespace {

template <class... F> struct overloaded : F... { using F::operator()...; };

constexpr int kCheckCol = 2;   // "✓ "
constexpr int kPadX = 1;

[[nodiscard]] std::string_view check_glyph(menu::Check c) noexcept {
    switch (c) {
        case menu::Check::on:        return "\u2713";   // ✓
        case menu::Check::radio_on:  return "\u25C9";   // ◉
        case menu::Check::radio_off: return "\u25CB";   // ○
        default:                     return " ";
    }
}

struct Widths { int label = 0, keys = 0; };

[[nodiscard]] Widths measure(const std::vector<menu::Entry>& es) {
    Widths w;
    for (const auto& e : es)
        std::visit(overloaded{
            [&](const menu::Item& it) {
                w.label = std::max(w.label, width_of(it.label) + (it.submenu ? 2 : 0));
                w.keys = std::max(w.keys, width_of(it.keys));
            },
            [&](const menu::Header& h) { w.label = std::max(w.label, width_of(h.label)); },
            [](const menu::Separator&) {},
        }, e);
    return w;
}

} // namespace

Extent Menu::extent() const noexcept {
    const Widths w = measure(entries);
    const int inner = kPadX + kCheckCol + w.label + (w.keys ? 4 + w.keys : 0) + kPadX;
    return {std::max(inner, 12) + 2, static_cast<int>(entries.size()) + 2};
}

Element Menu::view() const {
    using namespace maya::dsl;
    const Widths w = measure(entries);
    const int inner = extent().w - 2;
    const maya::Style bg = style(Face::menu);

    std::vector<Element> rows;
    for (std::size_t k = 0; k < entries.size(); ++k) {
        const int i = static_cast<int>(k);
        const Target t = target::MenuItem{id, static_cast<std::uint8_t>(k)};
        rows.push_back(std::visit(overloaded{
            [&](const menu::Item& it) -> Element {
                const bool sel = it.enabled && (selected == i || ix.hot(t));
                const maya::Style b = sel ? style(Face::menu_selected)
                                    : it.enabled ? bg : bg + Face::menu_disabled;
                Runs r(b);
                r.pad(kPadX);
                r.add(check_glyph(it.check), sel ? b : b + Face::menu_check).pad(1);
                r.add(it.label);
                if (it.submenu) {
                    r.pad_to(kPadX + kCheckCol + w.label - 1);
                    r.add(glyph::tri_right, sel ? b : b + Face::menu_key);
                }
                if (!it.keys.empty()) {
                    r.pad_to(inner - kPadX - width_of(it.keys));
                    r.add(it.keys, sel ? b : b + Face::menu_key);
                }
                r.pad_to(inner);
                return chip(std::move(r), t);
            },
            [&](const menu::Separator&) -> Element {
                Runs r(bg + Face::menu_key);
                std::string line;
                for (int c = 0; c < inner; ++c) line += glyph::hbar;
                r.add(line);
                return std::move(r).element();
            },
            [&](const menu::Header& hd) -> Element {
                Runs r(bg);
                r.pad(kPadX).add(hd.label, bg + Face::popup_title).pad_to(inner);
                return std::move(r).element();
            },
        }, entries[k]));
    }
    return maya::detail::vstack()
        .border(maya::BorderStyle::Round, fg_of(Face::menu_border))
        .bg(bg_of(Face::menu))(std::move(rows));
}

} // namespace eemacs::tui
