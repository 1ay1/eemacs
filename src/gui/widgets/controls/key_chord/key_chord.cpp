#include <eemacs/gui/widgets/controls/key_chord/key_chord.hpp>

#include <algorithm>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

namespace {
constexpr float kPad = 5, kGap = 3, kApart = 8;
[[nodiscard]] float cap_h(const Look& l) { return l.sp(19); }
} // namespace

std::vector<std::vector<std::string>> KeyChord::presses(std::string_view keys) {
    std::vector<std::vector<std::string>> out;
    const bool words = keys.find(", ") != std::string_view::npos || keys.find('+') != std::string_view::npos;
    const std::string_view between = words ? ", " : " ";
    while (!keys.empty()) {
        const std::size_t end = std::min(keys.find(between), keys.size());
        std::string_view press = keys.substr(0, end);
        keys.remove_prefix(std::min(end + between.size(), keys.size()));
        if (press.empty()) continue;
        std::vector<std::string> caps;
        while (!press.empty()) {   // (from the second letter on: in "Ctrl++" the last + is a key)
            const std::size_t plus = words ? std::min(press.find('+', 1), press.size()) : press.size();
            caps.emplace_back(press.substr(0, plus));
            press.remove_prefix(std::min(plus + 1, press.size()));
        }
        out.push_back(std::move(caps));
    }
    return out;
}

float KeyChord::width(const Ctx& c) const {
    float w = 0;
    for (const auto& press : presses(keys)) {
        w += w > 0 ? kApart : 0.0f;
        for (std::size_t i = 0; i < press.size(); ++i)
            w += (i ? kGap : 0.0f) + std::max(cap_h(look), look.advance(c, press[i], look.ui_small - 0.5f) + 2 * kPad);
    }
    return w;
}

Node KeyChord::view(const Ctx&) const {
    using namespace mayag::dsl;
    const float hgt = cap_h(look);
    std::vector<Node> all;
    for (const auto& press : presses(keys)) {
        std::vector<Node> caps;
        for (const auto& key : press)
            caps.push_back((h(text_owned(key) | font(look.ui_small - 0.5f) | fg(lit ? face::fg_default : face::soft)) | height(hgt) |
                            min_size(hgt, 0) | pad(0, kPad) | center | radius(corner(5)) |
                            bg(face::fade(face::fg_default, lit ? 0.13f : 0.08f)))
                               .build());
        all.push_back(h_list(std::move(caps), kGap).build());
    }
    return (h_list(std::move(all), kApart) | align(mayag::Align::center)).build();
}

} // namespace eemacs::gui
