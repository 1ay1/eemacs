#include <eemacs/gui/widgets/frame/window_tree/window/find_page/match_line/match_line.hpp>

#include <algorithm>
#include <string_view>
#include <vector>

#include <eemacs/gui/core/text.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node MatchLine::view(const Ctx&) const {
    using namespace mayag::dsl;
    if (!row) return (box() | size(0, 0)).build();
    const Look& l = look;
    const auto& r = *row;
    std::vector<Node> runs;
    // text between the matches, in the colours of its language
    const auto plain = [&](std::string_view s) {
        const auto put = [&](std::string_view part, mayag::var::Token ink) {
            if (!part.empty()) runs.push_back((text_owned(std::string(part)) | font(l.code - 1) | monospace | fg(ink)).build());
        };
        const auto rest = selected ? face::fg_default : face::fg_dim;
        std::size_t p = static_cast<std::size_t>(s.data() - r.text.data());
        const std::size_t end = p + s.size();
        const std::string_view all = r.text;
        for (const auto& k : r.colours) {
            const std::size_t b0 = std::clamp<std::size_t>(k.beg, p, end), e0 = std::clamp<std::size_t>(k.end, b0, end);
            if (e0 == b0) continue;
            put(all.substr(p, b0 - p), rest);
            put(all.substr(b0, e0 - b0), token_of(k.syntax));
            p = e0;
        }
        put(all.substr(p, end - p), rest);
    };
    int at = 0;
    const int n = col_count(r.text);
    const auto slice = [&](int a, int b) {
        const auto x = byte_of_col(r.text, a), y = byte_of_col(r.text, b);
        return std::string_view(r.text).substr(x, y - x);
    };
    for (const auto& [b0, e0] : r.spans) {
        const int b = std::clamp(b0, at, n), e = std::clamp(e0, b, n);
        plain(slice(at, b));
        auto hit = text_owned(std::string(slice(b, e))) | font(l.code - 1) | monospace;
        if (with) {
            runs.push_back((h(std::move(hit) | strikethrough | fg(face::fg_error)) | radius(corner(3)) | bg(face::fade(face::fg_error, 0.14f))).build());
            if (!with->empty())
                runs.push_back((h(text_owned(*with) | font(l.code - 1) | monospace | fg(face::fg_success)) | radius(corner(3)) |
                                bg(face::fade(face::fg_success, 0.16f))).build());
        } else
            runs.push_back((h(std::move(hit) | fg(face::fg_default)) | radius(corner(3)) | bg(face::lazy_highlight)).build());
        at = e;
    }
    plain(slice(at, n));
    return (h_list(std::move(runs), 0) | grow() | min_size(0, 0) | clip).build();
}

} // namespace eemacs::gui
