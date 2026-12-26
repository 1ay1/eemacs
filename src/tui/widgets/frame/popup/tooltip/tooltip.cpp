#include <eemacs/tui/widgets/frame/popup/tooltip/tooltip.hpp>

#include <algorithm>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

std::vector<std::string> wrap_words(std::string_view s, int cols) {
    std::vector<std::string> out;
    std::string line;
    std::size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && s[i] == ' ') ++i;
        if (i >= s.size()) break;
        std::size_t j = s.find(' ', i);
        if (j == std::string_view::npos) j = s.size();
        const std::string_view word = s.substr(i, j - i);
        if (!line.empty() && width_of(line) + 1 + width_of(word) > cols) {
            out.push_back(std::move(line));
            line.clear();
        }
        if (!line.empty()) line += ' ';
        line += word;
        i = j;
    }
    if (!line.empty() || out.empty()) out.push_back(std::move(line));
    return out;
}

namespace {

struct Laid {
    std::vector<std::string> title, body;
    int                      inner = 0;   // text columns
};

[[nodiscard]] Laid lay_out(const Tooltip& t) {
    const int cap = std::max(8, t.max_width - 4);
    Laid l;
    if (t.title) l.title = wrap_words(*t.title, cap);
    for (const auto& para : t.body)
        for (auto& ln : wrap_words(para, cap)) l.body.push_back(std::move(ln));
    for (const auto& s : l.title) l.inner = std::max(l.inner, width_of(s));
    for (const auto& s : l.body) l.inner = std::max(l.inner, width_of(s));
    l.inner = std::max(l.inner, width_of(t.footer));
    l.inner = std::min(l.inner, cap);
    return l;
}

} // namespace

Extent Tooltip::extent() const noexcept {
    const Laid l = lay_out(*this);
    const int rule = !l.title.empty() && (!l.body.empty() || !footer.empty()) ? 1 : 0;
    const int h = static_cast<int>(l.title.size() + l.body.size()) + rule + (footer.empty() ? 0 : 1);
    return {l.inner + 4, h + 2};
}

Element Tooltip::view() const {
    using namespace maya::dsl;
    const Laid l = lay_out(*this);
    const int inner = l.inner;
    const maya::Style bg = style(Face::popup);
    std::vector<Element> lines;
    for (const auto& s : l.title)
        lines.push_back(Runs(bg).pad(1).add(ellipsize(s, inner), bg + title_face).pad_to(inner + 2).element());
    if (!l.title.empty() && (!l.body.empty() || !footer.empty())) {
        std::string rule;
        for (int c = 0; c < inner + 2; ++c) rule += "\u2500";
        lines.push_back(Runs(bg + Face::popup_border).add(rule).element());
    }
    for (const auto& s : l.body)
        lines.push_back(Runs(bg).pad(1).add(ellipsize(s, inner)).pad_to(inner + 2).element());
    if (!footer.empty())
        lines.push_back(Runs(bg).pad(1).add(ellipsize(footer, inner), bg + Face::shadow).pad_to(inner + 2).element());
    return (maya::detail::vstack()
                .border(maya::BorderStyle::Round, fg_of(Face::popup_border))
                .bg(bg_of(Face::popup))(std::move(lines)) |
            region(target::Tooltip{}))
        .build();
}

} // namespace eemacs::tui
