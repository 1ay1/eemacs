// eemacs::pictures — what a camera wrote beside its picture: which way up it
// was held, when and with what it was taken, and what its colours mean.

#include "parts.hpp"

#include <eemacs/pictures/inflate.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace eemacs::pictures {

namespace {

using namespace std::string_view_literals;

/// Calls `f(kind, body)` for each part of a JPEG before its pixels, until it says no.
template <class F> void segments(Bytes b, F&& f) {
    for (std::size_t i = 2; i + 4 <= b.size();) {
        if (b[i] != 0xFF) { ++i; continue; }
        const int k = b[i + 1];
        if (k == 0xFF) { ++i; continue; }
        if (k <= 0x01 || (k >= 0xD0 && k <= 0xD8)) { i += 2; continue; }
        if (k == 0xDA || k == 0xD9) return;
        const std::size_t n = std::max(2u, be16(b, i + 2));
        if (n > b.size() - i - 2 || !f(k, b.subspan(i + 4, n - 2))) return;
        i += 2 + n;
    }
}

/// The same for the chunks of a PNG. False when `b` ends before they do.
template <class F> bool chunks(Bytes b, F&& f) {
    for (std::size_t p = 8; p + 8 <= b.size();) {
        const std::size_t n = be32(b, p);
        const std::string_view name = text(b.subspan(p + 4, 4));
        if (n > b.size() - p - 8) return false;
        if (name == "IEND" || !f(name, b.subspan(p + 8, n))) return true;
        p += n + 12;
    }
    return false;
}

/// And of a WebP.
template <class F> bool riff(Bytes b, F&& f) {
    const std::size_t end = static_cast<std::size_t>(le32(b, 4)) + 8;
    std::size_t p = 12;
    while (p + 8 <= std::min(b.size(), end)) {
        const std::size_t n = le32(b, p + 4);
        if (n > b.size() - p - 8) return false;
        if (!f(text(b.subspan(p, 4)), b.subspan(p + 8, n))) return true;
        p += 8 + n + n % 2;
    }
    return p >= end;
}

/// A HEIC's or AVIF's notes: a thing of their own among its pictures.
[[nodiscard]] Bytes heif_notes(Bytes b) {
    Bytes meta{}, items{}, places{};
    boxes(b, [&](std::string_view name, Bytes in) { if (name == "meta" && in.size() > 4) meta = in.subspan(4); });
    boxes(meta, [&](std::string_view name, Bytes in) { if (name == "iinf") items = in; else if (name == "iloc") places = in; });
    std::uint32_t id = 0;
    const std::size_t skip = at8(items, 0) == 0 ? 6 : 8;
    if (items.size() > skip) boxes(items.subspan(skip), [&](std::string_view name, Bytes in) {
        if (name != "infe" || at8(in, 0) < 2) return;
        const bool wide = at8(in, 0) > 2;
        if (const std::size_t at = wide ? 10 : 8; in.size() >= at + 4 && text(in.subspan(at, 4)) == "Exif") id = wide ? be32(in, 4) : be16(in, 4);
    });
    if (id == 0) return {};
    const std::uint32_t version = at8(places, 0), sizes = be16(places, 4);
    std::size_t p = 6;
    const auto number = [&](std::uint32_t n) {
        std::uint64_t v = 0;
        for (; n > 0; --n) v = v << 8 | at8(places, p++);
        return v;
    };
    for (std::uint64_t left = number(version < 2 ? 2 : 4); left > 0 && p < places.size(); --left) {
        const std::uint64_t who = number(version < 2 ? 2 : 4), how = version == 0 ? 0 : number(2) & 15;
        p += 2;
        const std::uint64_t base = number(sizes >> 4 & 15);
        for (std::uint64_t parts = number(2); parts > 0 && p < places.size(); --parts) {
            if (version > 0) p += sizes & 15;
            const std::uint64_t at = base + number(sizes >> 12), n = number(sizes >> 8 & 15);
            if (who != id) continue;
            if (how != 0 || at >= b.size() || n > b.size() - at || n < 4) return {};
            const Bytes in = b.subspan(static_cast<std::size_t>(at), static_cast<std::size_t>(n));
            const std::size_t from = std::size_t{4} + be32(in, 0);   // (what is before them is said first)
            return from < in.size() ? in.subspan(from) : Bytes{};
        }
    }
    return {};
}

[[nodiscard]] Bytes bare(Bytes b) { return text(b).starts_with("Exif\0"sv) && b.size() > 6 ? b.subspan(6) : b; }

/// The notes themselves, laid out as a TIFF is; empty when there are none.
[[nodiscard]] Bytes notes(Bytes b, Format f) {
    Bytes out{};
    if (f == Format::jpeg) segments(b, [&](int k, Bytes in) {
        if (k == 0xE1 && text(in).starts_with("Exif\0"sv)) out = bare(in);
        return out.empty();
    });
    else if (f == Format::png) chunks(b, [&](std::string_view name, Bytes in) {
        if (name == "eXIf") out = bare(in);
        return out.empty();
    });
    else if (f == Format::webp) riff(b, [&](std::string_view name, Bytes in) {
        if (name == "EXIF") out = bare(in);
        return out.empty();
    });
    else if (f == Format::tiff) out = b;
    else if (f == Format::heic || f == Format::avif) out = bare(heif_notes(b));
    else if (f == Format::jxl) boxes(b, [&](std::string_view name, Bytes in) { if (name == "Exif" && in.size() > 4) out = in.subspan(4); });
    return out;
}

struct Notes {
    Bytes b;
    bool top;   // the highest byte first
    explicit Notes(Bytes in) : b(in), top(at8(in, 0) == 'M') {}

