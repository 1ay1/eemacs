#pragma once
// What the charts, the trees and the sequence diagram share on top of
// diagram_detail.hpp: the lines every kind may start with, tones, and a place
// for a text beside a point. Private to core.

#include "diagram_detail.hpp"

#include <algorithm>

namespace eemacs::core::diagram {

inline constexpr std::string_view kNothing = "There is nothing in this diagram yet", kTooLarge = "This diagram is too large to draw";

/// The lines any kind may hold: its title, and what is said to screen readers.
class Prelude {
public:
    std::string title;
    explicit Prelude(const Source& s) : title(s.title) {}
    /// Whether `l` was one of them.
    [[nodiscard]] bool takes(const Line& l) {
        const std::string_view t = l.text;
        if (inside_) { inside_ = t.find('}') == std::string_view::npos; return true; }
        if (t.starts_with("accTitle")) return true;
        if (t.starts_with("accDescr")) {   // one line after a colon, or many between braces
            inside_ = t.find('{') != std::string_view::npos && t.find('}') == std::string_view::npos;
            return true;
        }
        for (const std::string_view w : {"title:", "title"})
            if (t == w || (t.starts_with(w) && (w.back() == ':' || t[w.size()] == ' ' || t[w.size()] == '\t'))) {
                if (const std::string v = unquote(t.substr(w.size())); !v.empty()) title = v;
                return true;
            }
        return false;
    }
private:
    bool inside_ = false;
};

/// The i-th of as many tones as it takes: the theme's, then the same ones paler.
[[nodiscard]] inline std::string tone(const FigureStyle& st, int i) {
    const int n = len(st.tones), round = (i / n) % 3;
    return round == 0 ? st.tones[i % n] : mix(st.tones[i % n], round == 1 ? st.ground : st.ink, 0.38);
}

/// A tone thinned into the ground: something to write on.
[[nodiscard]] inline std::string tint(const FigureStyle& st, std::string_view tone, double much) { return mix(st.ground, tone, much); }

/// A colour of the user's as a ground under the theme's text: thinned until that can be read.
[[nodiscard]] inline std::string backdrop(const FigureStyle& st, std::string_view colour, double alpha) {
    std::string c = mix(st.ground, colour, std::clamp(alpha, 0.0, 1.0));
    for (int i = 0; i < 8 && contrast(st.ink, c) < 5; ++i) c = mix(c, st.ground, 0.35);
    return c;
}

/// A label drawn from its top left corner.
inline void text_from(Canvas& c, double x, double top, const Label& l, const std::string& colour) {
    c.text({x, top + l.h / 2}, l, colour, Anchor::start);
}

/// Boxes already taken, and a free place for one more beside a point.
class Places {
public:
    void take(const Box& b) { if (boxes_.size() < 600) boxes_.push_back(b); }
    [[nodiscard]] bool free(const Box& b) const { return std::ranges::none_of(boxes_, [&](const Box& o) { return o.meets(b); }); }
    /// Beside a dot of radius `r`: over it, then right, left, under it, then further away; inside `room`.
    [[nodiscard]] std::optional<Pt> beside(Pt at, double r, double w, double h, const Box& room) {
        for (const double out : {0.0, h * 0.8, h * 1.6}) {
            const double dy = r + 3 + h / 2 + out, dx = r + 5 + w / 2;
            for (const Pt p : {Pt{at.x, at.y - dy}, Pt{at.x + dx, at.y - out}, Pt{at.x - dx, at.y - out}, Pt{at.x, at.y + dy}, Pt{at.x + dx, at.y + out}, Pt{at.x - dx, at.y + out}}) {
                const Box b = round_pt(p, w, h);
                if (b.x < room.x || b.y < room.y || b.right() > room.right() || b.bottom() > room.bottom() || !free(b)) continue;
                take(b);
                return p;
            }
        }
        return std::nullopt;
    }
private:
    std::vector<Box> boxes_;
};

} // namespace eemacs::core::diagram
