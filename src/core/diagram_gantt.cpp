// eemacs::core — Mermaid's gantt charts: dates read in the format the text
// names, tasks placed after each other, and a time axis people can read.

#include "diagram_kit.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <map>
#include <set>

namespace eemacs::core::diagram {

namespace {

using Ms = std::int64_t;                       // since 1970, with no time zones: a chart has none
constexpr Ms kSecond = 1000, kMinute = 60 * kSecond, kHour = 60 * kMinute, kDay = 24 * kHour;
constexpr Ms kFar = 250'000'000'000'000;       // about the year 9900, both ways

constexpr std::array<std::string_view, 12> kMonths{"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
constexpr std::array<std::string_view, 7> kDays{"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};

[[nodiscard]] Ms day_of(Ms t) noexcept { return t >= 0 ? t / kDay : -((-t + kDay - 1) / kDay); }
[[nodiscard]] int weekday(Ms day) noexcept { return static_cast<int>(((day + 4) % 7 + 7) % 7); }   // 0: Sunday

struct Date { int y = 1970, m = 1, d = 1; };
[[nodiscard]] Date date_of(Ms day) noexcept {
    const std::chrono::year_month_day v{std::chrono::sys_days{std::chrono::days{day}}};
    return {static_cast<int>(v.year()), static_cast<int>(static_cast<unsigned>(v.month())), static_cast<int>(static_cast<unsigned>(v.day()))};
}
/// The day; the 31st of a short month is its last.
[[nodiscard]] Ms day_at(int y, int m, int d) noexcept {
    y += (m - 1 >= 0 ? (m - 1) / 12 : -((12 - m) / 12)), m = ((m - 1) % 12 + 12) % 12 + 1;
    const std::chrono::year_month ym{std::chrono::year{y}, std::chrono::month{static_cast<unsigned>(m)}};
    const unsigned last = static_cast<unsigned>((ym / std::chrono::last).day());
    return std::chrono::sys_days{ym / std::chrono::day{std::min(static_cast<unsigned>(std::max(d, 1)), last)}}.time_since_epoch().count();
}
[[nodiscard]] Ms add_months(Ms t, int n) noexcept {
    const Ms day = day_of(t);
    const Date d = date_of(day);
    return day_at(d.y, d.m + n, d.d) * kDay + (t - day * kDay);
}

/// `s` as `format` (dayjs's: YYYY-MM-DD HH:mm) says, all of it.
[[nodiscard]] std::optional<Ms> read_date(std::string_view s, std::string_view format) {
    s = trim(s);
    if (format == "X" || format == "x") {
        const auto v = number(s);
        if (!v || std::abs(*v) * (format == "X" ? 1000 : 1) > static_cast<double>(kFar)) return std::nullopt;
        return static_cast<Ms>(std::llround(*v * (format == "X" ? 1000 : 1)));
    }
    int y = 0, mo = 1, d = 1, h = 0, mi = 0, sec = 0, ms = 0, year_day = 0;
    bool pm = false, am = false, dated = false;
    const auto digits = [&](int most, int& out) {
        int n = 0;
        out = 0;
        while (n < most && !s.empty() && s.front() >= '0' && s.front() <= '9') out = out * 10 + (s.front() - '0'), s.remove_prefix(1), ++n;
        return n > 0;
    };
    for (std::size_t i = 0; i < format.size();) {
        const char c = format[i];
        if (c == '[') {   // a literal
            const auto end = std::min(format.find(']', i), format.size());
            const auto word = format.substr(i + 1, end - i - 1);
            if (!s.starts_with(word)) return std::nullopt;
            s.remove_prefix(word.size()), i = end + 1;
            continue;
        }
        const auto run = std::min(format.find_first_not_of(c, i), format.size()) - i;
        bool good = true;
        std::size_t used = run;
        switch (c) {
            case 'Y': good = digits(run >= 4 ? 4 : 2, y); if (run < 4) y += y < 69 ? 2000 : 1900; dated = true; break;
            case 'Q': good = digits(1, mo) && mo >= 1 && mo <= 4; mo = mo * 3 - 2, dated = true; break;
            case 'M':
                dated = true;
                if (run < 3) { good = digits(2, mo) && mo >= 1 && mo <= 12; break; }
                good = false;
                for (int k = 0; k < 12 && !good; ++k) {
                    const auto name = run == 3 ? kMonths[k].substr(0, 3) : kMonths[k];
                    if (lower(s.substr(0, name.size())) == lower(name)) good = true, mo = k + 1, s.remove_prefix(name.size());
                }
                break;
            case 'D':
                dated = true;
                if (run >= 3) { good = digits(3, year_day) && year_day >= 1; break; }
                good = digits(2, d) && d >= 1 && d <= 31;
                if (run == 1 && i + 1 < format.size() && format[i + 1] == 'o') {
                    used = 2;
                    if (s.size() >= 2) s.remove_prefix(2);
                }
                break;
            case 'H': case 'h': good = digits(2, h) && h <= 24; break;
            case 'm': good = digits(2, mi) && mi < 60; break;
            case 's': good = digits(2, sec) && sec < 60; break;
            case 'S': good = digits(3, ms); for (std::size_t k = std::min<std::size_t>(run, 3); k < 3; ++k) ms *= 10; break;
            case 'A': case 'a': {
                const std::string half = lower(s.substr(0, 2));
                pm = half == "pm", am = half == "am", good = pm || am;
                if (good) s.remove_prefix(2);
                break;
            }
            case 'Z': {
                if (s.starts_with('Z')) { s.remove_prefix(1); break; }
                good = s.size() >= 5 && (s[0] == '+' || s[0] == '-');
                s.remove_prefix(good ? std::min<std::size_t>(s.size(), s[3] == ':' ? 6 : 5) : 0);
                break;
            }
            default:
                good = s.starts_with(format.substr(i, run));
                if (good) s.remove_prefix(run);
        }
        if (!good) return std::nullopt;
        i += used;
    }
    if (!s.empty()) return std::nullopt;
    if (pm && h < 12) h += 12;
    if (am && h == 12) h = 0;
    if (!dated) y = 2024;                      // only a time of the day: any one day will do
    else if (y == 0) y = 2001;
    if (year_day == 0 && d > static_cast<int>(date_of(day_at(y, mo, 31)).d)) return std::nullopt;   // the 31st of April
    const Ms day = year_day > 0 ? day_at(y, 1, 1) + year_day - 1 : day_at(y, mo, d);
    return day * kDay + h * kHour + mi * kMinute + sec * kSecond + ms;
}

/// "3d", "1.5h", "2M": from `at` on. Nothing when it is no duration.
[[nodiscard]] std::optional<Ms> after(Ms at, std::string_view s) {
    s = trim(s);
    const auto n = s.find_first_not_of("0123456789.");
    if (n == std::string_view::npos || n == 0) return std::nullopt;
    const auto v = number(s.substr(0, n));
    const auto unit = trim(s.substr(n));
    if (!v) return std::nullopt;
    if (unit == "M" || unit == "y") {
        const double months = *v * (unit == "y" ? 12 : 1);
        if (months > 60'000) return std::nullopt;
        return add_months(at, static_cast<int>(months)) + static_cast<Ms>((months - std::floor(months)) * 30 * static_cast<double>(kDay));
    }
    const Ms each = unit == "ms" ? 1 : unit == "s" ? kSecond : unit == "m" ? kMinute : unit == "h" ? kHour : unit == "d" ? kDay : unit == "w" ? 7 * kDay : 0;
    if (each == 0 || *v * static_cast<double>(each) > static_cast<double>(kFar)) return std::nullopt;
    return at + static_cast<Ms>(std::llround(*v * static_cast<double>(each)));
}

/// d3's formats: "%Y-%m-%d", "%b %-d".
[[nodiscard]] std::string show_date(Ms t, std::string_view format) {
    const Ms day = day_of(t), rest = t - day * kDay;
    const Date d = date_of(day);
    const int h = static_cast<int>(rest / kHour), mi = static_cast<int>(rest / kMinute % 60), sec = static_cast<int>(rest / kSecond % 60);
    std::string out;
    for (std::size_t i = 0; i < format.size(); ++i) {
        if (format[i] != '%' || i + 1 >= format.size()) { out += format[i]; continue; }
        char c = format[++i], pad = '0';
        if ((c == '-' || c == '_' || c == '0') && i + 1 < format.size()) pad = c == '_' ? ' ' : c, c = format[++i];
        const auto put = [&](long long v, int wide, char with) {
            std::string n = std::to_string(v);
            while (pad != '-' && len(n) < wide) n.insert(n.begin(), pad == '0' ? with : pad);
            out += n;
        };
        const int year_day = static_cast<int>(day - day_at(d.y, 1, 1));
        switch (c) {
            case 'Y': put(d.y, 4, '0'); break;
            case 'y': put(((d.y % 100) + 100) % 100, 2, '0'); break;
            case 'm': put(d.m, 2, '0'); break;
            case 'd': put(d.d, 2, '0'); break;
            case 'e': put(d.d, 2, ' '); break;
            case 'b': case 'h': out += kMonths[d.m - 1].substr(0, 3); break;
            case 'B': out += kMonths[d.m - 1]; break;
            case 'a': out += kDays[weekday(day)].substr(0, 3); break;
            case 'A': out += kDays[weekday(day)]; break;
            case 'H': put(h, 2, '0'); break;
            case 'I': put(h % 12 == 0 ? 12 : h % 12, 2, '0'); break;
            case 'M': put(mi, 2, '0'); break;
            case 'S': put(sec, 2, '0'); break;
            case 'L': put(rest % 1000, 3, '0'); break;
            case 'p': out += h < 12 ? "AM" : "PM"; break;
            case 'j': put(year_day + 1, 3, '0'); break;
            case 'q': put((d.m + 2) / 3, 1, '0'); break;
            case 'U': put((year_day + 7 - weekday(day)) / 7, 2, '0'); break;
            case 'W': case 'V': put((year_day + 7 - (weekday(day) + 6) % 7) / 7, 2, '0'); break;
            case 'u': put(weekday(day) == 0 ? 7 : weekday(day), 1, '0'); break;
            case 'w': put(weekday(day), 1, '0'); break;
            case 's': put(t / 1000, 1, '0'); break;
            case 'Q': put(t, 1, '0'); break;
            case 'x': return out + show_date(t, "%m/%d/%Y") + show_date(t, format.substr(i + 1));
            case 'X': return out + show_date(t, "%H:%M:%S") + show_date(t, format.substr(i + 1));
            default: out += c;
        }
    }
    return out;
}

struct Task {
    std::string name, id, from, to;            // `from` empty: after the one before it
    Line line;
    int section = -1, before = -1;
    bool done = false, active = false, crit = false, milestone = false, vert = false;
    bool placed = false;
    Ms start = 0, end = 0, shown = 0;          // `shown`: without the days off at its end
};

struct Plan {
    std::vector<std::string> sections;
    std::vector<Task> tasks;
    std::string date_format = "YYYY-MM-DD", axis_format, interval;
    std::set<Ms> off, on;                      // days, by number
    std::array<bool, 7> week_off{};
    int week_start = 0, weekend = 6;
    bool inclusive = false;

    [[nodiscard]] bool closed(Ms day) const { return !on.contains(day) && (week_off[weekday(day)] || off.contains(day)); }
    [[nodiscard]] bool has_off() const { return !off.empty() || std::ranges::any_of(week_off, [](bool b) { return b; }); }

    [[nodiscard]] std::optional<Ms> date(std::string_view s) const {
        if (const auto t = read_date(s, date_format)) return t;
        for (const std::string_view f : {"YYYY-MM-DD", "YYYY-MM-DD HH:mm", "YYYY-MM-DDTHH:mm", "YYYY-MM-DD HH:mm:ss", "YYYY-MM-DDTHH:mm:ss"})
            if (const auto t = read_date(s, f)) return t;
        return std::nullopt;
    }
};

[[nodiscard]] std::optional<int> weekday_named(std::string_view s) {
    for (int i = 0; i < 7; ++i) if (lower(kDays[i]) == s) return i;
    return std::nullopt;
}

/// "after a b": the ids.
[[nodiscard]] std::vector<std::string> ids_after(std::string_view s, std::string_view word) {
    std::vector<std::string> out;
    if (const auto r = after_word(s, word))
        for (auto& id : split(*r, ' ')) if (!id.empty()) out.push_back(std::move(id));
    return out;
}

[[nodiscard]] bool read_task(const Line& l, Plan& p) {
    const auto colon = l.text.find(':');
    if (colon == std::string::npos || colon == 0) return false;
    Task t{.name = std::string(trim(std::string_view(l.text).substr(0, colon))), .line = l, .section = len(p.sections) - 1};
    auto parts = split(std::string_view(l.text).substr(colon + 1), ',');
    while (!parts.empty()) {
        const std::string& w = parts.front();
        if (w == "done") t.done = true;
        else if (w == "active") t.active = true;
        else if (w == "crit") t.crit = true;
        else if (w == "milestone") t.milestone = true;
        else if (w == "vert") t.vert = true;
        else break;
        parts.erase(parts.begin());
    }
    if (parts.empty() || parts.size() > 3 || parts.back().empty()) return false;
    t.to = parts.back();
    if (parts.size() > 1) t.from = parts[parts.size() - 2];
    if (parts.size() > 2) t.id = parts[0];
    t.before = len(p.tasks) - 1;               // which it follows when it says no start
    p.tasks.push_back(std::move(t));
    return true;
}

/// When each task is. What waits for something that comes later in the text is tried again.
void place(Plan& p, Problem& problem) {
    std::map<std::string, int, std::less<>> named;
    for (int i = 0; i < len(p.tasks); ++i) if (!p.tasks[i].id.empty()) named.try_emplace(p.tasks[i].id, i);
    // nothing to wait for: they can't be placed, and nobody waits for them
    std::vector<bool> lost(p.tasks.size());
    int days_left = 200'000;                   // walked over days off, in the whole chart
    enum class Try : std::uint8_t { good, wait, bad };
    const auto one = [&](Task& t) {
        Ms start = 0;
        bool waits = false;
        const auto each = [&](const std::vector<std::string>& ids, bool ends) {
            std::optional<Ms> v;
            for (const auto& id : ids) {
                const auto it = named.find(id);
                if (it == named.end() || lost[it->second]) continue;
                const Task& o = p.tasks[it->second];
                if (&o == &t) continue;
                if (!o.placed) { waits = true; continue; }
                const Ms at = ends ? o.end : o.start;
                v = !v ? at : ends ? std::max(*v, at) : std::min(*v, at);
            }
            return v;
        };
        if (t.from.empty()) {
            int b = t.before;
            while (b >= 0 && lost[b]) b = p.tasks[b].before;
            if (b < 0) return Try::bad;
            if (!p.tasks[b].placed) return Try::wait;
            start = p.tasks[b].end;
        } else if (const auto ids = ids_after(t.from, "after"); !ids.empty()) {
            const auto v = each(ids, true);
            if (waits) return Try::wait;
            if (!v) return Try::bad;
            start = *v;
        } else if (const auto v = p.date(t.from)) start = *v;
        else return Try::bad;

        t.start = std::clamp(start, -kFar, kFar);
        if (const auto ids = ids_after(t.to, "until"); !ids.empty()) {
            const auto v = each(ids, false);
            if (waits) return Try::wait;
            if (!v) return Try::bad;
            t.end = t.shown = std::max(*v, t.start);
        } else if (const auto v = read_date(t.to, p.date_format)) t.end = t.shown = *v + (p.inclusive ? kDay : 0);
        else if (const auto w = after(t.start, t.to)) {
            // a duration counts working days: days off in it put its end off
            t.end = t.shown = *w;
            bool closed = false;
            if (p.has_off())
                for (Ms at = t.start + kDay; at <= t.end && --days_left > 0; at += kDay) {
                    if (!closed) t.shown = t.end;
                    closed = p.closed(day_of(at));
                    if (closed) t.end += kDay;
                }
        } else if (const auto u = p.date(t.to)) t.end = t.shown = *u + (p.inclusive ? kDay : 0);
        else return Try::bad;
        if (t.end < t.start) return Try::bad;
        t.end = std::min(t.end, kFar), t.shown = std::clamp(t.shown, t.start, t.end);
        return Try::good;
    };
    for (bool moved = true; moved;) {
        moved = false;
        for (int i = 0; i < len(p.tasks); ++i) {
            Task& t = p.tasks[i];
            if (t.placed || lost[i]) continue;
            const Try r = one(t);
            if (r == Try::good) t.placed = moved = true;
            if (r == Try::bad) lost[i] = moved = true, problem.at(t.line);
        }
    }
    for (const Task& t : p.tasks) if (!t.placed) problem.at(t.line);   // they wait for each other
}

// ── the axis ────────────────────────────────────────────────────────────────

struct Step { char unit; int n; };             // L s m h d w M y
[[nodiscard]] double step_ms(Step s) noexcept {
    switch (s.unit) {
        case 'L': return s.n;
        case 's': return s.n * 1e3;
        case 'm': return s.n * 6e4;
        case 'h': return s.n * 3.6e6;
        case 'd': return s.n * 8.64e7;
        case 'w': return s.n * 6.048e8;
        case 'M': return s.n * 2.63e9;
        default: return s.n * 3.156e10;
    }
}
[[nodiscard]] Ms floor_to(Ms t, Step s, int week_start) noexcept {
    const Ms day = day_of(t);
    const Date d = date_of(day);
    switch (s.unit) {
        case 'M': return day_at(d.y, (d.m - 1) / s.n * s.n + 1, 1) * kDay;
        case 'y': return day_at(d.y >= 0 ? d.y / s.n * s.n : d.y, 1, 1) * kDay;
        case 'w': return (day - (weekday(day) - week_start + 7) % 7) * kDay;
        case 'd': return s.n > 27 ? day * kDay : day_at(d.y, d.m, (d.d - 1) / s.n * s.n + 1) * kDay;
        default: {
            const Ms each = std::max<Ms>(1, static_cast<Ms>(step_ms(s))), in = t - day * kDay;
            return day * kDay + in / each * each;
        }
    }
}
[[nodiscard]] Ms next_tick(Ms t, Step s) noexcept {
    if (s.unit == 'M') return add_months(t, s.n);
    if (s.unit == 'y') return add_months(t, 12 * s.n);
    const Ms to = t + static_cast<Ms>(step_ms(s));
    if (s.unit != 'd' || s.n == 1 || s.n > 27) return to;
    // every second day starts anew with the month: the 1st is always there, and the 31st never next to it
    const Date a = date_of(day_of(t)), b = date_of(day_of(to) + s.n / 2);
    return a.m == b.m ? to : day_at(a.y, a.m + 1, 1) * kDay;
}

[[nodiscard]] std::optional<Step> read_interval(std::string_view s) {
    const auto n = s.find_first_not_of("0123456789");
    if (n == std::string_view::npos || n == 0 || n > 4) return std::nullopt;
    int v = 0;
    std::from_chars(s.data(), s.data() + n, v);
    constexpr std::array<std::pair<std::string_view, char>, 8> kUnits{{{"millisecond", 'L'}, {"second", 's'}, {"minute", 'm'}, {"hour", 'h'}, {"day", 'd'}, {"week", 'w'}, {"month", 'M'}, {"year", 'y'}}};
    for (const auto& [name, u] : kUnits) if (s.substr(n) == name && v > 0) return Step{u, v};
    return std::nullopt;
}

} // namespace

Figure draw_gantt(const Source& s, const FigureStyle& st, Bars* said) {
    Plan p;
    Problem problem;
    Prelude pre(s);
    std::vector<Line> closed_days;
    for (const Line& l : s.lines) {
        if (pre.takes(l)) continue;
        const std::string_view t = l.text;
        const auto word = t.substr(0, t.find_first_of(" \t:"));
        const auto rest = trim(t.substr(word.size()));
        if (t[std::min(word.size(), t.size() - 1)] != ':') {
            if (word == "dateFormat") { if (!rest.empty()) p.date_format = std::string(rest); continue; }
            if (word == "axisFormat") { p.axis_format = std::string(rest); continue; }
            if (word == "tickInterval") { p.interval = std::string(rest); continue; }
            if (word == "excludes" || word == "includes") { closed_days.push_back(l); continue; }
            if (word == "inclusiveEndDates") { p.inclusive = true; continue; }
            if (word == "weekday") { if (const auto d = weekday_named(lower(rest))) p.week_start = *d; else problem.at(l); continue; }
            if (word == "weekend") { if (const auto d = weekday_named(lower(rest)); d && (*d == 5 || *d == 6)) p.weekend = *d; else problem.at(l); continue; }
            if (word == "todayMarker" || word == "topAxis" || word == "click") continue;
            if (word == "section") {
                if (len(p.sections) >= kMostGroups) return failed(std::string(kTooLarge));
                p.sections.push_back(std::string(rest));
                continue;
            }
        }
        if (len(p.tasks) >= kMostNodes) return failed(std::string(kTooLarge));
        if (!read_task(l, p)) problem.at(l);
    }
    for (const Line& l : closed_days) {
        const bool out = l.text.starts_with("excludes");
        std::string text = lower(std::string_view(l.text).substr(8));
        std::ranges::replace(text, ',', ' ');
        for (const auto& w : split(text, ' ')) {
            if (w.empty()) continue;
            if (w == "weekends" && out) p.week_off[p.weekend] = p.week_off[(p.weekend + 1) % 7] = true;
            else if (const auto d = weekday_named(w); d && out) p.week_off[*d] = true;
            else if (const auto day = p.date(w)) (out ? p.off : p.on).insert(day_of(*day));
            else problem.at(l);
        }
    }
    if (std::ranges::all_of(p.week_off, [](bool b) { return b; })) p.week_off = {}, problem.say("Every day of the week is excluded");
    place(p, problem);

    Ms lo = kFar * 2, hi = -kFar * 2;
    int rows = 0;
    for (const Task& t : p.tasks)
        if (t.placed) lo = std::min(lo, t.start), hi = std::max(hi, t.end), rows += !t.vert;
    if (lo > hi) return failed(problem.text.empty() ? "This chart has no tasks yet" : problem.text);
    if (hi - lo < 1) lo -= kDay / 2, hi += kDay / 2;
    if (said) {
        const auto part = [&](Ms t) { return static_cast<double>(t - lo) / static_cast<double>(hi - lo); };
        for (int i = -1; i < len(p.sections); ++i) {
            bool any = false;
            for (const Task& t : p.tasks) {
                if (!t.placed || t.section != i) continue;
                if (!any && i >= 0) said->bars.push_back({plain(p.sections[i]), 0, 0, "", Bars::Look::heading});
                any = true;
                said->bars.push_back({plain(t.name), part(t.start), part(t.shown), "", t.milestone || t.vert ? Bars::Look::point : t.crit ? Bars::Look::critical
                                                                                          : t.done ? Bars::Look::done : t.active ? Bars::Look::active : Bars::Look::plain});
            }
        }
        const std::string f = !p.axis_format.empty() ? p.axis_format : p.date_format.find_first_of("YDMQXx") == std::string::npos ? "%H:%M" : hi - lo < 2 * kDay ? "%b %-d %H:%M" : "%b %-d, %Y";
        said->first = show_date(lo, f), said->last = show_date(hi, f);
        Figure fig;
        fig.error = problem.text;
        return fig;
    }

    Canvas c(st);
    const double px = st.px, k = px / 14, small = px * 0.88, row = 31 * k, bar = 22 * k, wide = 780 * k;
    const double span = static_cast<double>(hi - lo);
    const auto x_of = [&](Ms t) { return static_cast<double>(t - lo) / span * wide; };

    // the sections' names on the left; tasks before the first one have none
    std::vector<std::vector<const Task*>> of(p.sections.size() + 1);
    std::vector<const Task*> marks;
    for (const Task& t : p.tasks) if (t.placed) t.vert ? marks.push_back(&t) : of[static_cast<std::size_t>(t.section + 1)].push_back(&t);
    std::vector<Label> names;
    double side = 0;
    for (const auto& n : p.sections) names.push_back(label(st, n, px * 0.93, px * 11, true)), side = std::max(side, names.back().w);
    if (side > 0) side += 26 * k;

    // bars, each with its name in it, or beside it
    constexpr std::array<int, 7> kTones{0, 1, 4, 2, 6, 7, 5};   // red is for what is critical
    double y = 0;
    struct Band { double y, h; int section; };
    std::vector<Band> bands;
    double left = 0, right = wide;
    for (int i = 0; i < len(of); ++i) {
        if (of[i].empty()) continue;
        const double h = std::max(len(of[i]) * row, i > 0 ? names[i - 1].h : 0) + 12 * k;
        double at = y + (h - len(of[i]) * row) / 2 + row / 2;
        bands.push_back({y, h, i - 1});
        const std::string base = tone(st, kTones[static_cast<std::size_t>(std::max(i - 1, 0) % 7)]);
        for (const Task* t : of[i]) {
            const std::string hue = t->crit ? st.tones[3] : base;
            const std::string fill = t->done ? tint(st, hue, 0.2) : t->active ? mix(st.ground, hue, 0.85) : tint(st, hue, 0.45);
            const Paint paint{.fill = fill, .stroke = t->crit ? hue : tint(st, hue, t->done ? 0.42 : 0.8), .width = t->crit ? 1.8 : 1.1};
            double a = x_of(t->start), b = x_of(t->shown);
            const std::string name = fitted(st, plain(t->name), small, px * 32);
            const double tw = text_width(st, name, small);
            c.on(Canvas::nodes);
            if (t->milestone) {
                const double m = (a + x_of(t->end)) / 2, r = bar * 0.5;
                c.poly({{m, at - r}, {m + r, at}, {m, at + r}, {m - r, at}}, {.fill = mix(st.ground, hue, 0.85), .stroke = paint.stroke, .width = paint.width});
                a = m - r, b = m + r;
            } else {
                b = std::max(b, a + 3 * k);
                c.rect({a, at - bar / 2, b - a, bar}, 5 * k, paint);
            }
            c.on(Canvas::over);
            if (!t->milestone && tw + 12 * k <= b - a) c.text({(a + b) / 2, at}, name, {ink_on(fill, st), small});
            else {
                const std::string ink = t->done ? st.dim : st.ink;
                const bool to_left = b + 7 * k + tw > wide && a - 7 * k - tw > 0;
                c.text({to_left ? a - 7 * k : b + 7 * k, at}, name, {ink, small, false, false, false, to_left ? Anchor::end : Anchor::start});
                if (!to_left) right = std::max(right, b + 7 * k + tw);
            }
            at += row;
        }
        y += h;
    }
    if (y == 0) y = row;
    left = -side, right += 8 * k;

    // what is behind them: the sections, the days off, the grid
    for (const Band& b : bands) {
        const bool other = (&b - bands.data()) % 2 == 1;
        c.on(Canvas::under).rect({left, b.y, right - left, b.h}, 6 * k, {.fill = mix(st.ground, st.line, other ? 0.05 : 0.13)});
        if (b.section >= 0 && !names[b.section].empty()) c.on(Canvas::over).text({left + 12 * k, b.y + b.h / 2}, names[b.section], readable(mix(tone(st, kTones[static_cast<std::size_t>(b.section % 7)]), st.ink, 0.3), st.ground, st), Anchor::start);
    }
    if (p.has_off() && span / static_cast<double>(kDay) < 800)
        for (Ms day = day_of(lo); day * kDay < hi;) {
            Ms end = day;
            while (end * kDay < hi && p.closed(end)) ++end;
            if (end > day) {
                const double a = x_of(std::max(day * kDay, lo)), b = x_of(std::min(end * kDay, hi));
                c.on(Canvas::under).rect({a, 0, b - a, y}, 0, {.fill = st.line, .opacity = 0.13});
            }
            day = std::max(end, day + 1);
        }

    // the step whose dates have room beside each other
    const std::string& f = p.date_format;
    const bool clock = f.find_first_of("YDMQXx") == std::string::npos;   // only times of the day
    const auto format_of = [&](Step u) -> std::string {
        if (!p.axis_format.empty()) return p.axis_format;
        switch (u.unit) {
            case 'L': return "%S.%L";
            case 's': return "%H:%M:%S";
            case 'm': case 'h': return "%H:%M";
            case 'M': return "%b";
            case 'y': return "%Y";
            default: return "%b %-d";
        }
    };
    constexpr std::array<Step, 33> kSteps{{{'L', 1}, {'L', 5}, {'L', 20}, {'L', 100}, {'L', 500}, {'s', 1}, {'s', 5}, {'s', 10}, {'s', 30}, {'m', 1}, {'m', 5}, {'m', 10}, {'m', 30},
        {'h', 1}, {'h', 2}, {'h', 3}, {'h', 6}, {'h', 12}, {'d', 1}, {'d', 2}, {'w', 1}, {'w', 2}, {'M', 1}, {'M', 2}, {'M', 3}, {'M', 6}, {'y', 1}, {'y', 2}, {'y', 5}, {'y', 10}, {'y', 50}, {'y', 100}, {'y', 1000}}};
    const auto room = [&](Step u) { return step_ms(u) / span * wide; };
    const auto asked = read_interval(p.interval);
    Step step = kSteps.back();
    if (asked && span / step_ms(*asked) < 400) step = *asked;
    else
        for (const Step& u : kSteps)
            if (room(u) >= std::max(text_width(st, show_date(lo, format_of(u)), small) + 16 * k, 44 * k)) { step = u; break; }

    const std::string format = format_of(step);
    // over the dates what they are part of: the day of an hour, the year of a month
    const std::string over = !p.axis_format.empty() || clock || step.unit == 'y' ? "" : step.unit == 'L' || step.unit == 's' || step.unit == 'm' || step.unit == 'h' ? "%a, %B %-d, %Y" : "%Y";
    const double axis_y = -13 * k;
    const bool twice = rows > 16;              // at the bottom as well: the top is out of sight there
    const Paint grid{.stroke = mix(st.ground, st.line, 0.38), .width = 1};
    double free_from = -1e9, over_from = -1e9;
    std::string part;
    int drawn = 0;
    for (Ms t = floor_to(lo, step, p.week_start); t <= hi && drawn < 1000; t = std::max(next_tick(t, step), t + 1)) {
        if (t < lo) continue;
        ++drawn;
        const double x = x_of(t);
        c.on(Canvas::groups).line({x, -3 * k}, {x, y}, grid);
        const std::string text = show_date(t, format);
        const double w = text_width(st, text, small);
        if (x - w / 2 < free_from) continue;
        free_from = x + w / 2 + 8 * k;
        c.on(Canvas::over).text({x, axis_y}, text, {st.dim, small});
        if (twice) c.text({x, y + 13 * k}, text, {st.dim, small});
        if (over.empty()) continue;
        if (std::string now = show_date(t, over); now != part && x - w / 2 >= over_from) {
            c.text({x - w / 2, axis_y - 18 * k}, now, {mix(st.dim, st.ink, 0.5), small, true, false, false, Anchor::start});
            over_from = x - w / 2 + text_width(st, now, small, true) + 12 * k;
            part = std::move(now);
        }
    }
    if (drawn == 0) c.on(Canvas::over).text({0, axis_y}, show_date(lo, format), {st.dim, small, false, false, false, Anchor::start});

    // markers through it all; their names under the chart, on as many lines as they need
    std::ranges::stable_sort(marks, {}, &Task::start);
    std::vector<double> lines;
    for (const Task* t : marks) {
        const double x = x_of(t->start);
        const std::string hue = readable(st.accent, st.ground, st), name = fitted(st, plain(t->name), small, px * 20);
        c.on(Canvas::edges).line({x, 0}, {x, y + 4 * k}, {.stroke = hue, .width = 1.8});
        const double w = text_width(st, name, small);
        std::size_t at = 0;
        while (at < lines.size() && lines[at] > x - w / 2) ++at;
        if (at == lines.size()) lines.push_back(0);
        lines[at] = x + w / 2 + 8 * k;
        if (at < 12) c.on(Canvas::over).text({x, y + (twice ? 32 : 14) * k + static_cast<double>(at) * 17 * k}, name, {hue, small, true});
    }
    Figure fig = c.finish(pre.title);
    fig.error = problem.text;
    return fig;
}

} // namespace eemacs::core::diagram