    struct Field {
        std::uint32_t tag = 0, type = 0, n = 0;
        std::size_t at = 0;   // of its value
    };
    [[nodiscard]] bool ok() const { return b.size() > 8 && (text(b).starts_with("II*\0"sv) || text(b).starts_with("MM\0*"sv)); }
    [[nodiscard]] std::uint32_t two(std::size_t i) const { return top ? be16(b, i) : le16(b, i); }
    [[nodiscard]] std::uint32_t four(std::size_t i) const { return top ? be32(b, i) : le32(b, i); }
    template <class F> void each(std::size_t at, F&& f) const {
        if (at < 8 || at >= b.size()) return;
        for (std::uint32_t n = two(at), i = 0; i < n && at + 14 + i * 12 <= b.size(); ++i) {
            const std::size_t p = at + 2 + i * 12;
            Field d{.tag = two(p), .type = two(p + 2), .n = four(p + 4), .at = p + 8};
            constexpr std::array<std::uint8_t, 13> kBytes{0, 1, 1, 2, 4, 8, 1, 1, 2, 4, 8, 4, 8};
            const std::uint64_t size = static_cast<std::uint64_t>(d.type < kBytes.size() ? kBytes[d.type] : 0) * d.n;
            if (size > 4) d.at = four(p + 8);
            if (size == 0 || size > b.size() || d.at > b.size() - static_cast<std::size_t>(size)) continue;
            f(d);
        }
    }
    [[nodiscard]] std::uint32_t whole(const Field& f) const { return f.type == 3 ? two(f.at) : f.type == 4 || f.type == 9 ? four(f.at) : at8(b, f.at); }
    /// A share: 5 is one over another, 10 the same with a sign.
    [[nodiscard]] double real(const Field& f, std::uint32_t i = 0) const {
        if (f.type != 5 && f.type != 10) return whole(f);
        if (i >= f.n) return 0;
        const std::uint32_t a = four(f.at + i * 8), of = four(f.at + i * 8 + 4);
        if (of == 0) return 0;
        return f.type == 5 ? static_cast<double>(a) / of : static_cast<double>(static_cast<std::int32_t>(a)) / static_cast<std::int32_t>(of);
    }
    /// Its letters, as far as they can be shown.
    [[nodiscard]] std::string words(const Field& f) const {
        if (f.type != 2) return {};
        std::string s(text(b.subspan(f.at, std::min(f.n, 200u))));
        s.erase(std::min(s.find('\0'), s.size()));
        for (char& c : s) if (static_cast<unsigned char>(c) < 32 || c == 127) c = ' ';
        while (!s.empty() && s.back() == ' ') s.pop_back();
        s.erase(0, std::min(s.find_first_not_of(' '), s.size()));
        if (std::ranges::any_of(s, [](char c) { return static_cast<unsigned char>(c) > 126; })) return {};   // (in who knows what letters)
        return s;
    }
    /// Where the way up is said; 0 when it isn't.
    [[nodiscard]] std::size_t way_at() const {
        std::size_t at = 0;
        if (ok()) each(four(4), [&](const Field& f) { if (f.tag == 0x112 && f.type == 3 && at == 0) at = f.at; });
        return at;
    }
};

/// "%g" with no more than `digits` after the point.
[[nodiscard]] std::string number(double v, int digits) {
    std::array<char, 48> s{};
    std::snprintf(s.data(), s.size(), "%.*f", digits, v);
    std::string out = s.data();
    if (out.find('.') != out.npos) {
        while (out.back() == '0') out.pop_back();
        if (out.back() == '.') out.pop_back();
    }
    return out;
}

} // namespace

