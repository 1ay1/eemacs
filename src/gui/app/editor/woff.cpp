// eemacs::app — WOFF2 and WOFF (woff.hpp).

#include "woff.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <string_view>
#include <utility>

#include <mayag/image/png_decode.hpp>

#if defined(__linux__)
#include <dlfcn.h>
#endif

namespace eemacs::app {

namespace {

using Bytes = std::span<const std::uint8_t>;
using Blob = std::vector<std::uint8_t>;
constexpr std::size_t kMost = 64u << 20;   // no font is this big unpacked

/// Reads big-endian numbers; past the end it reads zeros and says so.
class In {
  public:
    explicit In(Bytes b) : b_(b) {}
    [[nodiscard]] bool ok() const { return ok_; }
    [[nodiscard]] std::size_t at() const { return at_; }
    [[nodiscard]] std::uint32_t u8() {
        if (at_ >= b_.size()) { ok_ = false; return 0; }
        return b_[at_++];
    }
    [[nodiscard]] std::uint32_t u16() { const auto a = u8(); return a << 8 | u8(); }
    [[nodiscard]] std::uint32_t u32() { const auto a = u16(); return a << 16 | u16(); }
    [[nodiscard]] Bytes take(std::size_t n) {
        if (n > b_.size() - at_) { ok_ = false; return {}; }
        const Bytes r = b_.subspan(at_, n);
        at_ += n;
        return r;
    }
    /// WOFF2's two packed numbers: UIntBase128 and 255UInt16.
    [[nodiscard]] std::uint32_t base128() {
        std::uint32_t v = 0;
        for (int i = 0; i < 5; ++i) {
            const auto c = u8();
            if ((i == 0 && c == 0x80) || (v & 0xFE000000u) != 0) break;
            v = v << 7 | (c & 0x7F);
            if ((c & 0x80) == 0) return v;
        }
        ok_ = false;
        return 0;
    }
    [[nodiscard]] std::uint32_t short255() {
        const auto c = u8();
        if (c == 253) return u16();
        if (c == 255) return u8() + 253;
        if (c == 254) return u8() + 506;
        return c;
    }

