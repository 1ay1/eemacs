// eemacs::core — Mermaid's charts: pie, xychart, quadrantChart and packet.
// (gantt has its own file, diagram_gantt.cpp.)

#include "diagram_kit.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>

namespace eemacs::core::diagram {

namespace {

constexpr double kPi = std::numbers::pi;

/// A text in quotes at the start of `s`, or nothing; `s` moved past it.
[[nodiscard]] std::optional<std::string> take_quoted(std::string_view& s) {
    s = trim(s);
    if (s.empty() || (s.front() != '"' && s.front() != '\'')) return std::nullopt;
    const auto end = s.find(s.front(), 1);
    std::string out(s.substr(1, end == std::string_view::npos ? end : end - 1));
    s = end == std::string_view::npos ? std::string_view{} : trim(s.substr(end + 1));
    return out;
}

/// The largest "round" step that parts `range` into about `count`.
[[nodiscard]] double nice_step(double range, int count) {
    if (!(range > 1e-300) || !std::isfinite(range)) return 1;
    const double raw = range / count, ten = std::pow(10, std::floor(std::log10(raw)));
    for (const double m : {1.0, 2.0, 2.5, 5.0}) if (raw <= m * ten * 1.0001) return m * ten;
    return 10 * ten;
}

/// A number on an axis whose ticks are `step` apart: as many digits as those need, millions as M.
[[nodiscard]] std::string tick_text(double v, double step, double most) {
    const double unit = most >= 1e9 ? 1e9 : most >= 1e6 ? 1e6 : 1;
    v /= unit, step /= unit;
    const int digits = std::clamp(-static_cast<int>(std::floor(std::log10(std::max(step, 1e-300)) + 1e-9)) + (std::abs(step / std::pow(10, std::floor(std::log10(std::max(step, 1e-300)) + 1e-9)) - 2.5) < 0.01 ? 1 : 0), 0, 12);
    std::array<char, 64> buf{};
    const auto [p, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), std::abs(v) < step / 1e6 ? 0.0 : v, std::chars_format::fixed, digits);
    return (ec == std::errc{} ? std::string(buf.data(), p) : num(v)) + (unit >= 1e9 ? "B" : unit >= 1e6 ? "M" : "");
}

} // namespace

// ── pie ─────────────────────────────────────────────────────────────────────

