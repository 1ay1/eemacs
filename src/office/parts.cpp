#include "parts.hpp"

#include <algorithm>
#include <utility>

namespace eemacs::office {

std::map<std::string, Relation> relations(const Zip& z, std::string_view part) {
    const auto slash = part.rfind('/');
    const std::string folder(slash == part.npos ? "" : part.substr(0, slash + 1)), name(slash == part.npos ? part : part.substr(slash + 1));
    std::map<std::string, Relation> out;
    const std::string s = xml::utf8(z.read(folder + "_rels/" + name + ".rels"));
    xml::Reader r(s);
    for (auto k = r.next(); k != xml::Reader::Kind::end; k = r.next()) {
        if (k != xml::Reader::Kind::open || !r.is("Relationship")) continue;
        Relation x{r.at("Type"), r.at("Target"), r.at("TargetMode") == "External"};
        if (!x.outside) x.target = beside(part, x.target);
        out.emplace(r.at("Id"), std::move(x));
    }
    return out;
}

std::string main_part(const Zip& z, std::string_view otherwise) {
    for (const auto& [id, r] : relations(z, "")) if (r.type.ends_with("/officeDocument") && z.has(r.target)) return r.target;
    return std::string(otherwise);
}
std::string related(const std::map<std::string, Relation>& in, std::string_view type) {
    for (const auto& [id, r] : in) if (r.type.ends_with(type) && r.type.size() > type.size() && r.type[r.type.size() - type.size() - 1] == '/') return r.target;
    return {};
}

std::string numeral(long n, std::string_view format) {
    n = std::clamp(n, 0L, 1'000'000L);
    std::string out;
    if (format.ends_with("Letter") && n > 0) out = std::string(static_cast<std::size_t>(std::min((n - 1) / 26, 20L) + 1), static_cast<char>('a' + (n - 1) % 26));
    else if (format.ends_with("Roman") && n > 0 && n < 5000) {
        constexpr std::pair<int, const char*> kRoman[] = {{1000, "m"}, {900, "cm"}, {500, "d"}, {400, "cd"}, {100, "c"}, {90, "xc"}, {50, "l"},
                                                          {40, "xl"},  {10, "x"},   {9, "ix"},  {5, "v"},    {4, "iv"},  {1, "i"}};
        for (const auto& [v, s] : kRoman) while (n >= v) out += s, n -= v;
    } else return format == "decimalZero" && n < 10 ? "0" + std::to_string(n) : std::to_string(n);
    if (format.starts_with("upper")) std::ranges::transform(out, out.begin(), [](char c) { return static_cast<char>(c - 32); });
    return out;
}

bool typewriter(std::string_view font) {
    for (const char* f : {"Courier", "Consolas", "Menlo", "Monaco", "Mono", "Typewriter", "Lucida Console", "Source Code", "Fira Code", "Cascadia"}) if (font.contains(f)) return true;
    return false;
}

std::string symbol(char32_t c, std::string_view font) {
    if (c >= 0xF000 && c < 0xF100) c -= 0xF000;
    std::string out;
    if (font.starts_with("Wingdings")) {
        constexpr std::pair<char32_t, char32_t> kDings[] = {{0x6C, 0x25CF}, {0x6E, 0x25A0}, {0x6F, 0x25A1}, {0x71, 0x2751}, {0x76, 0x2756}, {0xA7, 0x25AA}, {0xA8, 0x25FB}, {0xD8, 0x27A2},
                                                            {0xE0, 0x2192}, {0xE8, 0x2794}, {0xFB, 0x2717}, {0xFC, 0x2713}, {0xFD, 0x2612}, {0xFE, 0x2611}, {0x4A, 0x263A}, {0x28, 0x260E}, {0x2A, 0x2709}};
        const auto it = std::ranges::find(kDings, c, &std::pair<char32_t, char32_t>::first);
        xml::put(out, it != std::end(kDings) ? it->second : 0x2022);
        return out;
    }
    if (font.starts_with("Symbol")) {
        static constexpr std::u32string_view kGreek = U"ΑΒΧΔΕΦΓΗΙϑΚΛΜΝΟΠΘΡΣΤΥςΩΞΨΖ", kSmall = U"αβχδεφγηιϕκλμνοπθρστυϖωξψζ";
        if (c >= 'A' && c <= 'Z') c = kGreek[c - 'A'];
        else if (c >= 'a' && c <= 'z') c = kSmall[c - 'a'];
        else {
            constexpr std::pair<char32_t, char32_t> kSigns[] = {{0xA3, 0x2264}, {0xA5, 0x221E}, {0xAB, 0x2194}, {0xAC, 0x2190}, {0xAD, 0x2191}, {0xAE, 0x2192}, {0xAF, 0x2193}, {0xB0, 0xB0}, {0xB1, 0xB1},
                                                                {0xB3, 0x2265}, {0xB4, 0xD7}, {0xB7, 0x2022}, {0xB8, 0xF7}, {0xB9, 0x2260}, {0xBB, 0x2248}, {0xC5, 0x2295}, {0xC7, 0x2229}, {0xC8, 0x222A},
                                                                {0xCE, 0x2208}, {0xD5, 0x220F}, {0xD6, 0x221A}, {0xDE, 0x21D2}, {0xE5, 0x2211}, {0xF2, 0x222B}, {0x2D, 0x2212},
                                                                {0xD2, 0xAE}, {0xD3, 0xA9}, {0xD4, 0x2122}, {0xE2, 0xAE}, {0xE3, 0xA9}, {0xE4, 0x2122}};
            if (const auto it = std::ranges::find(kSigns, c, &std::pair<char32_t, char32_t>::first); it != std::end(kSigns)) c = it->second;
        }
    }
    xml::put(out, c);
    return out;
}

} // namespace eemacs::office
