#include <eemacs/gui/widgets/frame/window_tree/window/media/time_line/time_line.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

namespace {
struct Bars { std::vector<mayag::DrawList::RectFill> of; float w = 1, h = 1; };
} // namespace

Node TimeLine::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const auto& s = *state;
    const auto& n = *s.now;
    const EmacsTheme& th = *look.theme;
    const double length = std::max(n.length, 0.001), at = s.hold == MediaState::Hold::line ? s.held : n.at;
    const auto x_of = [&](double t) { return static_cast<float>(std::clamp(t / length, 0.0, 1.0)) * size.x; };
    const auto faint = th.fg_default.fade(0.22f), full = th.fg_accent;
    const bool held = under.has_value() || s.hold == MediaState::Hold::line;
    const float grown = size.y / Media::kLineH, mid = size.y * 0.53f, played = x_of(at);

    auto d = std::make_shared<Bars>();
    d->w = size.x, d->h = size.y;
    if (n.from >= 0) d->of.push_back({mayag::Rect{x_of(n.from), mid - 12 * grown, std::max(2.0f, x_of(n.to > n.from ? n.to : length) - x_of(n.from)), 24 * grown}, th.fg_accent.fade(0.20f)});
    if (!s.wave.empty()) {
        constexpr float kStep = 3;
        const int count = std::max(1, static_cast<int>(size.x / kStep));
        for (int i = 0; i < count; ++i) {
            const auto from = static_cast<std::size_t>(i) * s.wave.size() / static_cast<std::size_t>(count);
            const auto to = std::max(from + 1, static_cast<std::size_t>(i + 1) * s.wave.size() / static_cast<std::size_t>(count));
            float loud = 0;
            for (auto k = from; k < std::min(to, s.wave.size()); ++k) loud = std::max(loud, s.wave[k]);
            const float tall = std::max(2.0f, loud * 26 * grown), x = static_cast<float>(i) * kStep;
            d->of.push_back({mayag::Rect{x, mid - tall / 2, kStep - 1, tall}, x < played ? full : faint});
        }
    } else {
        // between one chapter and the next a gap
        const float tall = (held ? 5.0f : 3.0f) * grown;
        std::vector<double> ends;
        for (const auto& ch : n.chapters) if (ch.at > 0.5 && ch.at < length) ends.push_back(ch.at);
        ends.push_back(length);
        float from = 0;
        for (const double e : ends) {
            const float to = x_of(e), stop = e < length ? to - 2 : to;
            if (stop > from) d->of.push_back({mayag::Rect{from, mid - tall / 2, stop - from, tall}, faint});
            if (std::min(stop, played) > from) d->of.push_back({mayag::Rect{from, mid - tall / 2, std::min(stop, played) - from, tall}, full});
            from = to;
        }
    }
    if (under) d->of.push_back({mayag::Rect{x_of(*under) - 0.5f, mid - 10 * grown, 1, 20 * grown}, th.fg_default.fade(0.7f)});

    mayag::Style st;
    st.layout.width = mayag::px(size.x);
    st.layout.height = mayag::px(size.y);
    std::vector<Node> layers;
    layers.push_back(Node::make_canvas(
        [](mayag::DrawList& dl, const mayag::Rect& f, const void* u) {
            const auto& b = *static_cast<const Bars*>(u);
            dl.fill_rects(b.of, f.origin, {f.width() / b.w, f.height() / b.h});
        },
        std::shared_ptr<const void>(std::move(d)), std::move(st)));
    if (s.wave.empty()) {
        const float r = (held ? 6.5f : 4.5f) * grown;
        layers.push_back((box() | mayag::dsl::size(2 * r, 2 * r) | radius(r) | bg(face::fg_accent) | absolute(played - r, mid - r)).build());
    }
    const std::string where = eemacs::media::clock(at, n.length) + " of " + eemacs::media::clock(n.length);
    (void)c;
    return (z(std::move(layers)) | mayag::dsl::size(size.x, size.y) | pointer_cursor | on(Target{target::MediaPart{window, 0}}) |
            role(mayag::a11y::Role::slider) | label("Time: " + where)).build();
}

} // namespace eemacs::gui