Figure draw_pie(const Source& s, const FigureStyle& st, Bars* said) {
    struct Slice { std::string name; double value; };
    std::vector<Slice> slices;
    Problem problem;
    Prelude pre(s);
    std::string_view head = s.head;
    const bool show = head.starts_with("showData");
    if (show) head = trim(head.substr(8));
    if (!head.empty() && !pre.takes({std::string(head)})) problem.say("Only showData and a title can follow \"pie\"");
    bool shown = show;
    for (const Line& l : s.lines) {
        if (pre.takes(l)) continue;
        if (l.text == "showData") { shown = true; continue; }
        const auto colon = l.text.rfind(':');
        const auto v = colon == std::string::npos ? std::nullopt : number(std::string_view(l.text).substr(colon + 1));
        const std::string name = unquote(std::string_view(l.text).substr(0, std::min(colon, l.text.size())));
        if (!v || *v < 0 || name.empty()) { problem.at(l); continue; }
        if (len(slices) >= 200) return failed(std::string(kTooLarge));
        slices.push_back({plain(name), *v});
    }
    double sum = 0;
    for (const Slice& p : slices) sum += p.value;
    if (slices.empty() || sum <= 0) return failed(!problem.text.empty() ? problem.text : slices.empty() ? "This pie has no slices yet" : "The slices of this pie add up to nothing");
    if (said) {
        for (const Slice& p : slices) said->bars.push_back({p.name, 0, p.value / sum, num(std::round(p.value / sum * 1000) / 10) + "%" + (shown ? "  " + num(p.value) : "")});
        Figure f;
        f.error = problem.text;
        return f;
    }

    Canvas c(st);
    const double px = st.px, k = px / 14, r = 118 * k;
    double angle = -kPi / 2;
    for (int i = 0; i < len(slices); ++i) {
        const double share = slices[i].value / sum, turn = share * 2 * kPi;
        if (share <= 0) continue;
        const std::string fill = tone(st, i);
        const auto on = [&](double a, double far) { return Pt{far * std::cos(a), far * std::sin(a)}; };
        const Paint p{.fill = fill, .stroke = st.ground, .width = 2};
        if (share > 0.9999) c.on(Canvas::nodes).circle({}, r, p);
        else {
            Path d;
            d.move({}).to(on(angle, r)).arc(r, r, turn > kPi, true, on(angle + turn, r)).close();
            c.on(Canvas::nodes).path(d.d(), p, {-r, -r, 2 * r, 2 * r});
        }
        // the share is written in the slice when it is wide enough there
        const std::string text = num(std::round(share * 100)) + "%";
        const double at = share > 0.9999 ? 0 : r * (share > 0.4 ? 0.55 : 0.68);
        const double room = share > 0.4 ? r : 2 * at * std::sin(turn / 2);
        if (text_width(st, text, px * 0.93, true) + 8 * k < room && px * 1.2 < room) c.on(Canvas::over).text(on(angle + turn / 2, at), text, {ink_on(fill, st), px * 0.93, true});
        angle += turn;
    }

    // the legend: names, then values and shares in columns of their own
    const int n = len(slices), rows = std::max(12, (n + 2) / 3);
    const double row = 24 * k;
    double x = r + 34 * k;
    for (int from = 0; from < n; from += rows) {
        const int to = std::min(from + rows, n);
        double name_w = 0, value_w = 0;
        std::vector<std::string> names;
        for (int i = from; i < to; ++i) {
            names.push_back(fitted(st, slices[i].name, px, px * 24));
            name_w = std::max(name_w, text_width(st, names.back(), px));
            if (shown) value_w = std::max(value_w, text_width(st, num(slices[i].value), px, true));
        }
        const double share_w = text_width(st, "00.0%", px * 0.93);
        const double value_x = x + 21 * k + name_w + (shown ? 22 * k + value_w : 0), share_x = value_x + 18 * k + share_w;
        for (int i = from; i < to; ++i) {
            const double y = (i - from - (std::min(n, rows) - 1) / 2.0) * row;
            c.on(Canvas::nodes).rect({x, y - 6 * k, 12 * k, 12 * k}, 3.5 * k, {.fill = tone(st, i)});
            c.on(Canvas::over).text({x + 21 * k, y}, names[i - from], {st.ink, px, false, false, false, Anchor::start});
            if (shown) c.text({value_x, y}, num(slices[i].value), {st.ink, px, true, false, false, Anchor::end});
            c.text({share_x, y}, num(std::round(slices[i].value / sum * 1000) / 10) + "%", {st.dim, px * 0.93, false, false, false, Anchor::end});
        }
        x = share_x + 34 * k;
    }
    Figure f = c.finish(pre.title);
    f.error = problem.text;
    return f;
}

// ── xychart ─────────────────────────────────────────────────────────────────

namespace {

struct Axis { std::string title; std::vector<std::string> names; std::optional<double> lo, hi; };
struct Series { bool bar = false; std::string name; std::vector<double> values; std::vector<std::string> notes; };

/// `"title" [a, b]`, `title 0 --> 10`, `title`
[[nodiscard]] bool read_axis(std::string_view s, Axis& a) {
    if (auto q = take_quoted(s)) a.title = *q;
    const auto open = s.find('['), arrow = s.find("-->");
    if (open != std::string_view::npos) {
        if (open > 0 && !trim(s.substr(0, open)).empty()) a.title = std::string(trim(s.substr(0, open)));
        const auto close = std::min(s.rfind(']'), s.size());
        a.names.clear();
        if (close <= open) return false;
        for (const auto& n : split(s.substr(open + 1, close - open - 1), ',')) a.names.push_back(unquote(n));
        if (a.names.size() == 1 && a.names[0].empty()) a.names.clear();
        return true;
    }
    if (arrow != std::string_view::npos) {
        const auto before = trim(s.substr(0, arrow));
        const auto gap = before.find_last_of(" \t");
        const auto lo = number(gap == std::string_view::npos ? before : before.substr(gap + 1)), hi = number(s.substr(arrow + 3));
        if (gap != std::string_view::npos) a.title = std::string(trim(before.substr(0, gap)));
        if (!lo || !hi || *lo == *hi) return false;
        a.lo = std::min(*lo, *hi), a.hi = std::max(*lo, *hi);
        return true;
    }
    if (!s.empty()) a.title = std::string(s);
    return !a.title.empty();
}

[[nodiscard]] bool read_series(std::string_view s, Series& out) {
    if (auto q = take_quoted(s)) out.name = *q;
    const auto open = s.find('[');
    if (open == std::string_view::npos) return false;
    if (const auto n = trim(s.substr(0, open)); !n.empty()) out.name = std::string(n);
    const auto close = s.rfind(']');
    bool good = close != std::string_view::npos && close > open;
    for (const auto& part : split(s.substr(open + 1, good ? close - open - 1 : s.npos), ',')) {
        const auto quote = part.find('"');
        const auto v = number(std::string_view(part).substr(0, quote));
        if (!v && !part.empty()) good = false;
        if (!v && part.empty()) continue;
        out.values.push_back(v.value_or(std::numeric_limits<double>::quiet_NaN()));
        out.notes.push_back(quote == std::string::npos ? "" : unquote(std::string_view(part).substr(quote)));
    }
    return good;
}

} // namespace

