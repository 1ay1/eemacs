// eemacs::app — gradients as pictures (gradient.hpp).

#include "gradient.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

namespace eemacs::app {

namespace {

struct Stop { std::array<float, 4> c{}; float at = 0; };   // premultiplied

/// The colour at each of many steps from the first stop to the last: a lookup
/// a pixel, whatever the stops.
constexpr std::size_t kSteps = 2048;

} // namespace

mayag::ImageData decode_gradient(std::string_view s, int w, int h) {
    mayag::ImageData img;
    std::vector<std::string_view> words;
    while (!s.empty()) {
        const auto e = s.find(' ');
        if (e != 0) words.push_back(s.substr(0, e));
        s = e == std::string_view::npos ? std::string_view{} : s.substr(e + 1);
    }
    if (words.size() < 12 || w <= 0 || h <= 0 || static_cast<long long>(w) * h > 64'000'000) return img;
    const auto num = [&](std::size_t i) {
        double v = 0;
        (void)std::from_chars(words[i].data(), words[i].data() + words[i].size(), v);
        return static_cast<float>(v);
    };
    const std::string_view kind = words[1];
    const bool again = words[2] == "1";
    const float bw = num(3), bh = num(4), angle = num(5), cx = num(6), cy = num(7), rx = num(8), ry = num(9);
    std::vector<Stop> stops;
    for (std::size_t i = 10; i + 1 < words.size(); i += 2) {
        std::uint32_t argb = 0;
        (void)std::from_chars(words[i].data(), words[i].data() + words[i].size(), argb);
        const float a = static_cast<float>(argb >> 24) / 255.0f;
        stops.push_back({{static_cast<float>(argb >> 16 & 255) * a, static_cast<float>(argb >> 8 & 255) * a, static_cast<float>(argb & 255) * a, a}, num(i + 1)});
    }
    if (stops.empty() || bw <= 0 || bh <= 0) return img;

    const float lo = stops.front().at, hi = stops.back().at, span = std::max(hi - lo, 1e-6f);
    // where a colour starts at once (two stops in one place) the edge is a pixel wide, not a step's
    const float dx = std::sin(angle), dy = -std::cos(angle), len = std::max(0.01f, std::abs(bw * dx) + std::abs(bh * dy));
    const auto at = [&](float t) {
        if (again) t = lo + (t - lo) - std::floor((t - lo) / span) * span;
        if (t <= stops.front().at) return stops.front().c;
        if (t >= stops.back().at) return stops.back().c;
        const auto b = std::ranges::upper_bound(stops, t, {}, &Stop::at);
        const Stop& q = *b;
        const Stop& p = *(b - 1);
        const float k = (t - p.at) / std::max(q.at - p.at, 1e-6f);
        std::array<float, 4> c{};
        for (std::size_t i = 0; i < 4; ++i) c[i] = p.c[i] + (q.c[i] - p.c[i]) * k;
        return c;
    };
    std::vector<std::array<float, 4>> ramp;
    bool sudden = again;
    for (std::size_t i = 1; i < stops.size(); ++i) sudden = sudden || stops[i].at - stops[i - 1].at < 2.0f * span / static_cast<float>(kSteps);
    if (!sudden)
        for (std::size_t i = 0; i <= kSteps; ++i) ramp.push_back(at(lo + span * static_cast<float>(i) / static_cast<float>(kSteps)));
    const auto place = [&](float x, float y) {
        if (kind == "linear") return ((x - bw / 2) * dx + (y - bh / 2) * dy) / len + 0.5f;
        if (kind == "radial") return std::hypot((x - cx) / rx, (y - cy) / ry);
        const float turn = (std::atan2(x - cx, cy - y) - angle) / (2 * std::numbers::pi_v<float>);
        return turn - std::floor(turn);
    };

    img.width = w;
    img.height = h;
    img.rgba.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    std::uint8_t* out = img.rgba.data();
    const float sx = bw / static_cast<float>(w), sy = bh / static_cast<float>(h);
    constexpr std::array<std::array<float, 2>, 4> kSamples{{{0.125f, 0.375f}, {0.625f, 0.125f}, {0.375f, 0.875f}, {0.875f, 0.625f}}};
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x, out += 4) {
            std::array<float, 4> c{};
            if (sudden) {
                for (const auto& o : kSamples) {
                    const auto one = at(place((static_cast<float>(x) + o[0]) * sx, (static_cast<float>(y) + o[1]) * sy));
                    for (std::size_t i = 0; i < 4; ++i) c[i] += one[i] / 4;
                }
            } else {
                const float t = (place((static_cast<float>(x) + 0.5f) * sx, (static_cast<float>(y) + 0.5f) * sy) - lo) / span;
                c = ramp[static_cast<std::size_t>(std::clamp(t, 0.0f, 1.0f) * static_cast<float>(kSteps) + 0.5f)];
            }
            const float a = std::max(c[3], 1e-6f);
            // (a little unevenness, so a long soft ramp shows no steps)
            const float noise = static_cast<float>((x * 13 + y * 7 + (x ^ y) * 3) & 15) / 16.0f;
            for (std::size_t i = 0; i < 3; ++i) out[i] = static_cast<std::uint8_t>(std::clamp(c[i] / a + noise, 0.0f, 255.0f));
            out[3] = static_cast<std::uint8_t>(std::clamp(c[3] * 255.0f + 0.5f, 0.0f, 255.0f));
        }
    return img;
}

} // namespace eemacs::app
