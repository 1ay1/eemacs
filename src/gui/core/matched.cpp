#include <eemacs/gui/core/matched.hpp>

#include <algorithm>
#include <string>

namespace eemacs::gui {

mayag::Node matched_text(std::string_view s, const std::vector<int>& matches, float size,
                         mayag::var::Token base, mayag::var::Token hit, bool mono) {
    using namespace mayag::dsl;
    std::vector<mayag::Node> runs;
    std::string cur;
    bool cur_hit = false;
    const auto flush = [&] {
        if (cur.empty()) return;
        auto t = text_owned(std::move(cur)) | font(size) | fg(cur_hit ? hit : base);
        mayag::Node n = cur_hit ? (std::move(t) | bold).build() : std::move(t).build();
        if (mono) n.style().text.family = mayag::FontFamily::mono;
        runs.push_back(std::move(n));
        cur.clear();
    };
    int cp = 0;
    for (std::size_t i = 0; i < s.size(); ++cp) {
        std::size_t j = i + 1;
        while (j < s.size() && (static_cast<unsigned char>(s[j]) & 0xC0) == 0x80) ++j;
        const bool is_hit = std::ranges::contains(matches, cp);
        if (is_hit != cur_hit) { flush(); cur_hit = is_hit; }
        cur.append(s.substr(i, j - i));
        i = j;
    }
    flush();
    return (h_list(std::move(runs)) | min_size(0, 0) | clip).build();
}

} // namespace eemacs::gui