Figure draw_xychart(const Source& s, const FigureStyle& st) {
    Axis ax, ay;
    std::vector<Series> all;
    Problem problem;
    Prelude pre(s);
    const bool flat = lower(s.head).starts_with("horizontal");
    std::size_t points = 0;
    for (const Line& l : s.lines) {
        if (pre.takes(l)) continue;
        if (const auto r = after_word(l.text, "x-axis")) { if (!read_axis(*r, ax)) problem.at(l); continue; }
        if (const auto r = after_word(l.text, "y-axis")) { if (!read_axis(*r, ay)) problem.at(l); continue; }
        bool known = false;
        for (const std::string_view w : {"bar", "line"})
            if (l.text.starts_with(w) && l.text.size() > w.size() && std::string_view(" \t[\"").contains(l.text[w.size()])) {
                Series one{.bar = w == "bar"};
                known = read_series(trim(std::string_view(l.text).substr(w.size())), one);
                points += one.values.size();
                if (points > 6000 || all.size() >= 60) return failed(std::string(kTooLarge));
                if (!one.values.empty()) all.push_back(std::move(one));
            }
        if (!known) problem.at(l);
    }
    int n = len(ax.names), bars = 0;
    double lo = 1e300, hi = -1e300;
    for (const Series& one : all) {
        n = std::max(n, len(one.values)), bars += one.bar;
        for (const double v : one.values) if (!std::isnan(v)) lo = std::min(lo, v), hi = std::max(hi, v);
    }
    if (all.empty() || lo > hi) return failed(problem.text.empty() ? "This chart has no bar and no line yet" : problem.text);
    if (n > 2000) return failed(std::string(kTooLarge));

    // the values' axis: what was asked for, or round numbers round what there is (bars stand on zero)
    double step = 0;
    if (ay.lo) lo = *ay.lo, hi = *ay.hi, step = nice_step(hi - lo, 6);
    else {
        if (bars > 0 || (lo > 0 && lo < hi * 0.5)) lo = std::min(lo, 0.0), hi = std::max(hi, 0.0);
        if (hi - lo < 1e-9 * std::max(std::abs(hi), 1e-3)) { const double by = std::max(std::abs(hi) * 0.1, 1.0); lo -= by, hi += by; }
        step = nice_step(hi - lo, 6);
        lo = std::floor(lo / step + 1e-9) * step, hi = std::ceil(hi / step - 1e-9) * step;
    }

    Canvas c(st);
    const double px = st.px, k = px / 14, small = px * 0.88;
    const bool numeric = ax.names.empty() && ax.lo.has_value();
    std::vector<Label> names;
    double widest = 0, highest = 0;
    if (!numeric)
        for (int i = 0; i < n; ++i) {
            names.push_back(label(st, i < len(ax.names) ? ax.names[i] : ax.names.empty() ? std::to_string(i + 1) : "", small, flat ? px * 13 : px * 7));
            widest = std::max(widest, names.back().w), highest = std::max(highest, names.back().h);
        }
    // along: where the categories stand; across: the values
    const double least = std::max(bars * 9.0 * k + 8 * k, flat ? highest + 8 * k : 0);
    const double along = flat ? std::clamp(n * std::max(least, 34 * k), 180 * k, 2400 * k) : std::clamp(n * std::max(least, widest + 14 * k), 560 * k, 1100 * k);
    const double across = flat ? 520 * k : 320 * k, band = along / n;
    const double inset = numeric && bars == 0 ? 0 : band / 2;
    const auto spot = [&](double i) { return numeric ? inset + (n == 1 ? 0.5 : i / (n - 1)) * (along - 2 * inset) : (i + 0.5) * band; };
    const auto high = [&](double v) { return (std::clamp(v, lo, hi) - lo) / (hi - lo) * across; };
    const auto at = [&](double u, double h) { return flat ? Pt{h, u} : Pt{u, across - h}; };

    // the grid and its numbers
    const Paint grid{.stroke = mix(st.ground, st.line, 0.32), .width = 1};
    const Ink tick{st.dim, small, false, false, false, flat ? Anchor::middle : Anchor::end};
    const double most = std::max(std::abs(lo), std::abs(hi)), first = std::ceil(lo / step - 1e-9) * step;
    double tick_w = 0;
    for (int i = 0; i < 40 && first + i * step <= hi + step * 1e-6; ++i) {
        const double v = first + i * step, h = high(v);
        const std::string t = tick_text(v, step, most);
        tick_w = std::max(tick_w, text_width(st, t, small));
        c.on(Canvas::under).line(at(0, h), at(along, h), grid);
        const Pt p = at(flat ? along : 0, h);
        c.on(Canvas::over).text(flat ? Pt{p.x, p.y + 14 * k} : Pt{p.x - 9 * k, p.y}, t, tick);
    }
    const double zero = high(std::clamp(0.0, lo, hi));
    c.on(Canvas::groups).line(at(0, zero), at(along, zero), {.stroke = st.line, .width = 1.3});

    // the categories; every second or third when there is no room for all
    const Ink name{mix(st.dim, st.ink, 0.35), small, false, false, false, Anchor::middle};
    double under = 14 * k;
    if (numeric) {
        const double each = nice_step(*ax.hi - *ax.lo, 8), from = std::ceil(*ax.lo / each - 1e-9) * each, big = std::max(std::abs(*ax.lo), std::abs(*ax.hi));
        for (int i = 0; i < 40 && from + i * each <= *ax.hi + each * 1e-6; ++i) {
            const double u = inset + (from + i * each - *ax.lo) / (*ax.hi - *ax.lo) * (along - 2 * inset);
            const std::string t = tick_text(from + i * each, each, big);
            Ink ink = tick;
            ink.anchor = flat ? Anchor::end : Anchor::middle;
            c.on(Canvas::over).text(flat ? Pt{-9 * k, u} : Pt{u, across + 14 * k}, t, ink);
            widest = std::max(widest, text_width(st, t, small));
        }
        under += px * 0.7;
    } else {
        const int every = std::max(1, static_cast<int>(std::ceil((flat ? highest : widest + 6 * k) / band - 0.001)));
        for (int i = 0; i < n; i += every)
            c.on(Canvas::over).text(flat ? Pt{-9 * k, spot(i)} : Pt{spot(i), across + 7 * k + names[i].h / 2}, names[i], name.colour, flat ? Anchor::end : Anchor::middle);
        under = flat ? 14 * k + px * 0.7 : 7 * k + highest;
    }
    if (flat) under = 14 * k + px * 0.7;
    // titles: the one of the axis that goes up stands on top of it, where it needs no turned head
    const auto title = [&](const std::string& t, bool upright) {
        if (plain(t).empty()) return;
        const std::string shown = fitted(st, plain(t), px * 0.93, flat ? across : along);
        const Ink ink{st.dim, px * 0.93, false, true, false, upright ? Anchor::start : Anchor::middle};
        if (upright) c.on(Canvas::over).text({flat ? -widest - 9 * k : -tick_w - 9 * k, -20 * k}, shown, ink);
        else c.on(Canvas::over).text({(flat ? across : along) / 2, (flat ? along : across) + under + 13 * k}, shown, ink);
    };
    title(ax.title, flat), title(ay.title, !flat);

    // bars side by side, lines over them
    const double group = std::min(band * 0.72, bars * 46 * k), thick = bars > 0 ? group / bars : 0;
    Places taken;
    int bar = 0;
    for (int i = 0; i < len(all); ++i) {
        if (!all[i].bar) continue;
        const std::string fill = mix(st.ground, tone(st, i), 0.85);
        for (int j = 0; j < len(all[i].values); ++j) {
            const double v = all[i].values[j];
            if (std::isnan(v)) continue;
            const double u0 = spot(j) - group / 2 + bar * thick + (bars > 1 ? 1 : 0), u1 = u0 + std::max(0.6, thick - (bars > 1 ? 2 : 0)), h = high(v);
            if (std::abs(h - zero) < 0.05) continue;
            // round where it ends, flat where it stands
            const double way = h > zero ? 1 : -1, r = std::min({4 * k, (u1 - u0) / 2, std::abs(h - zero)});
            const Pt a = at(u0, zero), b = at(u1, h);
            const bool sweep = (way > 0) != flat;
            Path d;
            d.move(a).to(at(u0, h - way * r)).arc(r, r, false, sweep, at(u0 + r, h)).to(at(u1 - r, h)).arc(r, r, false, sweep, at(u1, h - way * r)).to(at(u1, zero)).close();
            const Box box{std::min(a.x, b.x), std::min(a.y, b.y), std::abs(a.x - b.x), std::abs(a.y - b.y)};
            c.on(Canvas::nodes).path(d.d(), {.fill = fill}, box);
            taken.take(box);
        }
        ++bar;
    }
    struct Dot { Pt at; std::string note, colour; };
    std::vector<Dot> dots;
    for (int i = 0; i < len(all); ++i) {
        const std::string pen = tone(st, i);
        std::vector<Pt> run;
        const auto flush = [&] {
            if (run.size() > 1) {
                if (all.size() == 1) {   // alone it has the ground under it to itself
                    std::vector<Pt> area = run;
                    area.push_back(flat ? Pt{zero, run.back().y} : Pt{run.back().x, across - zero}), area.push_back(flat ? Pt{zero, run.front().y} : Pt{run.front().x, across - zero});
                    c.on(Canvas::groups).poly(area, {.fill = pen, .opacity = 0.12});
                }
                c.on(Canvas::over).poly(run, {.stroke = pen, .width = 2.2 * k}, false);
            }
            run.clear();
        };
        for (int j = 0; j < len(all[i].values); ++j) {
            const double v = all[i].values[j];
            if (std::isnan(v)) { flush(); continue; }
            const Pt p = at(spot(j), high(v));
            if (!all[i].bar) run.push_back(p), dots.push_back({p, all[i].notes[j], pen});
            else if (!all[i].notes[j].empty()) dots.push_back({p, all[i].notes[j], ""});
        }
        if (!all[i].bar) flush();
    }
    const bool dotted = n <= 60;
    for (const Dot& d : dots) {
        if (!d.colour.empty() && dotted) c.on(Canvas::over).circle(d.at, 3.6 * k, {.fill = st.ground, .stroke = d.colour, .width = 2 * k});
        if (!d.note.empty()) taken.take(round_pt(d.at, 8 * k, 8 * k));
    }
    for (const Dot& d : dots) {
        if (d.note.empty()) continue;
        const std::string t = fitted(st, plain(d.note), small, px * 14);
        const double w = text_width(st, t, small) + 4 * k, h = small * 1.4;
        const Box room{-2 * k, -8 * k, (flat ? across : along) + 60 * k, (flat ? along : across) + 8 * k};
        if (const auto p = taken.beside(d.at, 4 * k, w, h, room)) {
            c.on(Canvas::over).rect(round_pt(*p, w, h), 3, {.fill = st.ground, .opacity = 0.75});
            c.text(*p, t, {st.ink, small});
        }
    }

    // who is who
    if (std::ranges::any_of(all, [](const Series& one) { return !one.name.empty(); })) {
        const double wide = flat ? across : along;
        std::vector<std::pair<int, double>> row;   // which, and how wide
        double y = (flat ? along : across) + under + (plain(flat ? ay.title : ax.title).empty() ? 20 : 38) * k, w = 0;
        const auto flush = [&] {
            double x = (wide - w + 20 * k) / 2;
            for (const auto& [i, room] : row) {
                if (all[i].bar) c.on(Canvas::nodes).rect({x, y - 5 * k, 11 * k, 11 * k}, 3 * k, {.fill = mix(st.ground, tone(st, i), 0.85)});
                else c.on(Canvas::nodes).line({x - 2 * k, y}, {x + 12 * k, y}, {.stroke = tone(st, i), .width = 2.4 * k});
                c.on(Canvas::over).text({x + 18 * k, y}, fitted(st, plain(all[i].name), small, px * 16), {st.ink, small, false, false, false, Anchor::start});
                x += room;
            }
            y += 20 * k, w = 0, row.clear();
        };
        for (int i = 0; i < len(all); ++i) {
            if (all[i].name.empty()) continue;
            const double room = std::min(text_width(st, plain(all[i].name), small), px * 16) + 38 * k;
            if (w + room > wide && !row.empty()) flush();
            row.emplace_back(i, room), w += room;
        }
        flush();
    }
    Figure f = c.finish(pre.title, 14);
    f.error = problem.text;
    return f;
}