  private:
    Bytes       b_;
    std::size_t at_ = 0;
    bool        ok_ = true;
};

void put16(Blob& o, std::uint32_t v) {
    o.push_back(static_cast<std::uint8_t>(v >> 8));
    o.push_back(static_cast<std::uint8_t>(v));
}
void put32(Blob& o, std::uint32_t v) {
    put16(o, v >> 16);
    put16(o, v & 0xFFFF);
}

struct Table {
    std::uint32_t tag = 0;
    Blob          data;
};
[[nodiscard]] constexpr std::uint32_t tag_of(std::string_view s) {
    std::uint32_t t = 0;
    for (std::size_t i = 0; i < 4; ++i) t = t << 8 | static_cast<std::uint8_t>(s[i]);
    return t;
}
[[nodiscard]] Table* find(std::vector<Table>& ts, std::string_view tag) {
    const auto it = std::ranges::find(ts, tag_of(tag), &Table::tag);
    return it == ts.end() ? nullptr : &*it;
}

/// The tables as one file.
[[nodiscard]] Blob sfnt(std::uint32_t flavor, std::vector<Table> ts) {
    std::ranges::sort(ts, {}, &Table::tag);
    const auto n = static_cast<std::uint32_t>(ts.size());
    std::uint32_t pow = 1, log = 0;
    while (pow * 2 <= n) { pow *= 2; ++log; }
    Blob o;
    put32(o, flavor);
    put16(o, n);
    put16(o, pow * 16);
    put16(o, log);
    put16(o, n * 16 - pow * 16);
    std::uint32_t at = 12 + n * 16;
    for (const Table& t : ts) {
        std::uint32_t sum = 0;
        for (std::size_t i = 0; i < t.data.size(); ++i) sum += static_cast<std::uint32_t>(t.data[i]) << (24 - 8 * (i & 3));
        put32(o, t.tag);
        put32(o, sum);
        put32(o, at);
        put32(o, static_cast<std::uint32_t>(t.data.size()));
        at += (static_cast<std::uint32_t>(t.data.size()) + 3) & ~3u;
    }
    for (const Table& t : ts) {
        o.insert(o.end(), t.data.begin(), t.data.end());
        while (o.size() % 4 != 0) o.push_back(0);
    }
    return o;
}

// ── WOFF2 ───────────────────────────────────────────────────────────────

constexpr std::string_view kTags =
    "cmapheadhheahmtxmaxpnameOS/2postcvt fpgmglyflocaprepCFF VORGEBDTEBLCgasphdmxkernLTSHPCLTVDMXvheavmtxBASEGDEFGPOSGSUBEBSCJSTFMATH"
    "CBDTCBLCCOLRCPALSVG sbixacntavarbdatblocbslncvarfdscfeatfmtxfvargvarhstyjustlcarmortmorxopbdproptrakZapfSilfGlatGlocFeatSill";
static_assert(kTags.size() == 63 * 4);

[[nodiscard]] bool brotli([[maybe_unused]] Bytes in, [[maybe_unused]] Blob& out) {
#if defined(__linux__)
    using Decode = int (*)(std::size_t, const std::uint8_t*, std::size_t*, std::uint8_t*);
    static void* const lib = ::dlopen("libbrotlidec.so.1", RTLD_NOW | RTLD_LOCAL);
    static const auto decode = lib != nullptr ? reinterpret_cast<Decode>(::dlsym(lib, "BrotliDecoderDecompress")) : nullptr;
    std::size_t n = out.size();
    return decode != nullptr && decode(in.size(), in.data(), &n, out.data()) == 1 && n == out.size();
#else
    return false;
#endif
}

struct Point { int x = 0, y = 0; bool on = false; };

/// The outlines, and each glyph's leftmost point (for hmtx).
[[nodiscard]] bool outlines(Bytes t, Blob& glyf, Blob& loca, std::vector<int>& left) {
    In head(t);
    (void)head.u16();
    const auto options = head.u16(), count = head.u16();
    (void)head.u16();   // which loca it had: ours is always the long one
    std::array<std::size_t, 7> size{};
    for (auto& s : size) s = head.u32();
    std::array<Bytes, 7> stream;
    for (std::size_t i = 0; i < 7; ++i) stream[i] = head.take(size[i]);
    if (!head.ok()) return false;
    In contours(stream[0]), points(stream[1]), glyphs(stream[3]), parts(stream[4]), boxes(stream[5]), code(stream[6]);
    const Bytes flags = stream[2];
    std::size_t flag_at = 0;
    const Bytes has_box = boxes.take(4 * ((count + 31) >> 5));
    const Bytes overlap = (options & 1) != 0 ? head.take((count + 7) >> 3) : Bytes{};
    if (!boxes.ok() || !head.ok()) return false;

    std::vector<Point> pts;
    std::vector<std::uint32_t> ends;
    Blob xs, ys;
    left.assign(count, 0);
    for (std::uint32_t g = 0; g < count; ++g) {
        put32(loca, static_cast<std::uint32_t>(glyf.size()));
        const auto n = contours.u16();
        const bool boxed = (has_box[g >> 3] & 0x80 >> (g & 7)) != 0;
        if (n == 0) {
            if (boxed) return false;
            continue;
        }
        if (n == 0xFFFF) {   // made of others
            if (!boxed) return false;
            put16(glyf, 0xFFFF);
            const Bytes box = boxes.take(8);
            if (!boxes.ok()) return false;
            left[g] = static_cast<std::int16_t>(box[0] << 8 | box[1]);
            glyf.insert(glyf.end(), box.begin(), box.end());
            bool more = true, coded = false;
            while (more) {
                const auto f = parts.u16();
                put16(glyf, f);
                more = (f & 0x20) != 0;
                coded = coded || (f & 0x100) != 0;
                const std::size_t rest = 2u + ((f & 1) != 0 ? 4u : 2u) + ((f & 8) != 0 ? 2u : (f & 0x40) != 0 ? 4u : (f & 0x80) != 0 ? 8u : 0u);
                const Bytes b = parts.take(rest);
                if (!parts.ok()) return false;
                glyf.insert(glyf.end(), b.begin(), b.end());
            }
            if (coded) {
                const auto len = glyphs.short255();
                const Bytes b = code.take(len);
                if (!code.ok()) return false;
                put16(glyf, len);
                glyf.insert(glyf.end(), b.begin(), b.end());
            }
        } else {
            ends.clear();
            std::uint32_t total = 0;
            for (std::uint32_t i = 0; i < n; ++i) ends.push_back((total += points.short255()) - 1);
            if (!points.ok() || total == 0 || total > 65535 || flag_at + total > flags.size()) return false;
            pts.clear();
            int x = 0, y = 0;
            for (std::uint32_t i = 0; i < total; ++i) {
                const int f = flags[flag_at++], k = f & 0x7F;
                const auto sign = [](int bit, int v) { return (bit & 1) != 0 ? v : -v; };
                const auto b = [&] { return static_cast<int>(glyphs.u8()); };
                int dx = 0, dy = 0;
                if (k < 10) dy = sign(k, ((k & 14) << 7) + b());
                else if (k < 20) dx = sign(k, (((k - 10) & 14) << 7) + b());
                else if (k < 84) {
                    const int b0 = k - 20, b1 = b();
                    dx = sign(k, 1 + (b0 & 0x30) + (b1 >> 4));
                    dy = sign(k >> 1, 1 + ((b0 & 0x0C) << 2) + (b1 & 0x0F));
                } else if (k < 120) {
                    const int b0 = k - 84, b1 = b(), b2 = b();
                    dx = sign(k, 1 + ((b0 / 12) << 8) + b1);
                    dy = sign(k >> 1, 1 + (((b0 % 12) >> 2) << 8) + b2);
                } else if (k < 124) {
                    const int b1 = b(), b2 = b(), b3 = b();
                    dx = sign(k, (b1 << 4) + (b2 >> 4));
                    dy = sign(k >> 1, ((b2 & 0x0F) << 8) + b3);
                } else {
                    const int b1 = b(), b2 = b(), b3 = b(), b4 = b();
                    dx = sign(k, (b1 << 8) + b2);
                    dy = sign(k >> 1, (b3 << 8) + b4);
                }
                x += dx;
                y += dy;
                pts.push_back({x, y, (f & 0x80) == 0});
            }
            if (!glyphs.ok()) return false;
            put16(glyf, n);
            if (boxed) {
                const Bytes box = boxes.take(8);
                if (!boxes.ok()) return false;
                left[g] = static_cast<std::int16_t>(box[0] << 8 | box[1]);
                glyf.insert(glyf.end(), box.begin(), box.end());
            } else {
                int x0 = pts[0].x, x1 = x0, y0 = pts[0].y, y1 = y0;
                for (const Point& p : pts) {
                    x0 = std::min(x0, p.x);
                    x1 = std::max(x1, p.x);
                    y0 = std::min(y0, p.y);
                    y1 = std::max(y1, p.y);
                }
                left[g] = x0;
                for (const int v : {x0, y0, x1, y1}) put16(glyf, static_cast<std::uint32_t>(v) & 0xFFFF);
            }
            for (const auto e : ends) put16(glyf, e);
            const auto len = glyphs.short255();
            const Bytes b = code.take(len);
            if (!code.ok()) return false;
            put16(glyf, len);
            glyf.insert(glyf.end(), b.begin(), b.end());

            xs.clear();
            ys.clear();
            int px = 0, py = 0, last = -1;
            std::size_t repeat_at = 0;
            const auto coordinate = [](Blob& o, int d, int is_short, int same) {
                if (d == 0) return same;
                if (d >= -255 && d <= 255) {
                    o.push_back(static_cast<std::uint8_t>(d < 0 ? -d : d));
                    return is_short | (d > 0 ? same : 0);
                }
                put16(o, static_cast<std::uint32_t>(d) & 0xFFFF);
                return 0;
            };
            for (std::size_t i = 0; i < pts.size(); ++i) {
                int f = pts[i].on ? 1 : 0;
                if (i == 0 && !overlap.empty() && (overlap[g >> 3] & 0x80 >> (g & 7)) != 0) f |= 0x40;
                f |= coordinate(xs, pts[i].x - px, 2, 16);
                f |= coordinate(ys, pts[i].y - py, 4, 32);
                px = pts[i].x;
                py = pts[i].y;
                if (f == last && repeat_at != 0 && glyf[repeat_at] < 255) ++glyf[repeat_at];
                else if (f == last && repeat_at == 0) {
                    glyf.back() |= 8;
                    repeat_at = glyf.size();
                    glyf.push_back(1);
                } else {
                    glyf.push_back(static_cast<std::uint8_t>(f));
                    repeat_at = 0;
                    last = f;
                }
            }
            glyf.insert(glyf.end(), xs.begin(), xs.end());
            glyf.insert(glyf.end(), ys.begin(), ys.end());
        }
        while (glyf.size() % 4 != 0) glyf.push_back(0);
        if (glyf.size() > kMost) return false;
    }
    put32(loca, static_cast<std::uint32_t>(glyf.size()));
    return contours.ok();
}

/// hmtx without the bearings that the outlines already say.
[[nodiscard]] bool bearings(Bytes t, std::uint32_t metrics, const std::vector<int>& left, Blob& out) {
    In in(t);
    const auto flags = in.u8(), n = static_cast<std::uint32_t>(left.size());
    if (metrics == 0 || metrics > n) return false;
    std::vector<std::uint32_t> advance(metrics);
    for (auto& a : advance) a = in.u16();
    std::vector<std::uint32_t> lsb(n);
    for (std::uint32_t i = 0; i < n; ++i) {
        const bool said = (flags & (i < metrics ? 1u : 2u)) == 0;
        lsb[i] = said ? in.u16() : static_cast<std::uint32_t>(left[i]) & 0xFFFF;
    }
    for (std::uint32_t i = 0; i < n; ++i) {
        if (i < metrics) put16(out, advance[i]);
        put16(out, lsb[i]);
    }
    return in.ok();
}

[[nodiscard]] Blob woff2(Bytes b) {
    In in(b);
    (void)in.u32();
    const auto flavor = in.u32();
    (void)in.u32();
    const auto count = in.u16();
    (void)in.u16();
    (void)in.u32();
    const auto packed = in.u32();
    (void)in.take(24);
    if (!in.ok() || flavor == tag_of("ttcf") || count == 0 || count > 200) return {};
    struct Entry { std::uint32_t tag = 0, size = 0; bool changed = false; };
    std::vector<Entry> dir;
    std::size_t total = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto f = in.u8();
        Entry e;
        e.tag = (f & 63) == 63 ? in.u32() : tag_of(kTags.substr((f & 63) * 4, 4));
        const auto version = f >> 6;
        const bool outline = e.tag == tag_of("glyf") || e.tag == tag_of("loca");
        e.changed = outline ? version != 3 : version != 0;
        e.size = in.base128();
        if (e.changed) e.size = in.base128();
        total += e.size;
        dir.push_back(e);
    }
    const Bytes data = in.take(packed);
    if (!in.ok() || total == 0 || total > kMost) return {};
    Blob all(total);
    if (!brotli(data, all)) return {};

