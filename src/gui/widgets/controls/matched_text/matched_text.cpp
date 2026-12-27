#include <eemacs/gui/widgets/controls/matched_text/matched_text.hpp>

#include <algorithm>
#include <string>

namespace eemacs::gui {

Node MatchedText::view(const Ctx&) const {
    using namespace mayag::dsl;
    std::vector<Node> runs;
    std::string cur;
    bool cur_hit = false;
    const auto flush = [&] {
        if (cur.empty()) return;
        auto t = text_owned(std::move(cur)) | font(size) | fg(cur_hit ? hit : base);
        Node n = cur_hit ? (std::move(t) | bold).build() : std::move(t).build();
        if (mono) n.style().text.family = mayag::FontFamily::mono;
        runs.push_back(std::move(n));
        cur.clear();
    };
    int cp = 0;
    for (std::size_t i = 0; i < text.size(); ++cp) {
        std::size_t j = i + 1;
        while (j < text.size() && (static_cast<unsigned char>(text[j]) & 0xC0) == 0x80) ++j;
        const bool is_hit = matches && std::ranges::contains(*matches, cp);
        if (is_hit != cur_hit) { flush(); cur_hit = is_hit; }
        cur.append(text.substr(i, j - i));
        i = j;
    }
    flush();
    return (h_list(std::move(runs)) | min_size(0, 0) | clip).build();
}

} // namespace eemacs::gui