// ── quadrantChart ───────────────────────────────────────────────────────────

Figure draw_quadrant(const Source& s, const FigureStyle& st) {
    struct Look { std::string fill, stroke; double radius = 0, width = 0; };
    struct Dot { std::string name, cls; double x, y; Look look; };
    std::vector<Dot> dots;
    std::map<std::string, Look, std::less<>> classes;
    std::array<std::string, 2> x_ends, y_ends;
    std::array<std::string, 4> names;
    Problem problem;
    Prelude pre(s);
    bool any = false;
    const auto look = [](std::string_view props, Look& out) {
        for (const auto& p : split(props, ',')) {
            const auto colon = p.find(':');
            if (colon == std::string::npos) { if (!p.empty()) return false; continue; }
            const std::string key = lower(trim(std::string_view(p).substr(0, colon)));
            auto v = trim(std::string_view(p).substr(colon + 1));
            if (v.ends_with("px")) v.remove_suffix(2);
            if (key == "color" && parse_colour(v)) out.fill = std::string(v);
            else if (key == "stroke-color" && parse_colour(v)) out.stroke = std::string(v);
            else if (key == "radius" && number(v)) out.radius = std::clamp(*number(v), 1.0, 40.0);
            else if (key == "stroke-width" && number(v)) out.width = std::clamp(*number(v), 0.0, 12.0);
            else return false;
        }
        return true;
    };
    const auto ends = [](std::string_view r, std::array<std::string, 2>& out) {
        const auto arrow = r.find("-->");
        out[0] = unquote(r.substr(0, arrow));
        if (arrow != std::string_view::npos) out[1] = unquote(r.substr(arrow + 3));
        return !out[0].empty();
    };
    for (const Line& l : s.lines) {
        if (pre.takes(l)) continue;
        if (const auto r = after_word(l.text, "x-axis")) { ends(*r, x_ends) ? void(any = true) : problem.at(l); continue; }
        if (const auto r = after_word(l.text, "y-axis")) { ends(*r, y_ends) ? void(any = true) : problem.at(l); continue; }
        if (l.text.starts_with("quadrant-") && l.text.size() > 9 && l.text[9] >= '1' && l.text[9] <= '4') {
            names[static_cast<std::size_t>(l.text[9] - '1')] = unquote(std::string_view(l.text).substr(10));
            any = true;
            continue;
        }
        if (const auto r = after_word(l.text, "classDef")) {
            const auto gap = r->find(' ');
            Look v;
            if (gap == std::string_view::npos || !look(r->substr(gap + 1), v)) problem.at(l);
            else classes[std::string(r->substr(0, gap))] = v;
            continue;
        }
        const auto open = l.text.rfind('['), close = open == std::string::npos ? open : l.text.find(']', open);
        const auto colon = open == std::string::npos ? open : l.text.rfind(':', open);
        if (close == std::string::npos || colon == std::string::npos) { problem.at(l); continue; }
        const auto at = split(std::string_view(l.text).substr(open + 1, close - open - 1), ',');
        const auto x = number(at[0]), y = at.size() == 2 ? number(at[1]) : std::nullopt;
        Dot d{.name = std::string(trim(std::string_view(l.text).substr(0, colon)))};
        if (const auto c3 = d.name.find(":::"); c3 != std::string::npos) d.cls = std::string(trim(std::string_view(d.name).substr(c3 + 3))), d.name.resize(c3);
        d.name = unquote(d.name);
        if (!x || !y || *x < 0 || *x > 1 || *y < 0 || *y > 1 || !look(std::string_view(l.text).substr(close + 1), d.look)) { problem.at(l); if (!x || !y) continue; }
        d.x = std::clamp(*x, 0.0, 1.0), d.y = std::clamp(*y, 0.0, 1.0);
        if (len(dots) >= kMostNodes) return failed(std::string(kTooLarge));
        dots.push_back(std::move(d));
    }
    if (dots.empty() && !any && pre.title.empty()) return failed(problem.text.empty() ? std::string(kNothing) : problem.text);

    Canvas c(st);
    const double px = st.px, k = px / 14, side = 480 * k, half = side / 2;
    // 1 is top right, then against the clock
    const std::array<Box, 4> boxes{{{half, 0, half, half}, {0, 0, half, half}, {0, half, half, half}, {half, half, half, half}}};
    constexpr std::array<int, 4> kTones{1, 0, 4, 2};
    // a rounded square of four: each only round at its outer corner
    const double r = 10 * k;
    for (int i = 0; i < 4; ++i) {
        const Box& b = boxes[i];
        const std::array<Pt, 4> at{{{b.x, b.y}, {b.right(), b.y}, {b.right(), b.bottom()}, {b.x, b.bottom()}}};
        const int round = std::array{1, 0, 3, 2}[i];
        Path d;
        for (int j = 0; j < 4; ++j) {
            const Pt p = at[j], q = at[(j + 3) % 4], n = at[(j + 1) % 4];
            const auto near = [&](Pt to) { return Pt{p.x + (to.x - p.x) * r / half, p.y + (to.y - p.y) * r / half}; };
            const Pt from = j == round ? near(q) : p;
            j == 0 ? d.move(from) : d.to(from);
            if (j == round) d.arc(r, r, false, true, near(n));
        }
        d.close();
        c.on(Canvas::under).path(d.d(), {.fill = tint(st, st.tones[kTones[i]], 0.13)}, b);
    }
    const Paint cross{.stroke = mix(st.ground, st.line, 0.7), .width = 1.2};
    c.on(Canvas::groups).line({half, 0}, {half, side}, cross), c.line({0, half}, {side, half}, cross);
    c.rect({0, 0, side, side}, r, {.stroke = cross.stroke, .width = 1.2});

    struct Placed { Pt at; double r; const Dot* dot; Look look; };
    std::vector<Placed> placed;
    Places taken;
    for (const Dot& d : dots) {
        Look v;
        if (const auto it = classes.find(d.cls); it != classes.end()) v = it->second;
        if (!d.look.fill.empty()) v.fill = d.look.fill;
        if (!d.look.stroke.empty()) v.stroke = d.look.stroke;
        if (d.look.radius > 0) v.radius = d.look.radius;
        if (d.look.width > 0) v.width = d.look.width;
        const double rad = v.radius > 0 ? v.radius * k : 6 * k;
        placed.push_back({{d.x * side, (1 - d.y) * side}, rad, &d, v});
        taken.take(round_pt(placed.back().at, 2 * rad, 2 * rad));
    }
    // a quadrant's name: in its middle when nothing else is there, else at the edge where fewest dots are
    for (int i = 0; i < 4; ++i) {
        const Label l = label(st, names[i], px, half - 24 * k, true);
        if (l.empty()) continue;
        const Box& b = boxes[i];
        Pt at{b.cx(), b.cy()};
        if (!dots.empty()) {
            const double up = b.y + 12 * k + l.h / 2, down = b.bottom() - 12 * k - l.h / 2;
            at.y = taken.free(round_pt({at.x, up}, l.w + 6 * k, l.h)) || !taken.free(round_pt({at.x, down}, l.w + 6 * k, l.h)) ? up : down;
        }
        taken.take(round_pt(at, l.w + 6 * k, l.h));
        c.on(Canvas::nodes).text(at, l, readable(mix(st.tones[kTones[i]], st.ink, 0.25), tint(st, st.tones[kTones[i]], 0.13), st));
    }
    for (const Placed& p : placed) c.on(Canvas::over).circle(p.at, p.r, {.fill = p.look.fill.empty() ? st.accent : p.look.fill, .stroke = p.look.stroke.empty() ? st.ground : p.look.stroke, .width = p.look.width > 0 ? p.look.width : 1.5});
    // the names keep off the cross as well, those that find a place there
    Places tidy = taken;
    tidy.take({half - 1, 0, 2, side}), tidy.take({0, half - 1, side, 2});
    for (const Placed& p : placed) {
        const std::string t = fitted(st, plain(p.dot->name), px * 0.9, px * 15);
        if (t.empty()) continue;
        const double w = text_width(st, t, px * 0.9) + 2 * k, h = px * 1.25;
        const Box room{3 * k, 3 * k, side - 6 * k, side - 6 * k};
        auto at = tidy.beside(p.at, p.r, w, h, room);
        if (!at && (at = taken.beside(p.at, p.r, w, h, room))) tidy.take(round_pt(*at, w, h));
        else if (at) taken.take(round_pt(*at, w, h));
        if (at) c.on(Canvas::over).text(*at, t, {st.ink, px * 0.9});
    }

    // the axes' ends, each beside its half; no turned text
    const std::string ink = mix(st.dim, st.ink, 0.3);
    for (int i = 0; i < 2; ++i) {
        const bool alone = x_ends[1].empty(), up_alone = y_ends[1].empty();
        const Label lx = label(st, x_ends[i], px * 0.93, half - 16 * k), ly = label(st, y_ends[i], px * 0.93, px * 9);
        if (!lx.empty()) c.on(Canvas::over).text({alone ? half : (i + 0.5) * half, side + 9 * k + lx.h / 2}, lx, ink);
        if (!ly.empty()) c.on(Canvas::over).text({-12 * k, up_alone ? half : (1.5 - i) * half}, ly, ink, Anchor::end);
    }
    Figure f = c.finish(pre.title, 14);
    f.error = problem.text;
    return f;
}