int way_up(Bytes b) {
    const Format f = format(b);
    if (f != Format::jpeg && f != Format::png && f != Format::webp && f != Format::tiff) return 1;   // (the others' libraries turn them)
    if (f == Format::webp && (at8(b, 20) & 2) != 0) return 1;   // (it moves)
    if (f == Format::png) {
        bool moves = false;
        chunks(b, [&](std::string_view name, Bytes) { moves = moves || name == "acTL"; return !moves && name != "IDAT"; });
        if (moves) return 1;
    }
    const Notes n(notes(b, f));
    const std::size_t at = n.way_at();
    const std::uint32_t way = at == 0 ? 1 : n.two(at);
    return way >= 1 && way <= 8 ? static_cast<int>(way) : 1;
}

bool says_later(Bytes b) {
    const Format f = format(b);
    if (f == Format::tiff) return !size(b);
    bool found = false;
    if (f == Format::png) return !chunks(b, [&](std::string_view name, Bytes) { found = name == "eXIf"; return !found; }) && !found;
    if (f != Format::webp || text(b).substr(12, 4) != "VP8X" || (at8(b, 20) & 8) == 0) return false;
    return !riff(b, [&](std::string_view name, Bytes) { found = name == "EXIF"; return !found; }) && !found;
}

namespace {
/// A way up as what is done: the sides swapped, then mirrored across and down.
struct Turn { bool swap = false, across = false, down = false; };
constexpr std::array<Turn, 8> kTurns{{{}, {.across = true}, {.across = true, .down = true}, {.down = true},
                                      {.swap = true}, {.swap = true, .across = true}, {.swap = true, .across = true, .down = true}, {.swap = true, .down = true}}};
[[nodiscard]] const Turn& turn(int way) { return kTurns[static_cast<std::size_t>(std::clamp(way, 1, 8) - 1)]; }
} // namespace

int turned_on(int way, int more) {
    const Turn a = turn(way), b = turn(more);
    const Turn t{.swap = a.swap != b.swap, .across = (b.swap ? a.down : a.across) != b.across, .down = (b.swap ? a.across : a.down) != b.down};
    for (int i = 1; i <= 8; ++i)
        if (const Turn& k = turn(i); k.swap == t.swap && k.across == t.across && k.down == t.down) return i;
    return 1;
}

