#include <eemacs/gui/widgets/frame/echo_area/key_caps/key_caps.hpp>

#include <eemacs/gui/widgets/controls/kbd/kbd.hpp>

namespace eemacs::gui {

Node KeyCaps::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    std::vector<Node> caps;
    if (!keys.empty()) {
        std::size_t at = 0;
        while (at < keys.size()) {
            std::size_t sp = keys.find(' ', at);
            if (sp == std::string::npos) sp = keys.size();
            caps.push_back(Kbd{.look = l, .keys = keys.substr(at, sp - at), .ink = face::fg_default}.view(c));
            at = sp + 1;
        }
        caps.push_back((text<"\u2026"> | font(l.ui) | fg(face::fg_faint)).build());
    }
    return (h_list(std::move(caps), 4) | align(mayag::Align::center)).build();
}

} // namespace eemacs::gui
