// eemacs-pictures-tests — picture files as pixels: each format eemacs reads
// itself, files that are cut short or broken, and pictures that move.

#include <eemacs/pictures/pictures.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

namespace pics = eemacs::pictures;
using File = std::vector<std::uint8_t>;

int g_failed = 0, g_passed = 0;

#define CHECK(cond)                                                                         \
    do {                                                                                    \
        if (cond) ++g_passed;                                                               \
        else { ++g_failed; std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

[[nodiscard]] File file(std::string_view s) { return {s.begin(), s.end()}; }

/// The pixel there, as 0xRRGGBBAA; 0x1 when there is none.
[[nodiscard]] std::uint32_t at(const pics::Picture& p, int x, int y) {
    if (!p.ok() || x >= p.w || y >= p.h) return 1;
    const std::size_t i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(p.w) + static_cast<std::size_t>(x)) * 4;
    return static_cast<std::uint32_t>(p.rgba[i]) << 24 | static_cast<std::uint32_t>(p.rgba[i + 1]) << 16 | static_cast<std::uint32_t>(p.rgba[i + 2]) << 8 | p.rgba[i + 3];
}

void test_plain() {
    const File ppm = file("P3 2 1 255 255 0 0 0 0 255");
    CHECK(pics::format(ppm) == pics::Format::pnm);
    CHECK((pics::size(ppm) == std::pair{2, 1}));
    const auto p = pics::decode(ppm);
    CHECK(at(p, 0, 0) == 0xFF0000FF);
    CHECK(at(p, 1, 0) == 0x0000FFFF);
    const File xpm = file("/* XPM */\nstatic char* a[] = {\"2 1 2 1\", \". c None\", \"# c #00FF00\", \".#\"};");
    CHECK(pics::format(xpm) == pics::Format::xpm);
    CHECK(at(pics::decode(xpm), 0, 0) == 0);
    CHECK(at(pics::decode(xpm), 1, 0) == 0x00FF00FF);
    CHECK(!pics::decode(file("/* XPM */ {\"9 9 1 1\",\"a c red\",\"aaa\"};")).ok());   // rows are missing
    const File xbm = file("#define a_width 2\n#define a_height 1\nstatic char a_bits[] = { 0x01 };");
    CHECK(pics::format(xbm) == pics::Format::xbm);
    CHECK(at(pics::decode(xbm, 0, 0, {"#ff0000", "#0000ff"}), 0, 0) == 0xFF0000FF);
    CHECK(at(pics::decode(xbm, 0, 0, {"#ff0000", "#0000ff"}), 1, 0) == 0x0000FFFF);
}

constexpr std::uint32_t kRed = 0xFF0000FF, kGreen = 0x00FF00FF, kBlue = 0x0000FFFF, kWhite = 0xFFFFFFFF;

[[nodiscard]] bool near(std::uint32_t a, std::uint32_t b, int by) {
    for (int i = 0; i < 32; i += 8)
        if (std::abs(static_cast<int>(a >> i & 255) - static_cast<int>(b >> i & 255)) > by) return false;
    return true;
}
[[nodiscard]] File sample(const std::string& name) {
    std::ifstream f(EEMACS_TEST_DATA "/pictures/" + name, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
[[nodiscard]] std::unique_ptr<pics::Film> film(const File& b) { return pics::film(std::make_shared<const File>(b)); }
/// The next frame, which is to be there for `ms`.
[[nodiscard]] pics::Picture shown(pics::Film& f, int ms = 50) {
    const auto n = f.next();
    CHECK(n && n->picture && n->ms == ms);
    return n && n->picture ? *n->picture : pics::Picture{};
}

void add(File& f, std::uint32_t v, int bytes) {   // lowest first
    for (int i = 0; i < bytes; ++i) f.push_back(static_cast<std::uint8_t>(i < 4 ? v >> (8 * i) : 0));
}
void add_top(File& f, std::uint32_t v, int bytes) {   // highest first
    for (int i = bytes - 1; i >= 0; --i) f.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
void add(File& f, const File& more) { f.insert(f.end(), more.begin(), more.end()); }

/// `table`: 0xRRGGBB colours, or masks. In an icon there is no file header.
[[nodiscard]] File bmp(int w, int h, int bits, std::uint32_t packing, const std::vector<std::uint32_t>& table, const File& pixels, bool in_icon = false) {
    File f;
    if (!in_icon) {
        f = file("BM");
        add(f, 0, 8);
        add(f, static_cast<std::uint32_t>(54 + table.size() * 4), 4);
    }
    add(f, 40, 4);
    add(f, static_cast<std::uint32_t>(w), 4);
    add(f, static_cast<std::uint32_t>(h), 4);
    add(f, 1, 2);
    add(f, static_cast<std::uint32_t>(bits), 2);
    add(f, packing, 4);
    for (int i = 0; i < 3; ++i) add(f, 0, 4);
    add(f, bits <= 8 ? static_cast<std::uint32_t>(table.size()) : 0, 4);
    add(f, 0, 4);
    for (const std::uint32_t c : table) add(f, c, 4);
    add(f, pixels);
    return f;
}
/// Pictures, each with how wide and high it is said to be. Kind 2: a cursor.
[[nodiscard]] File icon(int kind, const std::vector<std::pair<int, File>>& in) {
    File f, all;
    add(f, 0, 2);
    add(f, static_cast<std::uint32_t>(kind), 2);
    add(f, static_cast<std::uint32_t>(in.size()), 2);
    for (const auto& [side, b] : in) {
        add(f, static_cast<std::uint32_t>(side), 1);
        add(f, static_cast<std::uint32_t>(side), 1);
        add(f, 0, 2);
        add(f, 1, 2);
        add(f, 24, 2);
        add(f, static_cast<std::uint32_t>(b.size()), 4);
        add(f, static_cast<std::uint32_t>(6 + in.size() * 16 + all.size()), 4);
        add(all, b);
    }
    add(f, all);
    return f;
}

/// A picture of a GIF: its colours are red, green, blue and none.
struct Cel { int x, y, w, h, after; std::vector<int> pixels; int hundredths = 5; };
[[nodiscard]] File gif(int w, int h, const std::vector<Cel>& cels, int times = -1) {
    File f = file("GIF89a");
    const auto two = [&](int v) { add(f, static_cast<std::uint32_t>(v), 2); };
    two(w);
    two(h);
    add(f, 0x81, 3);
    add(f, {255, 0, 0, 0, 255, 0, 0, 0, 255, 9, 9, 9});
    if (times >= 0) {
        add(f, {0x21, 0xFF, 11});
        add(f, file("NETSCAPE2.0"));
        add(f, {3, 1});
        two(times);
        f.push_back(0);
    }
    for (const Cel& c : cels) {
        add(f, {0x21, 0xF9, 4, static_cast<std::uint8_t>(c.after << 2 | 1)});
        two(c.hundredths);
        add(f, {3, 0, 0x2C});
        for (const int v : {c.x, c.y, c.w, c.h}) two(v);
        add(f, {0, 2});
        // the table is cleared before every pixel: codes stay three bits
        std::vector<int> codes;
        for (const int p : c.pixels) { codes.push_back(4); codes.push_back(p); }
        codes.push_back(5);
        File data((codes.size() * 3 + 7) / 8);
        for (std::size_t i = 0; i < codes.size() * 3; ++i)
            if ((codes[i / 3] >> (i % 3) & 1) != 0) data[i / 8] = static_cast<std::uint8_t>(data[i / 8] | 1 << (i % 8));
        f.push_back(static_cast<std::uint8_t>(data.size()));
        add(f, data);
        f.push_back(0);
    }
    f.push_back(0x3B);
    return f;
}

void chunk(File& f, std::string_view name, const File& body) {
    add_top(f, static_cast<std::uint32_t>(body.size()), 4);
    add(f, file(name));
    add(f, body);
    add(f, 0, 4);   // (its sum is not looked at)
}
[[nodiscard]] File png_head(std::uint32_t w, std::uint32_t h, std::uint8_t depth, std::uint8_t kind) {
    File f{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'}, head;
    add_top(head, w, 4);
    add_top(head, h, 4);
    add(head, {depth, kind, 0, 0, 0});
    chunk(f, "IHDR", head);
    return f;
}
/// A zlib stream of `b` as it is.
[[nodiscard]] File stored(const File& b) {
    File f{0x78, 0x01, 1};
    add(f, static_cast<std::uint32_t>(b.size()), 2);
    add(f, ~static_cast<std::uint32_t>(b.size()), 2);
    add(f, b);
    add(f, 0, 4);
    return f;
}
struct Shot { std::uint32_t x, y, w, h; std::uint8_t after, over; std::vector<std::uint32_t> pixels; };
[[nodiscard]] File apng(std::uint32_t w, std::uint32_t h, const std::vector<Shot>& shots, std::uint32_t times) {
    File f = png_head(w, h, 8, 6), moves;
    add_top(moves, static_cast<std::uint32_t>(shots.size()), 4);
    add_top(moves, times, 4);
    chunk(f, "acTL", moves);
    std::uint32_t n = 0;
    for (const Shot& s : shots) {
        File how, raw, data;
        const bool first = n == 0;
        for (const std::uint32_t v : {n++, s.w, s.h, s.x, s.y}) add_top(how, v, 4);
        add_top(how, 1, 2);
        add_top(how, 20, 2);
        add(how, {s.after, s.over});
        chunk(f, "fcTL", how);
        for (std::size_t i = 0; i < s.pixels.size(); ++i) {
            if (i % s.w == 0) raw.push_back(0);
            add_top(raw, s.pixels[i], 4);
        }
        if (!first) add_top(data, n++, 4);
        add(data, stored(raw));
        chunk(f, first ? "IDAT" : "fdAT", data);
    }
    chunk(f, "IEND", {});
    return f;
}

/// Red and blue over green and white, 40 by 24.
void check_sample(const pics::Picture& p, int by, const char* name) {
    const bool right = p.w == 40 && p.h == 24 && near(at(p, 4, 4), kRed, by) && near(at(p, 35, 4), kBlue, by) && near(at(p, 4, 20), kGreen, by) && near(at(p, 35, 20), kWhite, by);
    CHECK(right);
    if (!right) std::printf("    %s: %dx%d %08x %08x %08x %08x\n", name, p.w, p.h, at(p, 4, 4), at(p, 35, 4), at(p, 4, 20), at(p, 35, 20));
}
void test_samples() {
    using enum pics::Format;
    for (const char* n : {"420.jpg", "422.jpg", "440.jpg", "444.jpg", "progressive.jpg", "restart.jpg", "cmyk.jpg"}) {
        const File b = sample(n);
        CHECK(pics::format(b) == jpeg);
        CHECK((pics::size(b) == std::pair{40, 24}));
        check_sample(pics::decode(b), 24, n);
        for (const int by : {2, 4, 8}) {   // made small as it is read
            const auto p = pics::decode(b, 40 / by, 24 / by);
            CHECK(p.w == 40 / by && p.h == 24 / by);
            if (by < 8) CHECK(near(at(p, 0, 0), kRed, 40));   // (at an eighth a pixel can stand for colours across the edge)
        }
    }
    const auto grey = pics::decode(sample("grey.jpg"));
    CHECK(near(at(grey, 35, 20), kWhite, 8));
    CHECK((at(grey, 4, 4) >> 24) == (at(grey, 4, 4) >> 8 & 255));
    for (const char* n : {"laced16.png", "palette.png", "still.gif", "laced.gif"}) check_sample(pics::decode(sample(n)), 0, n);
    // by the system's libraries, where it has them
    for (const auto& [n, kind] : {std::pair{"still.webp", webp}, {"still.avif", avif}, {"still.heic", heic}, {"still.jxl", jxl}, {"lzw.tiff", tiff}}) {
        const File b = sample(n);
        CHECK(pics::format(b) == kind);
        const auto p = pics::decode(b);
        // (a libheif can be there without what reads the video in it)
        if (!pics::size(b) || ((kind == avif || kind == heic) && !p.ok())) { std::printf("  skipped: %s (no library here for it)\n", n); continue; }
        CHECK((pics::size(b) == std::pair{40, 24}));
        check_sample(p, kind == avif || kind == heic ? 24 : 0, n);
        for (std::size_t i = 0; i < b.size(); i += 3) static_cast<void>(pics::decode({b.data(), i}));
    }
}

void test_bitmaps() {
    // the lowest row first: green and white under red and blue
    const std::vector<std::uint32_t> table{0xFF0000, 0x0000FF, 0x00FF00, 0xFFFFFF};   // red, blue, green, white
    const auto right = [](const File& f) {
        const auto p = pics::decode(f);
        CHECK(pics::format(f) == pics::Format::bmp);
        CHECK((pics::size(f) == std::pair{2, 2}));
        CHECK(at(p, 0, 0) == kRed && at(p, 1, 0) == kBlue && at(p, 0, 1) == kGreen && at(p, 1, 1) == kWhite);
    };
    right(bmp(2, 2, 8, 0, table, {2, 3, 0, 0, 0, 1, 0, 0}));
    right(bmp(2, 2, 4, 0, table, {0x23, 0, 0, 0, 0x01, 0, 0, 0}));
    right(bmp(2, 2, 24, 0, {}, {0, 255, 0, 255, 255, 255, 0, 0, 0, 0, 255, 255, 0, 0, 0, 0}));
    right(bmp(2, -2, 24, 0, {}, {0, 0, 255, 255, 0, 0, 0, 0, 0, 255, 0, 255, 255, 255, 0, 0}));
    right(bmp(2, 2, 32, 0, {}, {0, 255, 0, 0, 255, 255, 255, 0, 0, 0, 255, 0, 255, 0, 0, 0}));   // the fourth byte says nothing
    right(bmp(2, 2, 16, 0, {}, {0xE0, 0x03, 0xFF, 0x7F, 0x00, 0x7C, 0x1F, 0x00}));               // 5, 5, 5
    right(bmp(2, 2, 16, 3, {0xF800, 0x07E0, 0x001F}, {0xE0, 0x07, 0xFF, 0xFF, 0x00, 0xF8, 0x1F, 0x00}));
    right(bmp(2, 2, 8, 1, table, {1, 2, 1, 3, 0, 0, 1, 0, 1, 1, 0, 1}));
    right(bmp(2, 2, 4, 2, table, {2, 0x23, 0, 0, 2, 0x01, 0, 1}));
    const auto two = pics::decode(bmp(2, 1, 1, 0, {0xFF0000, 0x0000FF}, {0x40, 0, 0, 0}));
    CHECK(at(two, 0, 0) == kRed && at(two, 1, 0) == kBlue);
    const auto raw = pics::decode(bmp(3, 1, 8, 1, table, {0, 3, 0, 1, 2, 0, 0, 1}));   // as they are, and one to make it even
    CHECK(at(raw, 0, 0) == kRed && at(raw, 1, 0) == kBlue && at(raw, 2, 0) == kGreen);

    // the largest in an icon, less what its mask takes away
    const File one = bmp(1, 2, 32, 0, {}, {0, 0, 255, 0, 0, 0, 0, 0}, true);
    const File large = bmp(2, 4, 24, 0, {}, {0, 255, 0, 255, 255, 255, 0, 0, 0, 0, 255, 255, 0, 0, 0, 0, 0x40, 0, 0, 0, 0, 0, 0, 0}, true);
    for (const int kind : {1, 2}) {
        const File f = icon(kind, {{1, one}, {2, large}});
        CHECK(pics::format(f) == pics::Format::ico);
        CHECK((pics::size(f) == std::pair{2, 2}));
        const auto p = pics::decode(f);
        CHECK(at(p, 0, 0) == kRed && at(p, 0, 1) == kGreen && (at(p, 1, 1) & 255) == 0);
    }
    CHECK(at(pics::decode(icon(1, {{40, sample("palette.png")}})), 35, 4) == kBlue);
}

void test_films() {
    CHECK(!film(sample("still.gif")) && !film(sample("palette.png")) && !film(sample("420.jpg")));
    // what is done with a frame before the next: left, cleared, or what was there back
    for (const int after : {1, 2, 3}) {
        const auto f = film(gif(2, 1, {{0, 0, 2, 1, 1, {0, 0}}, {0, 0, 1, 1, after, {1}}, {1, 0, 1, 1, 1, {2}}}));
        CHECK(f && f->w() == 2 && f->h() == 1);
        if (!f) continue;
        CHECK(at(shown(*f), 0, 0) == kRed);
        const auto second = shown(*f);
        CHECK(at(second, 0, 0) == kGreen && at(second, 1, 0) == kRed);
        const auto third = shown(*f);
        CHECK(at(third, 0, 0) == (after == 1 ? kGreen : after == 2 ? 0 : kRed));
        CHECK(at(third, 1, 0) == kBlue);
        CHECK(!f->next() && !f->next());   // no word of again: once
    }
    const std::vector<Cel> two{{0, 0, 2, 1, 1, {0, 0}}, {0, 0, 2, 1, 1, {3, 1}, 0}};
    if (const auto f = film(gif(2, 1, two, 2)); f) {   // twice more
        for (int i = 0; i < 3; ++i) {
            CHECK(at(shown(*f), 1, 0) == kRed);
            const auto p = shown(*f, 100);   // ("at once" is a tenth of a second)
            CHECK(at(p, 0, 0) == kRed && at(p, 1, 0) == kGreen);
        }
        CHECK(!f->next());
    } else CHECK(false);
    if (const auto f = film(gif(2, 1, two, 0)); f) for (int i = 0; i < 100; ++i) CHECK(f->next().has_value());
    else CHECK(false);

    for (const std::uint8_t after : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
        const auto f = film(apng(2, 1, {{0, 0, 2, 1, 0, 0, {kRed, kRed}}, {0, 0, 1, 1, after, 0, {kGreen}}, {1, 0, 1, 1, 0, 1, {0x0000FF80}}}, 2));
        CHECK(f != nullptr);
        for (int i = 0; f && i < 2; ++i) {
            CHECK(at(shown(*f), 0, 0) == kRed);
            const auto second = shown(*f), third = shown(*f);
            CHECK(at(second, 0, 0) == kGreen && at(second, 1, 0) == kRed);
            CHECK(at(third, 0, 0) == (after == 0 ? kGreen : after == 1 ? 0 : kRed));
            CHECK(near(at(third, 1, 0), 0x7F0080FF, 1));   // half blue over red
        }
        CHECK(!f || !f->next());
    }
    if (const auto f = film(sample("film.webp")); f) {
        for (int i = 0; i < 2; ++i) {
            CHECK(at(shown(*f), 4, 4) == kRed);
            CHECK(at(shown(*f), 4, 4) == 0x00FFFFFF);
        }
        CHECK(!f->next());
    } else std::printf("  skipped: animated WebP (no library here for it)\n");
}

void test_svg_and_scaling() {
    const File svg = file("<svg xmlns='http://www.w3.org/2000/svg' width='10' height='5'><rect width='10' height='5'/></svg>");
    CHECK((pics::size(svg) == std::pair{10, 5}));
    const auto p = pics::decode(svg, 40, 0, {"#ff0000", ""});
    CHECK(p.w == 40 && p.h == 20 && at(p, 20, 10) == kRed);
    // ten of ten of ten ...: more than there is time to draw
    std::string many = "<svg xmlns='http://www.w3.org/2000/svg' width='10' height='10'><defs><rect id='a0' width='1' height='1'/>";
    for (int i = 1; i < 10; ++i) {
        many += "<g id='a" + std::to_string(i) + "'>";
        for (int k = 0; k < 10; ++k) many += "<use href='#a" + std::to_string(i - 1) + "'/>";
        many += "</g>";
    }
    CHECK(!pics::decode(file(many + "</defs><use href='#a9'/></svg>")).ok());
    // half of it is see-through: its colour doesn't darken what is seen
    const pics::Picture half{2, 1, {255, 0, 0, 255, 0, 0, 0, 0}};
    CHECK(near(at(pics::scaled(half, 1, 1), 0, 0), 0xFF000080, 1));
    CHECK(pics::scaled(half, 8, 4).ok() && !pics::scaled(half, 0, 4).ok());
}

[[nodiscard]] std::vector<std::pair<std::string, File>> all_kinds() {
    std::vector<std::pair<std::string, File>> v;
    for (const char* n : {"420.jpg", "cmyk.jpg", "progressive.jpg", "restart.jpg", "laced16.png", "palette.png", "still.gif", "laced.gif"}) v.emplace_back(n, sample(n));
    v.emplace_back("film.gif", gif(4, 2, {{0, 0, 4, 2, 1, {0, 1, 2, 3, 0, 1, 2, 3}}, {1, 0, 2, 2, 3, {1, 1, 2, 2}}, {0, 0, 2, 1, 2, {2, 0}}}, 3));
    v.emplace_back("film.png", apng(2, 2, {{0, 0, 2, 2, 2, 0, {kRed, kRed, kBlue, kBlue}}, {1, 0, 1, 2, 1, 1, {kGreen, 0x80}}}, 2));
    v.emplace_back("runs.bmp", bmp(4, 2, 8, 1, {1, 2, 3}, {4, 2, 0, 0, 0, 3, 1, 2, 0, 0, 0, 2, 1, 1, 0, 1}));
    v.emplace_back("half.bmp", bmp(4, 2, 4, 2, {1, 2, 3}, {4, 0x12, 0, 0, 0, 4, 0x12, 0x10, 0, 1}));
    v.emplace_back("masks.bmp", bmp(2, 1, 16, 3, {0xF800, 0x07E0, 0x001F}, {1, 2, 3, 4}));
    v.emplace_back("a.ico", icon(1, {{2, bmp(2, 4, 24, 0, {}, File(24, 7), true)}, {40, sample("palette.png")}}));
    v.emplace_back("a.svg", file("<svg width='8' height='8' viewBox='0 0 8 8'><defs><g id='a'><circle r='3'/></g></defs><use href='#a'/><path d='M0 0L4 4z' fill='#f00'/></svg>"));
    v.emplace_back("a.xpm", file("/* XPM */ {\"2 2 2 1\", \". c None\", \"# c #00FF00\", \".#\", \"#.\"};"));
    v.emplace_back("a.xbm", file("#define a_width 9\n#define a_height 2\nstatic char a_bits[] = { 0x01, 0x01, 0xff, 0x00 };"));
    for (const char* s : {"P1 2 2 0 1 1 0", "P2 2 1 9 3 9", "P3 1 1 255 1 2 3", "P4 8 2 ab", "P5 2 2 255 abcd", "P6 1 2 255 abcdef"}) v.emplace_back(std::string(s, 2), file(s));
    return v;
}

/// Whatever it is, it is over soon and what comes out makes sense.
void try_out(const File& b) {
    const auto p = pics::decode(b, 7, 5);
    CHECK(p.rgba.empty() || p.ok());
    static_cast<void>(pics::decode(b));
    static_cast<void>(pics::size(b));
    if (const auto f = film(b); f)
        for (int i = 0; i < 8; ++i) {
            const auto n = f->next();
            if (!n) break;
            CHECK(n->picture && n->picture->ok() && n->ms >= 20);
        }
}

void test_broken() {
    const auto start = std::chrono::steady_clock::now();
    std::mt19937 dice(1);
    int files = 0;
    for (const auto& [name, whole] : all_kinds()) {
        const bool ok = pics::decode(whole).ok();
        CHECK(ok);
        if (!ok) { std::printf("    %s\n", name.c_str()); continue; }
        for (std::size_t n = 0; n < whole.size(); ++n, ++files) try_out({whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(n)});
        for (int i = 0; i < 400; ++i, ++files) {
            File b = whole;
            for (std::size_t k = dice() % 4 + 1; k > 0; --k) b[dice() % b.size()] = static_cast<std::uint8_t>(dice());
            try_out(b);
        }
    }
    std::printf("  %d broken files in %.1f s\n", files, std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    // one cut short is shown as far as it goes
    const File jpg = sample("444.jpg");
    CHECK(pics::decode({jpg.data(), jpg.size() - 40}).ok());
}

/// A camera's notes that say `way`, one byte order or the other.
[[nodiscard]] File notes(int way, bool top) {
    const auto put = [&](File& f, std::uint32_t v, int n) { if (top) add_top(f, v, n); else add(f, v, n); };
    File f = file(top ? "MM" : "II");
    put(f, 42, 2);
    put(f, 8, 4);
    put(f, 3, 2);
    const auto field = [&](std::uint32_t tag, std::uint32_t type, std::uint32_t n) { put(f, tag, 2); put(f, type, 2); put(f, n, 4); };
    field(0x110, 2, 4);
    add(f, file("Cam"));
    f.push_back(0);
    field(0x112, 3, 1);
    put(f, static_cast<std::uint32_t>(way), 2);
    put(f, 0, 2);
    field(0x8769, 4, 1);
    put(f, 50, 4);
    put(f, 0, 4);
    put(f, 2, 2);   // (at 50)
    field(0x829A, 5, 1);
    put(f, 80, 4);
    field(0x8827, 3, 1);
    put(f, 200, 2);
    put(f, 0, 2);
    put(f, 0, 4);
    put(f, 1, 4);   // (at 80)
    put(f, 250, 4);
    return f;
}

void test_ways_up() {
    // 3 by 2, each pixel its own; how each way lies in the file, upright again
    const std::array<std::uint32_t, 6> px{kRed, kGreen, kBlue, kWhite, 0x808080FF, 0x000000FF};
    pics::Picture p{3, 2, {}};
    for (const std::uint32_t c : px) add_top(p.rgba, c, 4);
    const auto corners = [](const pics::Picture& t) { return std::array{at(t, 0, 0), at(t, t.w - 1, 0), at(t, 0, t.h - 1), at(t, t.w - 1, t.h - 1)}; };
    const std::uint32_t a = kRed, b = kBlue, c = kWhite, d = 0x000000FF;
    const std::array<std::array<std::uint32_t, 4>, 8> want{{{a, b, c, d}, {b, a, d, c}, {d, c, b, a}, {c, d, a, b}, {a, c, b, d}, {c, a, d, b}, {d, b, c, a}, {b, d, a, c}}};
    for (int way = 1; way <= 8; ++way) {
        const auto t = pics::turned(p, way);
        CHECK(t.w == (way >= 5 ? 2 : 3) && t.h == (way >= 5 ? 3 : 2));
        CHECK(corners(t) == want[static_cast<std::size_t>(way - 1)]);
        for (int more = 1; more <= 8; ++more) CHECK(pics::turned(t, more).rgba == pics::turned(p, pics::turned_on(way, more)).rgba);
    }
    // in each kind of file: the sample is red, blue / green, white
    const auto upright = [](const File& f, int way, int by, const char* name) {
        CHECK(pics::way_up(f) == way);
        const std::pair want_size = way >= 5 ? std::pair{24, 40} : std::pair{40, 24};
        CHECK((pics::size(f) == want_size));
        const auto got = pics::decode(f), whole = pics::decode(f, want_size.first, want_size.second), half = pics::decode(f, want_size.first / 2, want_size.second / 2);
        CHECK((std::pair{got.w, got.h} == want_size));
        CHECK(whole.w * want_size.second == whole.h * want_size.first && half.w * want_size.second == half.h * want_size.first);
        const std::array<std::array<std::uint32_t, 4>, 8> is{{{kRed, kBlue, kGreen, kWhite}, {kBlue, kRed, kWhite, kGreen}, {kWhite, kGreen, kBlue, kRed}, {kGreen, kWhite, kRed, kBlue},
                                                              {kRed, kGreen, kBlue, kWhite}, {kGreen, kRed, kWhite, kBlue}, {kWhite, kBlue, kGreen, kRed}, {kBlue, kWhite, kRed, kGreen}}};
        const auto& w = is[static_cast<std::size_t>(way - 1)];
        const bool right = near(at(got, 4, 4), w[0], by) && near(at(got, got.w - 5, 4), w[1], by) && near(at(got, 4, got.h - 5), w[2], by) && near(at(got, got.w - 5, got.h - 5), w[3], by);
        CHECK(right);
        if (!right) std::printf("    %s lying %d\n", name, way);
    };
    for (int way = 1; way <= 8; ++way)
        for (const bool top : {false, true}) {
            const File n = notes(way, top);
            File jpg = sample("420.jpg"), seg{0xFF, 0xE1};
            add_top(seg, static_cast<std::uint32_t>(n.size() + 8), 2);
            add(seg, file("Exif"));
            add(seg, {0, 0});
            add(seg, n);
            jpg.insert(jpg.begin() + 2, seg.begin(), seg.end());
            upright(jpg, way, 24, "JPEG");
            // said anew without touching a pixel, in one that says it and in one that doesn't
            upright(pics::jpeg_turned(jpg, 9 - way), 9 - way, 24, "JPEG");
            CHECK(pics::jpeg_turned(jpg, 9 - way).size() == jpg.size());
            upright(pics::jpeg_turned(sample("420.jpg"), way), way, 24, "JPEG");
            // and in one whose notes say everything but that: they stay
            File bare = jpg;
            const auto tag = std::ranges::search(bare, top ? File{0x01, 0x12, 0, 3} : File{0x12, 0x01, 3, 0}).begin();
            CHECK(tag != bare.end());
            if (tag != bare.end()) tag[top ? 1 : 0] = 0x13;
            const File said = pics::jpeg_turned(bare, way);
            upright(said, way, 24, "JPEG");
            CHECK(pics::details(said).size() == 2);
            if (const auto s = pics::details(jpg); s.size() == 2) CHECK(s[0].what == "Camera" && s[0].is == "Cam" && s[1].what == "Exposure" && s[1].is == "1/250 s, ISO 200");
            else CHECK(s.size() == 2);

            File png = sample("palette.png"), more;
            chunk(more, "eXIf", n);
            png.insert(png.begin() + 33, more.begin(), more.end());
            upright(png, way, 0, "PNG");
            CHECK(!pics::says_later(png));
            File late = sample("palette.png");   // after its pixels, where the start of the file doesn't say it
            late.insert(late.end() - 12, more.begin(), more.end());
            upright(late, way, 0, "PNG");
            CHECK(pics::says_later({late.data(), late.size() - more.size() - 12}) && !pics::says_later(late));

            File webp = file("RIFF"), in = file("WEBPVP8X"), still = sample("still.webp");
            add(in, 10, 4);
            add(in, 8, 4);
            add(in, 39, 3);
            add(in, 23, 3);
            in.insert(in.end(), still.begin() + 12, still.end());
            const std::size_t before = in.size() + 8;
            add(in, file("EXIF"));
            add(in, static_cast<std::uint32_t>(n.size()), 4);
            add(in, n);
            add(webp, static_cast<std::uint32_t>(in.size()), 4);
            add(webp, in);
            if (pics::size(still)) {
                upright(webp, way, 0, "WebP");
                CHECK(pics::says_later({webp.data(), before}) && !pics::says_later(webp));
            }
        }
    // a TIFF says it among the rest of what it says
    File tiff = sample("lzw.tiff");
    if (pics::size(tiff) && tiff[0] == 'I') {
        const std::size_t dir = static_cast<std::size_t>(tiff[4]) | static_cast<std::size_t>(tiff[5]) << 8;
        bool said = false;
        for (std::size_t i = 0; i < tiff[dir]; ++i)
            if (const std::size_t f = dir + 2 + i * 12; tiff[f] == 0x12 && tiff[f + 1] == 1)
                for (int way = 1; way <= 8; ++way) { said = true; tiff[f + 8] = static_cast<std::uint8_t>(way); upright(tiff, way, 0, "TIFF"); }
        if (!said) std::printf("  skipped: the TIFF says no way up\n");
    }
    CHECK(pics::way_up(sample("420.jpg")) == 1);
    CHECK(pics::is_picture("a.JPG") && pics::is_picture("/x/b.jpeg") && !pics::is_picture("a.jpgx") && !pics::is_picture("png") && !pics::is_picture("a.txt"));
}

void test_too_large() {
    File png = png_head(20000, 5001, 8, 6);
    chunk(png, "IDAT", stored({0, 1, 2, 3, 4}));
    CHECK(!pics::size(png) && !pics::decode(png).ok());
    CHECK(pics::size(png_head(20000, 5000, 8, 6)).has_value());
    File jpg = sample("420.jpg");
    for (std::size_t i = 0; i + 9 < jpg.size(); ++i)
        if (jpg[i] == 0xFF && jpg[i + 1] == 0xC0) { std::fill_n(jpg.begin() + static_cast<std::ptrdiff_t>(i) + 5, 4, std::uint8_t{0xFF}); break; }
    CHECK(!pics::size(jpg) && !pics::decode(jpg).ok());
    CHECK(!pics::decode(gif(65535, 65535, {{0, 0, 1, 1, 1, {0}}})).ok());
    CHECK(!film(gif(9000, 9000, {{0, 0, 1, 1, 1, {0}}, {0, 0, 1, 1, 1, {1}}})));
    CHECK(!pics::decode(bmp(100000, 100000, 24, 0, {}, File(64))).ok());
    CHECK(!pics::decode(bmp(2, static_cast<int>(0x80000000u), 24, 0, {}, File(64))).ok());
    for (const char* s : {"P5 100000 100000 255 a", "#define a_width 99999\n#define a_height 99999\n{0};", "/* XPM */ {\"99999 99999 1 1\", \". c red\", \".\"};"}) CHECK(!pics::decode(file(s)).ok());
}

} // namespace

void test_png_out() {
    std::printf("a PNG written is the same picture read again\n");
    for (const bool clear : {false, true}) {
        eemacs::pictures::Picture p{.w = 57, .h = 31, .rgba = {}};
        for (int i = 0; i < p.w * p.h; ++i)
            for (const int v : {i * 7, i / 3, i % 57 * 4, clear ? i * 13 : 255}) p.rgba.push_back(static_cast<std::uint8_t>(v));
        const auto file = eemacs::pictures::png_of(p);
        const auto back = eemacs::pictures::decode(file);
        CHECK(back.w == p.w && back.h == p.h && back.rgba == p.rgba);
        CHECK(file.size() < p.rgba.size());
    }
    CHECK(eemacs::pictures::png_of({}).empty());
}

int main() {
    test_png_out();
    test_plain();
    test_samples();
    test_bitmaps();
    test_films();
    test_svg_and_scaling();
    test_ways_up();
    test_broken();
    test_too_large();
    std::printf("%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