    std::vector<Table> ts;
    std::vector<int> left;
    Bytes metrics;
    std::size_t at = 0;
    for (const Entry& e : dir) {
        const Bytes t = Bytes(all).subspan(at, e.size);
        at += e.size;
        if (!e.changed) ts.push_back({e.tag, Blob(t.begin(), t.end())});
        else if (e.tag == tag_of("glyf")) {
            Table glyf{e.tag, {}}, loca{tag_of("loca"), {}};
            if (!outlines(t, glyf.data, loca.data, left)) return {};
            ts.push_back(std::move(glyf));
            ts.push_back(std::move(loca));
        } else if (e.tag == tag_of("hmtx")) metrics = t;
        else if (e.tag != tag_of("loca")) return {};
    }
    if (!metrics.empty()) {
        const Table* hhea = find(ts, "hhea");
        if (hhea == nullptr || hhea->data.size() < 36) return {};
        Table hmtx{tag_of("hmtx"), {}};
        if (!bearings(metrics, static_cast<std::uint32_t>(hhea->data[34] << 8 | hhea->data[35]), left, hmtx.data)) return {};
        ts.push_back(std::move(hmtx));
    }
    if (!left.empty()) {
        Table* head = find(ts, "head");
        if (head == nullptr || head->data.size() < 54) return {};
        head->data[50] = 0;
        head->data[51] = 1;   // the long loca
    }
    return sfnt(flavor, std::move(ts));
}

[[nodiscard]] Blob woff(Bytes b) {
    In in(b);
    (void)in.u32();
    const auto flavor = in.u32();
    (void)in.u32();
    const auto count = in.u16();
    (void)in.take(30);
    std::vector<Table> ts;
    std::size_t total = 0;
    for (std::uint32_t i = 0; i < count && in.ok(); ++i) {
        Table t{in.u32(), {}};
        const std::size_t at = in.u32(), packed = in.u32(), size = in.u32();
        (void)in.u32();
        if (!in.ok() || at > b.size() || packed > b.size() - at || packed > size || (total += size) > kMost) return {};
        const Bytes part = b.subspan(at, packed);
        if (packed == size) t.data.assign(part.begin(), part.end());
        else if (!mayag::imageio::zlib_inflate(part, t.data) || t.data.size() != size) return {};
        ts.push_back(std::move(t));
    }
    return in.ok() && !ts.empty() ? sfnt(flavor, std::move(ts)) : Blob{};
}

} // namespace

std::vector<std::uint8_t> unpack_font(std::span<const std::uint8_t> b) {
    if (b.size() < 12) return {};
    const std::uint32_t kind = static_cast<std::uint32_t>(b[0]) << 24 | static_cast<std::uint32_t>(b[1]) << 16 | static_cast<std::uint32_t>(b[2]) << 8 | b[3];
    if (kind == tag_of("wOF2")) return woff2(b);
    if (kind == tag_of("wOFF")) return woff(b);
    if (kind == 0x00010000 || kind == tag_of("OTTO") || kind == tag_of("true") || kind == tag_of("ttcf")) return {b.begin(), b.end()};
    return {};
}

} // namespace eemacs::app
