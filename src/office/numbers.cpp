#include "numbers.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace eemacs::office {

namespace {

struct Token {
    enum class Kind : char { literal, digit, point, comma, percent, power, slash, date, elapsed, half, words, general } kind;
    std::string text;
};
using K = Token::Kind;

/// The parts between the ; of a format: above 0, below it, 0, words.
[[nodiscard]] std::vector<std::string_view> sections(std::string_view f) {
    std::vector<std::string_view> out;
    std::size_t from = 0;
    bool quoted = false;
    for (std::size_t i = 0; i < f.size(); ++i) {
        if (f[i] == '"') quoted = !quoted;
        else if (quoted) continue;
        else if (f[i] == '\\' || f[i] == '_' || f[i] == '*') ++i;
        else if (f[i] == ';') out.push_back(f.substr(from, i - from)), from = i + 1;
    }
    out.push_back(f.substr(from));
    return out;
}

[[nodiscard]] bool same(std::string_view s, std::size_t at, std::string_view word) {
    return s.size() - at >= word.size() && std::equal(word.begin(), word.end(), s.begin() + static_cast<std::ptrdiff_t>(at),
                                                      [](char a, char b) { return a == static_cast<char>(std::tolower(static_cast<unsigned char>(b))); });
}

[[nodiscard]] std::vector<Token> tokens(std::string_view f) {
    std::vector<Token> out;
    const auto literal = [&](std::string_view s) { if (!out.empty() && out.back().kind == K::literal) out.back().text += s; else out.push_back({K::literal, std::string(s)}); };
    for (std::size_t i = 0; i < f.size(); ++i) {
        const char c = f[i], low = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (c == '"') { const auto e = std::min(f.find('"', i + 1), f.size()); literal(f.substr(i + 1, e - i - 1)); i = e; }
        else if (c == '\\') { if (++i < f.size()) literal(f.substr(i, 1)); }
        else if (c == '_') { ++i; literal(" "); }
        else if (c == '*') ++i;
        else if (c == '[') {
            const auto e = std::min(f.find(']', i), f.size());
            const std::string_view in = f.substr(i + 1, e - i - 1);
            if (in.starts_with('$')) literal(in.substr(1, std::min(in.find('-'), in.size()) - 1));   // [$€-407]
            else if (!in.empty() && in.find_first_not_of("hHmMsS") == in.npos) out.push_back({K::elapsed, std::string(in)});
            i = e;
        }
        else if (same(f, i, "general")) out.push_back({K::general, {}}), i += 6;
        else if (same(f, i, "am/pm")) out.push_back({K::half, "AM/PM"}), i += 4;
        else if (same(f, i, "a/p")) out.push_back({K::half, "A/P"}), i += 2;
        else if (c == '0' || c == '#' || c == '?') out.push_back({K::digit, std::string(1, c)});
        else if (c == '.') out.push_back({K::point, "."});
        else if (c == ',') out.push_back({K::comma, ","});
        else if (c == '%') out.push_back({K::percent, "%"});
        else if (c == '@') out.push_back({K::words, "@"});
        else if (c == '/') out.push_back({K::slash, "/"});
        else if (c == 'E' && i + 1 < f.size() && (f[i + 1] == '+' || f[i + 1] == '-')) out.push_back({K::power, std::string(1, f[++i])});
        else if (low == 'y' || low == 'm' || low == 'd' || low == 'h' || low == 's' || low == 'e') {
            std::size_t e = i;
            while (e < f.size() && std::tolower(static_cast<unsigned char>(f[e])) == low) ++e;
            out.push_back({K::date, std::string(e - i, low)});
            i = e - 1;
        }
        else literal(f.substr(i, 1));
    }
    return out;
}

/// `v` with `places` after the point, rounded as people do: 1.005 is 1.01.
[[nodiscard]] std::string fixed(double v, int places) {
    char out[400];
    std::snprintf(out, sizeof out, "%.*f", places, v * (1 + 1e-15));
    return out;
}

/// What a cell without a format shows.
[[nodiscard]] std::string general(double v) {
    if (v == 0) return "0";
    const double a = std::fabs(v);
    char out[64];
    if (a >= 1e11 || a < 1e-9) {
        std::snprintf(out, sizeof out, "%.5E", v);
        std::string s(out);
        const auto e = s.find('E');
        auto z = e;
        while (z > 0 && s[z - 1] == '0') --z;
        if (z > 0 && s[z - 1] == '.') --z;
        return a >= 1e11 && a < 1e15 && a == std::floor(a) ? fixed(v, 0) : s.erase(z, e - z);
    }
    std::snprintf(out, sizeof out, "%.*f", std::clamp(9 - static_cast<int>(std::floor(std::log10(a))), 0, 9), v);
    std::string s(out);
    if (s.contains('.')) { while (s.ends_with('0')) s.pop_back(); if (s.ends_with('.')) s.pop_back(); }
    return s == "-0" ? "0" : s;
}

struct Day { long year; int month, day, week; };
[[nodiscard]] Day day_of(long serial, bool from_1904) {
    if (from_1904) serial += 1462;
    else if (serial == 60) return {1900, 2, 29, 3};   // a day there never was: Lotus had it, so Excel has
    else if (serial < 60) ++serial;
    long z = serial - 25569 + 719468;                 // days of the calendar that begins in March of the year 0
    const long era = (z >= 0 ? z : z - 146096) / 146097, doe = z - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const long doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    const int month = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
    return {yoe + era * 400 + (month <= 2), month, static_cast<int>(doy - (153 * mp + 2) / 5 + 1), static_cast<int>(((serial - 1) % 7 + 7) % 7)};
}

[[nodiscard]] std::string date(double v, const std::vector<Token>& ts, bool from_1904) {
    static constexpr std::array<const char*, 12> kMonths{"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    static constexpr std::array<const char*, 7> kDays{"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    int places = 0;   // of a second
    bool half = false;
    for (std::size_t i = 0; i < ts.size(); ++i) {
        half = half || ts[i].kind == K::half;
        if (ts[i].kind == K::point) { int n = 0; while (i + 1 < ts.size() && ts[i + 1].kind == K::digit) ++n, ++i; places = std::min(n, 3); }
    }
    const double scale = std::pow(10, places);
    const auto ticks = static_cast<long long>(std::floor(v * 86400 * scale + 0.5));
    const auto whole = static_cast<long long>(scale);
    const long long seconds = ticks / whole;
    const Day d = day_of(static_cast<long>(seconds / 86400), from_1904);
    const int h = static_cast<int>(seconds / 3600 % 24), m = static_cast<int>(seconds / 60 % 60), s = static_cast<int>(seconds % 60);
    const auto two = [](long long n, std::size_t wide) { std::string t = std::to_string(n); return t.size() < wide ? std::string(wide - t.size(), '0') + t : t; };
    std::string out;
    char before = 0;   // the unit last written: an m after an h is minutes
    for (std::size_t i = 0; i < ts.size(); ++i) {
        const Token& t = ts[i];
        const std::size_t n = t.text.size();
        if (t.kind == K::elapsed) {
            const char c = static_cast<char>(std::tolower(static_cast<unsigned char>(t.text[0])));
            out += two(c == 'h' ? seconds / 3600 : c == 'm' ? seconds / 60 : seconds, n);
            before = c;
        } else if (t.kind == K::half) out += t.text == "A/P" ? (h < 12 ? "A" : "P") : (h < 12 ? "AM" : "PM");
        else if (t.kind == K::point) {
            if (i + 1 < ts.size() && ts[i + 1].kind == K::digit) { out += "." + two(ticks % whole, static_cast<std::size_t>(places)); while (i + 1 < ts.size() && ts[i + 1].kind == K::digit) ++i; }
            else out += '.';
        } else if (t.kind != K::date) out += t.text;
        else switch (t.text[0]) {
            case 'y': case 'e': out += n <= 2 && t.text[0] == 'y' ? two(d.year % 100, 2) : std::to_string(d.year); before = 'y'; break;
            case 'd': out += n >= 4 ? kDays[static_cast<std::size_t>(d.week)] : n == 3 ? std::string(kDays[static_cast<std::size_t>(d.week)]).substr(0, 3) : two(d.day, n); before = 'd'; break;
            case 'h': out += two(half ? (h + 11) % 12 + 1 : h, std::min<std::size_t>(n, 2)); before = 'h'; break;
            case 's': out += two(s, std::min<std::size_t>(n, 2)); before = 's'; break;
            default: {
                std::size_t j = i + 1;
                while (j < ts.size() && ts[j].kind == K::literal) ++j;
                const bool minutes = n <= 2 && (before == 'h' || (j < ts.size() && ts[j].kind == K::date && ts[j].text[0] == 's'));
                const std::string name = kMonths[static_cast<std::size_t>(d.month - 1)];
                out += minutes ? two(m, n) : n == 5 ? name.substr(0, 1) : n >= 4 ? name : n == 3 ? name.substr(0, 3) : two(d.month, n);
                before = minutes ? 'n' : 'm';
            }
        }
    }
    return out;
}

/// "# ?/?": 1.5 is "1 1/2".
[[nodiscard]] std::string fraction(double v, const std::vector<Token>& ts, std::size_t slash) {
    std::size_t under = 0;
    long given = 0;
    for (std::size_t i = slash + 1; i < ts.size(); ++i) {
        if (ts[i].kind == K::digit) ++under;
        else if (ts[i].kind == K::literal && std::atol(ts[i].text.c_str()) > 0) given = std::min(std::atol(ts[i].text.c_str()), 100000L);
    }
    const bool whole = std::count_if(ts.begin(), ts.begin() + static_cast<std::ptrdiff_t>(slash), [](const Token& t) { return t.kind == K::literal && t.text.contains(' '); }) > 0;
    const long most = under >= 3 ? 999 : under == 2 ? 99 : 9;
    const double full = whole ? std::floor(v) : 0, rest = v - full;
    long best = 1, over = std::lround(rest);
    for (long d = given ? given : 1; d <= (given ? given : most); ++d) {
        const long n = std::lround(rest * static_cast<double>(d));
        if (d == given || std::fabs(rest - static_cast<double>(n) / static_cast<double>(d)) < std::fabs(rest - static_cast<double>(over) / static_cast<double>(best)) - 1e-12) best = d, over = n;
    }
    if (over == 0) return general(full);
    if (over == best && whole) return general(full + 1);
    return (full > 0 ? general(full) + " " : "") + std::to_string(over) + "/" + std::to_string(best);
}

[[nodiscard]] std::string number(double v, const std::vector<Token>& ts) {
    std::size_t before = 0, zeros = 0, after = 0, must = 0, last = ts.size();
    bool point = false, power = false, grouped = false;
    for (std::size_t i = 0; i < ts.size(); ++i) {
        const Token& t = ts[i];
        if (t.kind == K::percent) v *= 100;
        else if (t.kind == K::slash && before > 0 && !point) return fraction(v, ts, i);
        else if (t.kind == K::power) power = true;
        else if (t.kind == K::point) point = true;
        else if (t.kind == K::digit && !power) {
            last = i;
            if (point) { ++after; if (t.text != "#") must = after; }
            else { ++before; if (t.text == "0" || zeros > 0) ++zeros; }
        }
    }
    for (std::size_t i = 0; i < ts.size(); ++i) if (ts[i].kind == K::comma && last < ts.size()) { if (i > last) v /= 1000; else if (!point || i < last) grouped = true; }
    int ten = 0;
    if (power && v != 0) {
        ten = static_cast<int>(std::floor(std::log10(v)));
        const int step = std::max<int>(1, static_cast<int>(before));
        if (step > 1) ten = static_cast<int>(std::floor(static_cast<double>(ten) / step)) * step;
        v /= std::pow(10, ten);
        if (step == 1 && fixed(v, static_cast<int>(std::min<std::size_t>(after, 30))).starts_with("10")) v /= 10, ++ten;
    }
    std::string digits = fixed(v, static_cast<int>(std::min<std::size_t>(after, 30))), part;
    if (const auto p = digits.find('.'); p != digits.npos) part = digits.substr(p + 1), digits.resize(p);
    while (part.size() > must && part.ends_with('0')) part.pop_back();
    if (digits == "0") digits.clear();
    if (digits.size() < zeros) digits.insert(0, zeros - digits.size(), '0');
    // the first place takes all the digits there are no places for
    std::string out;
    std::size_t place = 0, at = 0, shown = 0;
    bool in_part = false, in_power = false;
    const auto put = [&](std::size_t upto) {
        for (; at < upto; ++at) { out += digits[at]; if (const auto left = digits.size() - at - 1; grouped && left > 0 && left % 3 == 0) out += ','; }
    };
    for (const Token& t : ts) {
        switch (t.kind) {
            case K::literal: out += t.text; break;
            case K::percent: out += '%'; break;
            case K::point:   if (!in_part && before > 0) put(digits.size()); in_part = true; if (!part.empty() || must > 0 || after == 0) out += '.'; break;
            case K::power:   in_power = true; out += 'E'; out += ten < 0 ? "-" : t.text == "+" ? "+" : ""; { const std::string e = std::to_string(std::abs(ten)); std::size_t wide = 0; for (std::size_t i = static_cast<std::size_t>(&t - ts.data()) + 1; i < ts.size() && ts[i].kind == K::digit; ++i) ++wide; out += std::string(e.size() < wide ? wide - e.size() : 0, '0') + e; } break;
            case K::digit:
                if (in_power) break;
                if (in_part) { if (shown < part.size()) out += part[shown++]; break; }
                ++place;
                put(digits.size() > before - place ? digits.size() - (before - place) : 0);
                break;
            case K::general: out += general(v); break;
            case K::words:   out += general(v); break;
            case K::slash:   out += '/'; break;
            default: break;
        }
    }
    return out;
}

} // namespace

std::string number_shown(double v, std::string_view format, bool from_1904) {
    if (!std::isfinite(v)) return "#NUM!";
    if (format.empty() || same(format, 0, "general")) return general(v);
    const auto all = sections(format.substr(0, 400));
    std::size_t pick = v < 0 && all.size() > 1 ? 1 : v == 0 && all.size() > 2 ? 2 : 0;
    if (all[0].starts_with("[<") || all[0].starts_with("[>") || all[0].starts_with("[=")) {   // [>100]
        for (pick = 0; pick + 1 < all.size(); ++pick) {
            const auto s = all[pick];
            if (s.size() < 3 || s[0] != '[' || !std::string_view("<>=").contains(s[1])) break;
            const bool eq = s[2] == '=' || s[2] == '>';
            const double w = std::strtod(std::string(s.substr(eq ? 3 : 2, 40)).c_str(), nullptr);
            if (s[1] == '=' ? v == w : s[1] == '>' ? (eq ? v >= w : v > w) : s[2] == '>' ? v != w : (eq ? v <= w : v < w)) break;
        }
    }
    const auto ts = tokens(all[pick]);
    if (std::ranges::any_of(ts, [](const Token& t) { return t.kind == K::date || t.kind == K::elapsed; })) return v < 0 || v > 2958466 ? general(v) : date(v, ts, from_1904);
    const std::string out = number(std::fabs(v), ts);
    // -0.001 in two places is 0.00
    return v < 0 && pick == 0 && out.find_first_of("123456789") != out.npos ? "-" + out : out;
}

std::string words_shown(std::string_view words, std::string_view format) {
    const auto all = sections(format.substr(0, 400));
    const auto f = all.size() > 3 ? all[3] : all.size() == 1 && all[0].contains('@') ? all[0] : std::string_view("@");
    std::string out;
    for (const Token& t : tokens(f)) { if (t.kind == K::words) out += words; else if (t.kind == K::literal) out += t.text; }
    return out;
}

std::string_view built_in_format(int id) {
    switch (id) {
        case 1: return "0";
        case 2: return "0.00";
        case 3: return "#,##0";
        case 4: return "#,##0.00";
        case 5: case 6: return "$#,##0;-$#,##0";
        case 7: case 8: return "$#,##0.00;-$#,##0.00";
        case 9: return "0%";
        case 10: return "0.00%";
        case 11: return "0.00E+00";
        case 12: return "# ?/?";
        case 13: return "# ?\?/?\?";
        case 14: return "yyyy-mm-dd";   // "the short date", which each country writes its own way
        case 15: return "d-mmm-yy";
        case 16: return "d-mmm";
        case 17: return "mmm-yy";
        case 18: return "h:mm AM/PM";
        case 19: return "h:mm:ss AM/PM";
        case 20: return "h:mm";
        case 21: return "h:mm:ss";
        case 22: return "yyyy-mm-dd h:mm";
        case 37: case 38: return "#,##0;(#,##0)";
        case 39: case 40: return "#,##0.00;(#,##0.00)";
        case 41: case 42: return "#,##0;-#,##0;\"-\"";
        case 43: case 44: return "#,##0.00;-#,##0.00;\"-\"";
        case 45: return "mm:ss";
        case 46: return "[h]:mm:ss";
        case 47: return "mm:ss.0";
        case 48: return "##0.0E+0";
        case 49: return "@";
        default: return "";
    }
}

} // namespace eemacs::office
