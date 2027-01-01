// Pies, Gantt charts and mindmaps in letters: rows of bars, and a tree.

#include "diagram_letters.hpp"

#include <array>
#include <cmath>

namespace eemacs::core::diagram {

namespace {

/// `s` in at most `most` cells.
[[nodiscard]] std::string cut(std::string_view s, int most, const Wide& wide) {
    if (wide(s) <= most) return std::string(s);
    std::string out;
    int w = 0;
    for (std::size_t i = 0; i < s.size();) {
        std::size_t n = 1;
        while (i + n < s.size() && (static_cast<unsigned char>(s[i + n]) & 0xC0) == 0x80) ++n;
        const int g = wide(s.substr(i, n));
        if (w + g > most - 1) break;
        out += s.substr(i, n), w += g, i += n;
    }
    return out + "…";
}

} // namespace

Letters letters_of(const Bars& b, int most, const Wide& wide) {
    if (b.bars.empty() || b.bars.size() > 400) return {};
    int names = 0, notes = 0;
    for (const auto& r : b.bars) {
        const int in = b.first.empty() || r.look == Bars::Look::heading ? 0 : 1;   // a task stands under its section
        names = std::max(names, wide(r.name) + in), notes = std::max(notes, wide(r.note));
    }
    names = std::min(names, most * 2 / 5);
    const int from = names + 2, room = std::min(50, most - from - (notes > 0 ? notes + 2 : 0));
    if (room < 8) return {};
    Sheet p(most, len(b.bars) + 2, wide);
    int y = 0;
    for (const auto& r : b.bars) {
        if (r.look == Bars::Look::heading) { p.put(0, y++, cut(r.name, names, wide), Tone::strong); continue; }
        const int in = b.first.empty() ? 0 : 1;
        p.put(in, y, cut(r.name, names - in, wide), Tone::text);
        // to the eighth of a cell at the right end
        const double a = std::clamp(r.from, 0.0, 1.0) * room, z = std::clamp(r.to, 0.0, 1.0) * room;
        const int first = std::min(static_cast<int>(a), room - 1);
        if (r.look == Bars::Look::point) p.put(from + first, y, "◆", Tone::mark);
        else {
            const std::string_view fill = r.look == Bars::Look::done ? "░" : r.look == Bars::Look::active || r.look == Bars::Look::critical || b.first.empty() ? "█" : "▒";
            const Tone tone = r.look == Bars::Look::done ? Tone::line : r.look == Bars::Look::critical ? Tone::strong : Tone::mark;
            const int whole = static_cast<int>(z);
            for (int x = first; x < std::max(whole, first + (b.first.empty() ? 0 : 1)); ++x) p.put(from + x, y, fill, tone);
            constexpr std::array<std::string_view, 8> kPart{"", "▏", "▎", "▍", "▌", "▋", "▊", "▉"};
            if (const auto part = kPart[static_cast<std::size_t>((z - whole) * 8)]; b.first.empty() && !part.empty() && whole < room) p.put(from + whole, y, part, tone);
            else if (b.first.empty() && whole == 0 && r.to > 0) p.put(from, y, kPart[1], tone);
        }
        if (!r.note.empty()) p.put(from + room + 2 + notes - wide(r.note), y, r.note, Tone::label);
        ++y;
    }
    if (!b.first.empty()) {
        for (int x = 0; x < room; ++x) p.put(from + x, y, x == 0 ? "└" : x == room - 1 ? "┘" : "─", Tone::group);
        const int w = wide(b.last);
        p.put(from, y + 1, b.first, Tone::label);
        if (wide(b.first) + w + 2 <= room) p.put(from + room - w, y + 1, b.last, Tone::label);
    }
    return p.done();
}

Letters letters_of(const std::vector<Twig>& t, int most, const Wide& wide) {
    if (t.empty() || t.size() > 600) return {};
    Sheet p(most, len(t), wide);
    std::vector<char> goes_on;             // for each depth: does another branch come below on it?
    const auto more = [&](int i) {
        for (int k = i + 1; k < len(t) && t[k].depth >= t[i].depth; ++k) if (t[k].depth == t[i].depth) return true;
        return false;
    };
    for (int i = 0; i < len(t); ++i) {
        const int d = t[i].depth;
        goes_on.resize(static_cast<std::size_t>(d) + 1);
        goes_on[static_cast<std::size_t>(d)] = more(i);
        const int x = d * 3;
        if (x + 6 > most) return {};
        for (int k = 1; k < d; ++k) if (goes_on[static_cast<std::size_t>(k)]) p.put(k * 3 - 3 + 1, i, "│", Tone::line);
        if (d > 0) p.put(x - 2, i, goes_on[static_cast<std::size_t>(d)] ? "├─" : "╰─", Tone::line);
        p.put(d > 0 ? x + 1 : 0, i, cut(t[i].text, most - x - 1, wide), d == 0 ? Tone::strong : Tone::text);
    }
    return p.done();
}

} // namespace eemacs::core::diagram
