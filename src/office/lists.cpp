#include "lists.hpp"
#include "parts.hpp"

#include <algorithm>

namespace eemacs::office {

std::optional<std::string> Lists::next(const std::string& id, int level) {
    const auto it = of.find(id);
    if (it == of.end()) return std::nullopt;
    const auto l = static_cast<std::size_t>(level);
    const Levels& ls = it->second;
    auto& now = at[shape[id]];
    if (begun.insert(shape[id]).second) for (std::size_t i = 0; i < 9; ++i) now[i] = ls[i].start - 1;
    ++now[l];
    for (std::size_t i = l + 1; i < 9; ++i) now[i] = ls[i].start - 1;
    if (ls[l].format == "bullet") return "";
    if (ls[l].format == "none") return std::nullopt;
    std::string out;
    const std::string& t = ls[l].text;
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (t[i] != '%' || i + 1 == t.size() || t[i + 1] < '1' || t[i + 1] > '9') { out += t[i]; continue; }
        const auto k = static_cast<std::size_t>(t[++i] - '1');
        out += numeral(std::max(now[k], k < l ? ls[k].start : now[k]), ls[k].format);
    }
    return out;
}

} // namespace eemacs::office