Picture turned(Picture p, int way) {
    const Turn t = turn(way);
    if (!p.ok() || way <= 1 || way > 8) return p;
    Picture out = blank(t.swap ? p.h : p.w, t.swap ? p.w : p.h);
    const std::ptrdiff_t w = out.w, h = out.h, row = p.w;
    // from one pixel to the next, across and down, as steps in the old one
    const std::ptrdiff_t right = (t.swap ? row : 1) * (t.across ? -1 : 1), below = (t.swap ? 1 : row) * (t.down ? -1 : 1);
    const std::uint8_t* const from = p.rgba.data() + ((t.across ? -right * (w - 1) : 0) + (t.down ? -below * (h - 1) : 0)) * 4;
    constexpr std::ptrdiff_t kPatch = 32;   // (a column of a large one is a miss a pixel)
    for (std::ptrdiff_t y0 = 0; y0 < h; y0 += kPatch)
        for (std::ptrdiff_t x0 = 0; x0 < w; x0 += kPatch)
            for (std::ptrdiff_t y = y0; y < std::min(h, y0 + kPatch); ++y) {
                const std::uint8_t* in = from + (y * below + x0 * right) * 4;
                std::uint8_t* to = out.rgba.data() + (y * w + x0) * 4;
                for (std::ptrdiff_t x = x0; x < std::min(w, x0 + kPatch); ++x, in += right * 4, to += 4) std::memcpy(to, in, 4);
            }
    return out;
}

