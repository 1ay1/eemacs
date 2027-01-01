// eemacs::pictures — SVG, by mayag's rasteriser, once it is known that the
// drawing is no larger than it looks.

#include "parts.hpp"

#include <mayag/image/svg.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace eemacs::pictures {

namespace {

namespace io = mayag::imageio;
using Element = io::svg_detail::Element;

constexpr double kMostDrawn = 2'000'000;       // elements, each time one is used
constexpr double kMostCanvas = 16'000'000;     // pixels drawn at; larger ones are enlarged

/// A few lines can say "ten of these, each ten of those" until no computer
/// is done drawing it: how many elements it comes to is counted first.
class Weight {
  public:
    explicit Weight(const Element& root) { gather(root); }

    [[nodiscard]] bool too_much() const {
        std::vector<double> now(parts_.size()), before(parts_.size());
        for (int depth = 0; depth < 48; ++depth) {
            for (std::size_t i = 0; i < parts_.size(); ++i) {
                double n = parts_[i].own;
                for (const std::string_view to : parts_[i].uses)
                    if (const auto it = ids_.find(to); it != ids_.end()) n += before[it->second];
                now[i] = std::min(n, kMostDrawn * 2);
            }
            if (now == before) break;
            std::swap(now, before);
        }
        return bomb_ || before[0] > kMostDrawn;
    }

  private:
    struct Part { double own = 0; std::vector<std::string_view> uses{}; };
    std::vector<Part> parts_{};   // the whole, then everything with a name
    std::map<std::string_view, std::size_t> ids_{};
    std::vector<std::size_t> open_{};
    bool bomb_ = false;

    void gather(const Element& e) {
        const std::string* const id = open_.empty() ? nullptr : e.attr("id");
        const bool part = open_.empty() || id != nullptr;
        if (part) {
            if (id != nullptr) ids_.try_emplace(*id, parts_.size());
            open_.push_back(parts_.size());
            parts_.emplace_back();
        }
        for (const std::size_t i : open_) parts_[i].own += 1;
        for (const auto& [name, value] : e.attrs) {
            const std::string_view v = value;
            if (v.starts_with("data:image/png;base64")) bomb_ = bomb_ || is_bomb(v);
            const bool link = name == "href" || name == "xlink:href";
            const auto at = link ? (v.starts_with('#') ? 0 : v.npos) : v.find("url(#");
            if (at == v.npos) continue;
            std::string_view to = v.substr(at + (link ? 1 : 5));
            to = to.substr(0, link ? to.npos : to.find(')'));
            for (const std::size_t i : open_) parts_[i].uses.push_back(to);
        }
        for (const auto& kid : e.kids) gather(*kid);
        if (part) open_.pop_back();
    }
    [[nodiscard]] static bool is_bomb(std::string_view v) {
        if (v.size() < 100'000) return false;
        std::vector<std::uint8_t> bytes;
        std::uint32_t got = 0;
        int bits = 0;
        for (const char c : v.substr(std::min(v.find(','), v.size()))) {
            const int d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
            if (d < 0) continue;
            got = got << 6 | static_cast<std::uint32_t>(d);
            if ((bits += 6) >= 8) bytes.push_back(static_cast<std::uint8_t>(got >> (bits -= 8)));
        }
        return png_bomb(bytes);
    }
};

/// A drawing that names no colour is drawn in the text's (Emacs's icons are:
/// black, they would be lost on a dark theme).
[[nodiscard]] std::string inked(std::string b, std::string_view ink) {
    const auto at = b.find("<svg");
    const auto end = at == b.npos ? b.npos : b.find('>', at);
    if (ink.empty() || end == b.npos) return b;
    const std::string_view root = std::string_view(b).substr(at, end - at);
    std::string add;
    if (root.find(" color=") == root.npos) add += " color=\"" + std::string(ink) + "\"";
    if (root.find("fill") == root.npos) add += " fill=\"" + std::string(ink) + "\"";
    return b.insert(at + 4, add);
}

} // namespace

Size svg_size(Bytes b) {
    const auto v = io::svg_size(text(b));
    if (!v || !(v->x > 0 && v->y > 0 && v->x < 1e6f && v->y < 1e6f)) return std::nullopt;
    return sized(std::max(1l, std::lround(v->x)), std::max(1l, std::lround(v->y)));
}

Picture svg(Bytes b, int w, int h, const Inks& inks) {
    const std::string s = inked(std::string(text(b)), inks.ink);
    const auto own = io::svg_size(s);
    const auto root = io::svg_detail::XmlReader(s).root();
    if (!own || !root || !(own->x > 0 && own->y > 0) || Weight(*root).too_much()) return {};
    const double ow = static_cast<double>(own->x), oh = static_cast<double>(own->y);
    double tw = w, th = h;
    if (w <= 0 && h <= 0) { tw = ow; th = oh; }
    else if (w <= 0) tw = th * ow / oh;
    else if (h <= 0) th = tw * oh / ow;
    if (!(tw < 1e6 && th < 1e6)) return {};
    const long long iw = std::max(1ll, std::llround(tw)), ih = std::max(1ll, std::llround(th));
    if (!fits(iw, ih)) return {};
    const double small = std::min({1.0, std::sqrt(kMostCanvas / static_cast<double>(iw * ih)), 8192.0 / static_cast<double>(std::max(iw, ih))});
    const auto side = [&](long long v) { return std::max(1, static_cast<int>(static_cast<double>(v) * small)); };
    io::DecodedImage d = io::render_svg(s, side(iw), side(ih));
    if (!d.ok()) return {};
    Picture p{.w = d.width, .h = d.height, .rgba = std::move(d.rgba)};
    return p.w == iw && p.h == ih ? p : scaled(p, static_cast<int>(iw), static_cast<int>(ih));
}

} // namespace eemacs::pictures