// ── packet ──────────────────────────────────────────────────────────────────

Figure draw_packet(const Source& s, const FigureStyle& st) {
    struct Field { int from, to; std::string name; };
    constexpr int kRow = 32, kMostBits = kRow * 400;
    std::vector<Field> fields;
    Problem problem;
    Prelude pre(s);
    if (!s.head.empty()) (void)pre.takes({s.head});
    int next = 0;
    for (const Line& l : s.lines) {
        if (pre.takes(l)) continue;
        std::string_view t = l.text;
        const auto colon = t.find(':');
        const auto bits = trim(t.substr(0, colon));
        auto rest = colon == std::string_view::npos ? std::string_view{} : t.substr(colon + 1);
        const auto quoted = take_quoted(rest);
        const auto dash = bits.find('-');
        const auto a = number(bits.starts_with('+') ? bits.substr(1) : bits.substr(0, dash));
        const auto b = dash == std::string_view::npos ? a : number(bits.substr(dash + 1));
        Field f{0, 0, quoted ? *quoted : std::string(trim(rest))};
        const auto whole = [](const std::optional<double>& v) { return v && *v >= 0 && *v < kMostBits && *v == std::floor(*v); };
        if (colon == std::string_view::npos || !whole(a) || !whole(b)) { problem.at(l); continue; }
        f.from = bits.starts_with('+') ? next : static_cast<int>(*a);
        f.to = bits.starts_with('+') ? next + static_cast<int>(*a) - 1 : static_cast<int>(*b);
        // the fields follow each other; a gap is drawn as one, and named
        if (f.to < f.from || f.from < next || f.to >= kMostBits) { problem.at(l); continue; }
        if (f.from > next) problem.say("Line " + std::to_string(l.no) + ": bits " + std::to_string(next) + " to " + std::to_string(f.from - 1) + " belong to no field");
        next = f.to + 1;
        fields.push_back(std::move(f));
    }
    if (fields.empty()) return failed(problem.text.empty() ? "This packet has no fields yet" : problem.text);

    Canvas c(st);
    const double px = st.px, k = px / 14, small = px * 0.72;
    struct Piece { int from, to; Label name; };
    std::map<int, std::vector<Piece>> rows;
    // a bit is as wide as the longest word in a field asks for, within reason
    double bit = 25 * k;
    for (const Field& f : fields) {
        const int most = std::min(f.to / kRow == f.from / kRow ? f.to - f.from + 1 : std::max(kRow - f.from % kRow, f.to % kRow + 1), kRow);
        for (const auto& w : split(plain(f.name), ' ')) bit = std::max(bit, std::min((text_width(st, w, px * 0.9) + 8 * k) / most, 36 * k));
    }
    for (const Field& f : fields)
        for (int from = f.from; from <= f.to;) {
            const int to = std::min(f.to, (from / kRow + 1) * kRow - 1);
            const double room = (to - from + 1) * bit - 7 * k;
            Label l = label(st, f.name, px * 0.9, room);
            if (l.w > room || len(l.lines) > 3) l = label(st, fitted(st, plain(f.name), px * 0.8, room), px * 0.8);
            rows[from / kRow].push_back({from, to, l});
            from = to + 1;
        }
    double y = 0;
    int i = 0, last = -1;
    std::map<int, int> tones;   // a field that runs over several rows keeps its colour
    for (const Field& f : fields) {
        for (int r = f.from / kRow; r <= f.to / kRow; ++r) tones[std::max(f.from, r * kRow)] = i;
        ++i;
    }
    for (const auto& [row, pieces] : rows) {
        double h = 34 * k;
        for (const Piece& p : pieces) h = std::max(h, p.name.h + 12 * k);
        if (last >= 0 && row > last + 1) y += 10 * k;
        last = row;
        for (const Piece& p : pieces) {
            const Box b{(p.from % kRow) * bit, y + 15 * k, (p.to - p.from + 1) * bit, h};
            const std::string t = tone(st, tones[p.from]);
            const std::string fill = tint(st, t, 0.17);
            c.on(Canvas::nodes).rect({b.x + 1, b.y, b.w - 2, b.h}, 5 * k, {.fill = fill, .stroke = tint(st, t, 0.6), .width = 1.1});
            c.on(Canvas::over).text({b.cx(), b.cy()}, p.name, ink_on(fill, st));
            const Ink ink{st.dim, small, false, false, false, p.from == p.to ? Anchor::middle : Anchor::start};
            c.text({p.from == p.to ? b.cx() : b.x + 3 * k, y + 8 * k}, std::to_string(p.from), ink);
            if (p.from != p.to) c.text({b.right() - 3 * k, y + 8 * k}, std::to_string(p.to), {st.dim, small, false, false, false, Anchor::end});
        }
        y += h + 21 * k;
    }
    Figure f = c.finish(pre.title);
    f.error = problem.text;
    return f;
}

} // namespace eemacs::core::diagram