std::vector<std::uint8_t> jpeg_turned(Bytes b, int way) {
    if (format(b) != Format::jpeg || way < 1 || way > 8) return {};
    std::vector<std::uint8_t> out(b.begin(), b.end());
    if (const Notes n(notes(b, Format::jpeg)); n.ok()) {
        const std::size_t at = n.way_at(), from = static_cast<std::size_t>(n.b.data() - b.data());
        if (at == 0) {   // the list of what they say again, with this in it, after them: the rest stays where it was
            const std::size_t list = n.four(4), count = n.two(list);
            if (list < 8 || list + 6 + count * 12 > n.b.size()) return {};
            std::vector<std::uint8_t> more(n.b.size() % 2);
            const std::size_t starts = n.b.size() + more.size();
            const auto put = [&](std::size_t v, int bytes) { for (int k = 0; k < bytes; ++k) more.push_back(static_cast<std::uint8_t>(v >> 8 * (n.top ? bytes - 1 - k : k))); };
            const auto own = [&] { put(0x112, 2), put(3, 2), put(1, 4), put(static_cast<std::size_t>(way), 2), put(0, 2); };
            std::vector<std::size_t> kept;
            for (std::size_t k = 0; k < count; ++k) if (n.two(list + 2 + k * 12) != 0x112) kept.push_back(list + 2 + k * 12);
            put(kept.size() + 1, 2);
            bool said = false;   // (they are in order)
            for (const std::size_t p : kept) {
                if (!said && n.two(p) > 0x112) own(), said = true;
                more.insert(more.end(), n.b.begin() + static_cast<std::ptrdiff_t>(p), n.b.begin() + static_cast<std::ptrdiff_t>(p) + 12);
            }
            if (!said) own();
            put(n.four(list + 2 + count * 12), 4);
            const std::size_t long_now = be16(b, from - 8) + more.size();
            if (long_now > 0xFFFF) return {};
            out[from - 8] = static_cast<std::uint8_t>(long_now >> 8);
            out[from - 7] = static_cast<std::uint8_t>(long_now);
            for (int k = 0; k < 4; ++k) out[from + 4 + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>(starts >> 8 * (n.top ? 3 - k : k));
            out.insert(out.begin() + static_cast<std::ptrdiff_t>(from + n.b.size()), more.begin(), more.end());
            return out;
        }
        const auto i = from + at;
        out[i + (n.top ? 1 : 0)] = static_cast<std::uint8_t>(way);
        out[i + (n.top ? 0 : 1)] = 0;
        return out;
    }
    const std::array<std::uint8_t, 36> notes{0xFF, 0xE1, 0, 34, 'E', 'x', 'i', 'f', 0, 0, 'M', 'M', 0, 42, 0, 0, 0, 8, 0, 1,
                                             0x01, 0x12, 0, 3, 0, 0, 0, 1, 0, static_cast<std::uint8_t>(way), 0, 0, 0, 0, 0, 0};
    // after the first of its parts, when that only says it is a JPEG
    const std::size_t at = at8(b, 2) == 0xFF && at8(b, 3) == 0xE0 ? std::min<std::size_t>(b.size(), 4 + be16(b, 4)) : 2;
    out.insert(out.begin() + static_cast<std::ptrdiff_t>(at), notes.begin(), notes.end());
    return out;
}

std::vector<std::uint8_t> colour_profile(Bytes b) {
    std::vector<std::uint8_t> out;
    const auto take = [&](Bytes in) { out.insert(out.end(), in.begin(), in.end()); };
    switch (format(b)) {
        case Format::jpeg:   // in pieces, one after the other
            segments(b, [&](int k, Bytes in) { if (k == 0xE2 && in.size() > 14 && text(in).starts_with("ICC_PROFILE\0"sv)) take(in.subspan(14)); return true; });
            break;
        case Format::webp:
            riff(b, [&](std::string_view name, Bytes in) { if (name == "ICCP") take(in); return name != "ICCP" && name != "VP8 " && name != "VP8L"; });
            break;
        case Format::png:
            chunks(b, [&](std::string_view name, Bytes in) {
                if (name != "iCCP") return name != "IDAT";
                const std::size_t at = text(in).find('\0');
                if (at == std::string_view::npos || at + 2 >= in.size()) return false;
                const Bytes z = in.subspan(at + 2);
                out.resize(std::min<std::size_t>(z.size() * 1032, 4'000'000));
                out.resize(inflate(z, out));
                return false;
            });
            break;
        case Format::tiff: {
            const Notes n(b);
            if (n.ok()) n.each(n.four(4), [&](const Notes::Field& f) { if (f.tag == 0x8773 && out.empty()) take(b.subspan(f.at, f.n)); });
            break;
        }
        case Format::heic: case Format::avif: {
            Bytes meta{};
            boxes(b, [&](std::string_view name, Bytes in) { if (name == "meta" && in.size() > 4) meta = in.subspan(4); });
            boxes(meta, [&](std::string_view name, Bytes in) {
                if (name == "iprp") boxes(in, [&](std::string_view part, Bytes all) {
                    if (part == "ipco") boxes(all, [&](std::string_view what, Bytes is) {
                        if (what == "colr" && is.size() > 4 && (text(is).starts_with("prof") || text(is).starts_with("rICC")) && out.empty()) take(is.subspan(4));
                    });
                });
            });
            break;
        }
        default: break;
    }
    return out;
}

std::string profile_name(Bytes icc) {
    std::string s;
    for (std::uint32_t i = 0, n = std::min(be32(icc, 128), 100u); i < n && s.empty(); ++i) {
        const std::size_t p = 132 + i * 12, at = be32(icc, p + 4);
        if (p + 12 > icc.size() || at >= icc.size() || text(icc.subspan(p, 4)) != "desc") continue;
        const Bytes in = icc.subspan(at);
        if (text(in).starts_with("desc")) {
            for (std::size_t k = 12; k < in.size() && k < 12 + std::min(be32(in, 8), 80u) && in[k] != 0; ++k) s += static_cast<char>(in[k]);
        } else if (text(in).starts_with("mluc"))
            for (std::size_t k = be32(in, 24), end = k + std::min(be32(in, 20), 160u); k + 1 < std::min(end, in.size()); k += 2) s += in[k] == 0 ? static_cast<char>(in[k + 1]) : '?';
    }
    std::erase_if(s, [](char c) { return c < 32 || c > 126; });
    return s;
}

std::vector<Detail> details(Bytes b) {
    std::string taken, maker, camera, lens, program, place;
    double seconds = 0, stop = 0, iso = 0, length = 0, length35 = 0, up = 0;
    std::array<double, 3> north{}, east{};
    char ns = 0, ew = 0;
    bool below = false, high = false;
    const auto day = [](std::string s) {   // 2024:05:01 12:30:00
        if (s.size() < 10 || s.starts_with("0000") || s[4] != ':' || s[7] != ':') return std::string();
        s[4] = s[7] = '-';
        return s;
    };
    const Notes n(notes(b, format(b)));
    if (n.ok()) {
        std::size_t more = 0, gps = 0;
        n.each(n.four(4), [&](const Notes::Field& f) {
            switch (f.tag) {
                case 0x10F: maker = n.words(f); break;
                case 0x110: camera = n.words(f); break;
                case 0x131: program = n.words(f); break;
                case 0x132: if (taken.empty()) taken = day(n.words(f)); break;
                case 0x8769: more = n.whole(f); break;
                case 0x8825: gps = n.whole(f); break;
                default: break;
            }
        });
        n.each(more, [&](const Notes::Field& f) {
            switch (f.tag) {
                case 0x9003: if (std::string s = day(n.words(f)); !s.empty()) taken = std::move(s); break;
                case 0x829A: seconds = n.real(f); break;
                case 0x829D: stop = n.real(f); break;
                case 0x8827: iso = n.whole(f); break;
                case 0x920A: length = n.real(f); break;
                case 0xA405: length35 = n.whole(f); break;
                case 0xA434: lens = n.words(f); break;
                default: break;
            }
        });
        n.each(gps, [&](const Notes::Field& f) {
            const auto three = [&](std::array<double, 3>& to) { for (std::uint32_t i = 0; i < 3; ++i) to[i] = n.real(f, i); };
            switch (f.tag) {
                case 1: ns = static_cast<char>(at8(n.b, f.at)); break;
                case 2: three(north); break;
                case 3: ew = static_cast<char>(at8(n.b, f.at)); break;
                case 4: three(east); break;
                case 5: below = at8(n.b, f.at) == 1; break;
                case 6: up = n.real(f); high = true; break;
                default: break;
            }
        });
    }
    std::vector<Detail> out;
    const auto say = [&](std::string_view what, std::string is) { if (!is.empty()) out.push_back({what, std::move(is)}); };
    say("Taken", taken);
    // ("Canon" and "Canon EOS R5" is one name)
    say("Camera", camera.empty() || maker.empty() || camera.starts_with(maker.substr(0, maker.find(' '))) ? (camera.empty() ? maker : camera) : maker + " " + camera);
    say("Lens", lens);
    std::string how;
    const auto and_ = [&](const std::string& s) { how += (how.empty() ? "" : ", ") + s; };
    if (seconds > 0 && seconds < 100'000) and_((seconds < 0.3 ? "1/" + number(1 / seconds, 0) : number(seconds, 1)) + " s");
    if (stop > 0 && stop < 1000) and_("f/" + number(stop, 1));
    if (iso > 0) and_("ISO " + number(iso, 0));
    say("Exposure", how);
    if (length > 0 && length < 100'000) say("Focal length", number(length, 1) + " mm" + (length35 > 0 && std::lround(length) != std::lround(length35) ? " (" + number(length35, 0) + " mm on 35 mm film)" : ""));
    const auto degrees = [](const std::array<double, 3>& d) { return d[0] + d[1] / 60 + d[2] / 3600; };
    if ((ns == 'N' || ns == 'S') && (ew == 'E' || ew == 'W') && degrees(north) <= 90 && degrees(east) <= 180 && degrees(north) + degrees(east) > 0) {
        place = number(degrees(north), 5) + "° " + ns + ", " + number(degrees(east), 5) + "° " + ew;
        if (high && up > 0 && up < 100'000) place += ", " + number(up, 0) + " m " + (below ? "below" : "above") + " the sea";
    }
    say("Place", place);
    say("Made with", program);
    say("Colours", profile_name(colour_profile(b)));
    return out;
}

} // namespace eemacs::pictures
