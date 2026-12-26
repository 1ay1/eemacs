// eemacs::app — <canvas> on a bitmap (web_canvas.hpp).

#include "web_canvas.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
#include <numbers>
#include <string_view>
#include <utility>

#include <mayag/font/system.hpp>
#include <mayag/image/coverage.hpp>
#include <mayag/image/png.hpp>

#include "editor/images.hpp"
#include "editor/web_fonts.hpp"

namespace eemacs::app {

namespace {

using eemacs::elisp::CanvasOp;
using mayag::Vec2;
using Bytes = std::vector<std::uint8_t>;
using Edges = std::vector<std::pair<Vec2, Vec2>>;
constexpr double kPi = std::numbers::pi;
constexpr int kMostSide = 16384;
constexpr long long kMostPixels = 100'000'000;

struct Point { double x = 0, y = 0; };

struct Matrix {
    double a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;
    [[nodiscard]] Point operator()(double x, double y) const { return {a * x + c * y + e, b * x + d * y + f}; }
    [[nodiscard]] Matrix operator*(const Matrix& o) const {
        return {a * o.a + c * o.b, b * o.a + d * o.b, a * o.c + c * o.d, b * o.c + d * o.d, a * o.e + c * o.f + e, b * o.e + d * o.f + f};
    }
    [[nodiscard]] double det() const { return a * d - b * c; }
    [[nodiscard]] Matrix inverse() const {
        const double k = det();
        if (std::abs(k) < 1e-12) return {0, 0, 0, 0, 0, 0};
        return {d / k, -b / k, -c / k, a / k, (c * f - d * e) / k, (b * e - a * f) / k};
    }
    [[nodiscard]] double scale() const { return std::sqrt(std::abs(det())); }
    [[nodiscard]] bool upright() const { return std::abs(b) < 1e-9 && std::abs(c) < 1e-9; }
};

/// RGBA, premultiplied.
struct Picture { int w = 0, h = 0; Bytes px; };

struct Paint {
    enum class Kind { solid, linear, radial, conic, pattern } kind = Kind::solid;
    std::array<float, 4> colour{0, 0, 0, 1};                 // straight
    std::array<double, 6> at{};
    std::vector<std::pair<double, std::array<float, 4>>> stops;
    std::shared_ptr<const Picture> tile;
    bool rx = true, ry = true;
};

struct Clip {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    std::shared_ptr<const Bytes> mask;                       // the whole canvas's; null: all of the box
};

struct State {
    Matrix m;
    Paint fill, stroke;
    double width = 1, miter = 10, dash_at = 0, alpha = 1, spacing = 0, blur = 0, sx = 0, sy = 0;
    int cap = 0, join = 0, op = 0, align = 0, baseline = 0;
    std::vector<double> dash;
    double size = 10;
    int weight = 400;
    bool italic = false, smooth = true;
    std::string family = "sans-serif";
    std::array<float, 4> shadow{0, 0, 0, 0};
    Clip clip;
};

struct Line { std::vector<Point> p; bool closed = false; };  // on the bitmap
using Path = std::vector<Line>;

/// How much of each pixel in a box is covered.
struct Mask { int x = 0, y = 0, w = 0, h = 0; Bytes a; };

struct Canvas {
    Picture pic;
    State s;
    std::vector<State> saved;
    Path path;
    std::vector<Path> kept;
};
std::map<int, Canvas> g_canvases;
std::map<std::string, std::shared_ptr<const Picture>> g_pictures;   // decoded files

[[nodiscard]] std::array<float, 4> colour_of(double v) {
    const auto c = static_cast<std::uint32_t>(static_cast<std::int64_t>(v));
    return {static_cast<float>(c >> 16 & 255) / 255, static_cast<float>(c >> 8 & 255) / 255, static_cast<float>(c & 255) / 255, static_cast<float>(c >> 24) / 255};
}

void resize(Canvas& c, int w, int h) {
    w = std::clamp(w, 0, kMostSide);
    h = std::clamp(h, 0, kMostSide);
    if (static_cast<long long>(w) * h > kMostPixels) w = h = 0;
    c.pic.w = w;
    c.pic.h = h;
    c.pic.px.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 0);
    c.s = {};
    c.s.clip = {0, 0, w, h, nullptr};
    c.saved.clear();
    c.path.clear();
    c.kept.clear();
}

// ── coverage ────────────────────────────────────────────────────────────

[[nodiscard]] Mask cover(const Canvas& c, const Edges& edges, bool even_odd) {
    Mask m;
    if (edges.empty()) return m;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (const auto& [p, q] : edges) {
        x0 = std::min({x0, p.x, q.x});
        x1 = std::max({x1, p.x, q.x});
        y0 = std::min({y0, p.y, q.y});
        y1 = std::max({y1, p.y, q.y});
    }
    const Clip& k = c.s.clip;
    const auto low = [](float v, int l) { return v < static_cast<float>(l) ? l : v > 1e6f ? 1'000'000 : static_cast<int>(std::floor(v)); };
    const auto high = [](float v, int l) { return v > static_cast<float>(l) ? l : v < -1e6f ? -1'000'000 : static_cast<int>(std::ceil(v)); };
    m.x = low(x0, k.x0);
    m.y = low(y0, k.y0);
    m.w = high(x1, k.x1) - m.x;
    m.h = high(y1, k.y1) - m.y;
    if (m.w <= 0 || m.h <= 0) return {};
    mayag::typo::Rasterizer r(m.w, m.h, true);
    const Vec2 o{static_cast<float>(m.x), static_cast<float>(m.y)};
    for (const auto& [p, q] : edges) r.add_edge({p.x - o.x, p.y - o.y}, {q.x - o.x, q.y - o.y});
    m.a = r.resolve(even_odd).pixels;
    return m;
}

[[nodiscard]] Mask cover_box(const Clip& k, double x0, double y0, double x1, double y1) {
    if (x0 > x1) std::swap(x0, x1);
    if (y0 > y1) std::swap(y0, y1);
    Mask m;
    x0 = std::max<double>(x0, k.x0);
    y0 = std::max<double>(y0, k.y0);
    x1 = std::min<double>(x1, k.x1);
    y1 = std::min<double>(y1, k.y1);
    if (!(x1 > x0) || !(y1 > y0)) return m;
    m.x = static_cast<int>(std::floor(x0 + 1e-6));
    m.y = static_cast<int>(std::floor(y0 + 1e-6));
    m.w = static_cast<int>(std::ceil(x1 - 1e-6)) - m.x;
    m.h = static_cast<int>(std::ceil(y1 - 1e-6)) - m.y;
    if (m.w <= 0 || m.h <= 0) return {};
    m.a.resize(static_cast<std::size_t>(m.w) * static_cast<std::size_t>(m.h));
    const auto part = [](double lo, double hi, int i) { return std::clamp(std::min(hi, i + 1.0) - std::max(lo, static_cast<double>(i)), 0.0, 1.0); };
    for (int y = 0; y < m.h; ++y) {
        const double v = part(y0, y1, m.y + y) * 255;
        std::uint8_t* row = &m.a[static_cast<std::size_t>(y) * static_cast<std::size_t>(m.w)];
        for (int x = 0; x < m.w; ++x) row[x] = static_cast<std::uint8_t>(v * part(x0, x1, m.x + x) + 0.5);
    }
    return m;
}

[[nodiscard]] Vec2 at(Point p) { return {static_cast<float>(p.x), static_cast<float>(p.y)}; }
void add_polygon(Edges& e, const std::vector<Point>& p) {
    for (std::size_t i = 0; i < p.size(); ++i) e.emplace_back(at(p[i]), at(p[(i + 1) % p.size()]));
}
[[nodiscard]] Edges edges_of(const Path& path) {
    Edges e;
    for (const Line& l : path)
        if (l.p.size() > 1) add_polygon(e, l.p);
    return e;
}

/// `path` drawn along with the state's pen, whose shape is of user space.
[[nodiscard]] Edges stroke_edges(const State& s, const Path& path) {
    Edges out;
    const Matrix back = s.m.inverse();
    if (s.width <= 0 || back.det() == 0) return out;
    const double r = s.width / 2;
    // every piece turns the same way, so where they overlap they add up to one
    const auto piece = [&](std::vector<Point> p) {
        double area = 0;
        for (Point& q : p) q = s.m(q.x, q.y);
        for (std::size_t i = 0; i < p.size(); ++i) {
            const Point &u = p[i], &v = p[(i + 1) % p.size()];
            area += u.x * v.y - v.x * u.y;
        }
        if (area < 0) std::ranges::reverse(p);
        add_polygon(out, p);
    };
    const auto disc = [&](Point c) {
        const int n = std::clamp(static_cast<int>(std::sqrt(r * s.m.scale()) * 8), 8, 200);
        std::vector<Point> p;
        for (int i = 0; i < n; ++i) p.push_back({c.x + r * std::cos(2 * kPi * i / n), c.y + r * std::sin(2 * kPi * i / n)});
        piece(std::move(p));
    };
    const auto run = [&](const std::vector<Point>& in, bool closed) {
        std::vector<Point> p;
        for (const Point& q : in)
            if (p.empty() || std::hypot(q.x - p.back().x, q.y - p.back().y) > 1e-6) p.push_back(q);
        if (closed && p.size() > 1 && std::hypot(p.front().x - p.back().x, p.front().y - p.back().y) < 1e-6) p.pop_back();
        if (p.size() == 1) {
            if (s.cap == 1) disc(p[0]);
            else if (s.cap == 2) piece({{p[0].x - r, p[0].y - r}, {p[0].x + r, p[0].y - r}, {p[0].x + r, p[0].y + r}, {p[0].x - r, p[0].y + r}});
            return;
        }
        if (p.size() < 2) return;
        const std::size_t n = p.size(), count = closed ? n : n - 1;
        const auto dir = [&](std::size_t i) {
            const Point &u = p[i], &v = p[(i + 1) % n];
            const double l = std::hypot(v.x - u.x, v.y - u.y);
            return Point{(v.x - u.x) / l, (v.y - u.y) / l};
        };
        for (std::size_t i = 0; i < count; ++i) {
            Point u = p[i], v = p[(i + 1) % n];
            const Point d = dir(i);
            if (!closed && s.cap == 2) {
                if (i == 0) u = {u.x - d.x * r, u.y - d.y * r};
                if (i + 1 == count) v = {v.x + d.x * r, v.y + d.y * r};
            }
            const double nx = -d.y * r, ny = d.x * r;
            piece({{u.x + nx, u.y + ny}, {v.x + nx, v.y + ny}, {v.x - nx, v.y - ny}, {u.x - nx, u.y - ny}});
        }
        if (!closed && s.cap == 1) {
            disc(p.front());
            disc(p.back());
        }
        for (std::size_t i = closed ? 0 : 1; i < (closed ? n : n - 1); ++i) {
            const Point c = p[i], a = dir((i + n - 1) % n), b = dir(i);
            const double turn = a.x * b.y - a.y * b.x, along = a.x * b.x + a.y * b.y;
            if (std::abs(turn) < 1e-9 && along > 0) continue;
            if (s.join == 1) { disc(c); continue; }
            const double k = turn > 0 ? -r : r;   // the outer side
            const Point u{c.x - a.y * k, c.y + a.x * k}, v{c.x - b.y * k, c.y + b.x * k};
            const double half = std::sqrt(std::max(0.0, (1 + along) / 2));   // sin of half the angle between them
            if (s.join == 0 && half > 1e-6 && 1 / half <= s.miter) {
                const Point mid{(u.x + v.x) / 2 - c.x, (u.y + v.y) / 2 - c.y};
                const double l = std::hypot(mid.x, mid.y), to = r / half;
                piece({c, u, {c.x + mid.x / l * to, c.y + mid.y / l * to}, v});
            } else piece({c, u, v});
        }
    };
    double total = 0;
    for (const double d : s.dash) total += d;
    for (const Line& l : path) {
        if (l.p.empty() || (l.p.size() == 1 && !l.closed)) continue;
        std::vector<Point> p;
        for (const Point& q : l.p) p.push_back(back(q.x, q.y));
        if (total <= 0) {
            run(p, l.closed);
            continue;
        }
        if (l.closed) p.push_back(p.front());
        std::size_t k = 0;
        double left = std::fmod(s.dash_at, total * 2);
        if (left < 0) left += total * 2;
        while (left >= s.dash[k % s.dash.size()]) left -= s.dash[k++ % s.dash.size()];
        left = s.dash[k % s.dash.size()] - left;
        std::vector<Point> piece_points{p[0]};
        int most = 100000;
        for (std::size_t i = 0; i + 1 < p.size(); ++i) {
            Point u = p[i];
            const Point v = p[i + 1];
            for (double len = std::hypot(v.x - u.x, v.y - u.y); len > 0 && most-- > 0;) {
                const double go = std::min(left, len), f = go / len;
                u = {u.x + (v.x - u.x) * f, u.y + (v.y - u.y) * f};
                len -= go;
                left -= go;
                if (k % 2 == 0) piece_points.push_back(u);
                if (left <= 1e-9) {
                    if (k % 2 == 0) run(piece_points, false);
                    piece_points.assign(1, u);
                    left = std::max(1e-6, s.dash[++k % s.dash.size()]);
                }
            }
        }
        if (k % 2 == 0 && piece_points.size() > 1) run(piece_points, false);
    }
    return out;
}

// ── colour ──────────────────────────────────────────────────────────────

[[nodiscard]] std::array<float, 4> premul(const std::array<float, 4>& c, float alpha) {
    const float a = c[3] * alpha;
    return {c[0] * a, c[1] * a, c[2] * a, a};
}

/// `pic` at u, v (in its pixels), premultiplied, 0 to 1.
[[nodiscard]] std::array<float, 4> sample(const Picture& pic, double u, double v, bool smooth) {
    std::array<float, 4> out{};
    const auto get = [&](int x, int y) {
        x = std::clamp(x, 0, pic.w - 1);
        y = std::clamp(y, 0, pic.h - 1);
        return &pic.px[(static_cast<std::size_t>(y) * static_cast<std::size_t>(pic.w) + static_cast<std::size_t>(x)) * 4];
    };
    if (!smooth) {
        const std::uint8_t* p = get(static_cast<int>(std::floor(u)), static_cast<int>(std::floor(v)));
        for (std::size_t i = 0; i < 4; ++i) out[i] = static_cast<float>(p[i]) / 255;
        return out;
    }
    u -= 0.5;
    v -= 0.5;
    const double fu = std::floor(u), fv = std::floor(v);
    const int x = static_cast<int>(fu), y = static_cast<int>(fv);
    const float tx = static_cast<float>(u - fu), ty = static_cast<float>(v - fv);
    const std::uint8_t *a = get(x, y), *b = get(x + 1, y), *c = get(x, y + 1), *d = get(x + 1, y + 1);
    for (std::size_t i = 0; i < 4; ++i)
        out[i] = ((static_cast<float>(a[i]) * (1 - tx) + static_cast<float>(b[i]) * tx) * (1 - ty) + (static_cast<float>(c[i]) * (1 - tx) + static_cast<float>(d[i]) * tx) * ty) / 255;
    return out;
}

[[nodiscard]] std::array<float, 4> stop_at(const Paint& p, double t) {
    const auto& s = p.stops;
    if (s.empty()) return {};
    if (t <= s.front().first) return s.front().second;
    for (std::size_t i = 1; i < s.size(); ++i)
        if (t < s[i].first) {
            const auto k = static_cast<float>((t - s[i - 1].first) / std::max(1e-9, s[i].first - s[i - 1].first));
            std::array<float, 4> c{};
            for (std::size_t j = 0; j < 4; ++j) c[j] = s[i - 1].second[j] * (1 - k) + s[i].second[j] * k;
            return c;
        }
    return s.back().second;
}

/// The paint at a place in user space, premultiplied.
[[nodiscard]] std::array<float, 4> paint_at(const Paint& p, Point q, float alpha, bool smooth) {
    switch (p.kind) {
        case Paint::Kind::solid: return premul(p.colour, alpha);
        case Paint::Kind::linear: {
            const double dx = p.at[2] - p.at[0], dy = p.at[3] - p.at[1], l = dx * dx + dy * dy;
            return l == 0 ? std::array<float, 4>{} : premul(stop_at(p, ((q.x - p.at[0]) * dx + (q.y - p.at[1]) * dy) / l), alpha);
        }
        case Paint::Kind::radial: {   // the last of the circles between the two that q is on
            const double x0 = p.at[0], y0 = p.at[1], r0 = p.at[2], dx = p.at[3] - x0, dy = p.at[4] - y0, dr = p.at[5] - r0;
            const double a = dx * dx + dy * dy - dr * dr, px = q.x - x0, py = q.y - y0, b = px * dx + py * dy + r0 * dr, c = px * px + py * py - r0 * r0;
            double t = 0;
            if (std::abs(a) < 1e-9) {
                if (std::abs(b) < 1e-12) return {};
                t = c / (2 * b);
                if (r0 + t * dr < 0) return {};
            } else {
                const double disc = b * b - a * c;
                if (disc < 0) return {};
                const double root = std::sqrt(disc), hi = std::max((b + root) / a, (b - root) / a), lo = std::min((b + root) / a, (b - root) / a);
                if (r0 + hi * dr >= 0) t = hi;
                else if (r0 + lo * dr >= 0) t = lo;
                else return {};
            }
            return premul(stop_at(p, t), alpha);
        }
        case Paint::Kind::conic: {
            const double t = (std::atan2(q.y - p.at[2], q.x - p.at[1]) - p.at[0]) / (2 * kPi);
            return premul(stop_at(p, t - std::floor(t)), alpha);
        }
        case Paint::Kind::pattern: {
            if (!p.tile || p.tile->w == 0 || p.tile->h == 0) return {};
            const double w = p.tile->w, h = p.tile->h;
            if ((!p.rx && (q.x < 0 || q.x >= w)) || (!p.ry && (q.y < 0 || q.y >= h))) return {};
            auto c = sample(*p.tile, q.x - std::floor(q.x / w) * w, q.y - std::floor(q.y / h) * h, smooth);
            for (float& v : c) v *= alpha;
            return c;
        }
    }
    return {};
}

/// Porter-Duff and the blend modes, in the order web-canvas.el names them.
[[nodiscard]] std::array<float, 4> blend(int op, const std::array<float, 4>& s, const std::array<float, 4>& d) {
    const float sa = s[3], da = d[3];
    const auto duff = [&](float fs, float fd) {
        std::array<float, 4> r{};
        for (std::size_t i = 0; i < 4; ++i) r[i] = std::min(1.0f, s[i] * fs + d[i] * fd);
        return r;
    };
    switch (op) {
        case 0: return duff(1, 1 - sa);
        case 1: return duff(da, 0);
        case 2: return duff(1 - da, 0);
        case 3: return duff(da, 1 - sa);
        case 4: return duff(1 - da, 1);
        case 5: return duff(0, sa);
        case 6: return duff(0, 1 - sa);
        case 7: return duff(1 - da, sa);
        case 8: return duff(1, 1);
        case 9: return duff(1, 0);
        case 10: return duff(1 - da, 1 - sa);
        default: break;
    }
    std::array<float, 4> r{};
    r[3] = sa + da - sa * da;
    for (std::size_t i = 0; i < 3; ++i) {
        const float cs = sa > 0 ? s[i] / sa : 0, cd = da > 0 ? d[i] / da : 0;
        const auto hard = [](float a, float b) { return a <= 0.5f ? 2 * a * b : 1 - 2 * (1 - a) * (1 - b); };
        float b = cs;
        switch (op) {
            case 11: b = cs * cd; break;
            case 12: b = cs + cd - cs * cd; break;
            case 13: b = hard(cd, cs); break;
            case 14: b = std::min(cs, cd); break;
            case 15: b = std::max(cs, cd); break;
            case 16: b = cd <= 0 ? 0 : cs >= 1 ? 1 : std::min(1.0f, cd / (1 - cs)); break;
            case 17: b = cd >= 1 ? 1 : cs <= 0 ? 0 : 1 - std::min(1.0f, (1 - cd) / cs); break;
            case 18: b = hard(cs, cd); break;
            case 19: {
                const float g = cd <= 0.25f ? ((16 * cd - 12) * cd + 4) * cd : std::sqrt(cd);
                b = cs <= 0.5f ? cd - (1 - 2 * cs) * cd * (1 - cd) : cd + (2 * cs - 1) * (g - cd);
                break;
            }
            case 20: b = std::abs(cs - cd); break;
            case 21: b = cs + cd - 2 * cs * cd; break;
            default: break;
        }
        r[i] = s[i] * (1 - da) + d[i] * (1 - sa) + sa * da * b;
    }
    return r;
}
/// Does operator `op` change what is outside of the shape?
[[nodiscard]] bool far_reaching(int op) { return op == 1 || op == 2 || op == 5 || op == 7 || op == 9; }

/// Put `colour(x, y)` (premultiplied) where `m` says, in the clip.
template <class F>
void compose(Canvas& c, const Mask& m, int op, F&& colour) {
    const Clip& k = c.s.clip;
    const bool far = far_reaching(op);
    const int x0 = far ? k.x0 : std::max(m.x, k.x0), x1 = far ? k.x1 : std::min(m.x + m.w, k.x1);
    const int y0 = far ? k.y0 : std::max(m.y, k.y0), y1 = far ? k.y1 : std::min(m.y + m.h, k.y1);
    const auto W = static_cast<std::size_t>(c.pic.w);
    for (int y = y0; y < y1; ++y) {
        const bool in_row = y >= m.y && y < m.y + m.h;
        std::uint8_t* d = &c.pic.px[(static_cast<std::size_t>(y) * W + static_cast<std::size_t>(x0)) * 4];
        for (int x = x0; x < x1; ++x, d += 4) {
            const int cov = in_row && x >= m.x && x < m.x + m.w ? m.a[static_cast<std::size_t>(y - m.y) * static_cast<std::size_t>(m.w) + static_cast<std::size_t>(x - m.x)] : 0;
            if (cov == 0 && !far) continue;
            const int held = k.mask ? (*k.mask)[static_cast<std::size_t>(y) * W + static_cast<std::size_t>(x)] : 255;
            if (held == 0) continue;
            std::array<float, 4> s = cov != 0 ? colour(x, y) : std::array<float, 4>{};
            const float f = static_cast<float>(cov) / 255, h = static_cast<float>(held) / 255;
            for (float& v : s) v *= far ? f : f * h;
            const std::array<float, 4> was{static_cast<float>(d[0]) / 255, static_cast<float>(d[1]) / 255, static_cast<float>(d[2]) / 255, static_cast<float>(d[3]) / 255};
            std::array<float, 4> r = blend(op, s, was);
            if (far)
                for (std::size_t i = 0; i < 4; ++i) r[i] = was[i] + (r[i] - was[i]) * h;
            for (std::size_t i = 0; i < 4; ++i) d[i] = static_cast<std::uint8_t>(std::clamp(r[i], 0.0f, 1.0f) * 255 + 0.5f);
        }
    }
}

/// The shadow of what `m` covers, drawn under it.
void shadow(Canvas& c, const Mask& m, float alpha) {
    const State& s = c.s;
    if (s.shadow[3] <= 0 || (s.blur <= 0 && s.sx == 0 && s.sy == 0) || m.a.empty()) return;
    const int r = static_cast<int>(std::ceil(std::min(s.blur, 200.0) * 1.5));
    Mask b;
    b.x = m.x - r;
    b.y = m.y - r;
    b.w = m.w + 2 * r;
    b.h = m.h + 2 * r;
    std::vector<float> v(static_cast<std::size_t>(b.w) * static_cast<std::size_t>(b.h)), t(v.size());
    const auto at_ = [&](int x, int y) { return static_cast<std::size_t>(y) * static_cast<std::size_t>(b.w) + static_cast<std::size_t>(x); };
    for (int y = 0; y < m.h; ++y)
        for (int x = 0; x < m.w; ++x) v[at_(x + r, y + r)] = m.a[static_cast<std::size_t>(y) * static_cast<std::size_t>(m.w) + static_cast<std::size_t>(x)];
    // three box blurs are a bell curve to the eye; its deviation is half the blur
    const int box = std::max(0, static_cast<int>(std::lround((std::sqrt(4 * (s.blur / 2) * (s.blur / 2) + 1) - 1) / 2)));
    if (box > 0)
        for (int pass = 0; pass < 6; ++pass) {
            const bool across = pass % 2 == 0;
            const int n = across ? b.w : b.h, lines = across ? b.h : b.w;
            for (int l = 0; l < lines; ++l) {
                const auto idx = [&](int i) { return across ? at_(i, l) : at_(l, i); };
                float sum = 0;
                for (int i = 0; i < std::min(box, n); ++i) sum += v[idx(i)];
                for (int i = 0; i < n; ++i) {
                    if (i + box < n) sum += v[idx(i + box)];
                    if (i - box - 1 >= 0) sum -= v[idx(i - box - 1)];
                    t[idx(i)] = sum / static_cast<float>(2 * box + 1);
                }
            }
            v.swap(t);
        }
    b.a.resize(v.size());
    for (std::size_t i = 0; i < v.size(); ++i) b.a[i] = static_cast<std::uint8_t>(std::clamp(v[i] + 0.5f, 0.0f, 255.0f));
    b.x += static_cast<int>(std::lround(s.sx));
    b.y += static_cast<int>(std::lround(s.sy));
    const auto ink = premul(s.shadow, alpha);
    compose(c, b, s.op, [&](int, int) { return ink; });
}

void put(Canvas& c, const Mask& m, const Paint& p) {
    if (m.a.empty() && !far_reaching(c.s.op)) return;
    const auto alpha = static_cast<float>(c.s.alpha);
    shadow(c, m, p.kind == Paint::Kind::solid ? p.colour[3] * alpha : alpha);
    if (p.kind == Paint::Kind::solid) {
        const auto ink = premul(p.colour, alpha);
        if (c.s.op == 0 && ink[3] >= 1 && !c.s.clip.mask) {   // the usual: a whole colour over what is there
            const std::array<std::uint8_t, 4> v{static_cast<std::uint8_t>(ink[0] * 255 + 0.5f), static_cast<std::uint8_t>(ink[1] * 255 + 0.5f), static_cast<std::uint8_t>(ink[2] * 255 + 0.5f), 255};
            for (int y = 0; y < m.h; ++y) {
                const std::uint8_t* a = &m.a[static_cast<std::size_t>(y) * static_cast<std::size_t>(m.w)];
                std::uint8_t* d = &c.pic.px[(static_cast<std::size_t>(m.y + y) * static_cast<std::size_t>(c.pic.w) + static_cast<std::size_t>(m.x)) * 4];
                for (int x = 0; x < m.w; ++x, d += 4) {
                    if (a[x] == 255) std::ranges::copy(v, d);
                    else if (a[x] != 0)
                        for (std::size_t i = 0; i < 4; ++i) d[i] = static_cast<std::uint8_t>((v[i] * a[x] + d[i] * (255 - a[x]) + 127) / 255);
                }
            }
            return;
        }
        compose(c, m, c.s.op, [&](int, int) { return ink; });
        return;
    }
    const Matrix back = c.s.m.inverse();
    compose(c, m, c.s.op, [&](int x, int y) { return paint_at(p, back(x + 0.5, y + 0.5), alpha, c.s.smooth); });
}

// ── pictures ────────────────────────────────────────────────────────────

[[nodiscard]] std::shared_ptr<const Picture> picture_of(const std::string& what) {
    if (what.starts_with("canvas ")) {
        const auto it = g_canvases.find(std::atoi(what.c_str() + 7));
        return it == g_canvases.end() ? nullptr : std::make_shared<const Picture>(it->second.pic);
    }
    const auto cut = what.find(' ');
    if (cut == std::string::npos) return nullptr;
    if (const auto it = g_pictures.find(what); it != g_pictures.end()) return it->second;
    eemacs::core::ImageSpec spec;
    spec.type = what.substr(0, cut);
    spec.file = what.substr(cut + 1);
    auto img = decode_image(spec, 0, 0);
    auto pic = std::make_shared<Picture>();
    if (img.valid()) {
        pic->w = img.width;
        pic->h = img.height;
        pic->px = std::move(img.rgba);
        for (std::size_t i = 0; i < pic->px.size(); i += 4)
            for (std::size_t j = 0; j < 3; ++j) pic->px[i + j] = static_cast<std::uint8_t>((pic->px[i + j] * pic->px[i + 3] + 127) / 255);
    }
    if (g_pictures.size() > 64) g_pictures.clear();
    g_pictures[what] = pic;
    return pic;
}

void draw_picture(Canvas& c, const Picture& whole, double sx, double sy, double sw, double sh, double dx, double dy, double dw, double dh) {
    if (whole.w == 0 || whole.h == 0 || sw == 0 || sh == 0 || dw == 0 || dh == 0) return;
    if (sw < 0) { sx += sw; sw = -sw; }
    if (sh < 0) { sy += sh; sh = -sh; }
    const Matrix to = c.s.m * Matrix{dw / sw, 0, 0, dh / sh, dx, dy};   // from the part's own pixels
    // much smaller than it is: halved first, or bits of it would be missed
    Picture small;
    const Picture* from = &whole;
    double k = 1;
    for (double step = 1 / std::max(1e-6, to.scale()); c.s.smooth && step > 1.5 && from->w > 1 && from->h > 1; step /= 2, k *= 2) {
        Picture half;
        half.w = (from->w + 1) / 2;
        half.h = (from->h + 1) / 2;
        half.px.resize(static_cast<std::size_t>(half.w) * static_cast<std::size_t>(half.h) * 4);
        for (int y = 0; y < half.h; ++y)
            for (int x = 0; x < half.w; ++x)
                for (std::size_t i = 0; i < 4; ++i) {
                    int sum = 0;
                    for (const auto& [ox, oy] : {std::pair{0, 0}, {1, 0}, {0, 1}, {1, 1}})
                        sum += from->px[(static_cast<std::size_t>(std::min(2 * y + oy, from->h - 1)) * static_cast<std::size_t>(from->w) + static_cast<std::size_t>(std::min(2 * x + ox, from->w - 1))) * 4 + i];
                    half.px[(static_cast<std::size_t>(y) * static_cast<std::size_t>(half.w) + static_cast<std::size_t>(x)) * 4 + i] = static_cast<std::uint8_t>((sum + 2) / 4);
                }
        small = std::move(half);
        from = &small;
    }
    Mask m;
    if (c.s.m.upright()) {
        const Point p = to(0, 0), q = to(sw, sh);
        m = cover_box(c.s.clip, p.x, p.y, q.x, q.y);
    } else {
        Edges e;
        add_polygon(e, {to(0, 0), to(sw, 0), to(sw, sh), to(0, sh)});
        m = cover(c, e, false);
    }
    const Matrix back = to.inverse();
    const auto alpha = static_cast<float>(c.s.alpha);
    const auto colour = [&](int x, int y) {
        const Point p = back(x + 0.5, y + 0.5);
        const double u = sx + std::clamp(p.x, 0.0, sw), v = sy + std::clamp(p.y, 0.0, sh);
        if (u < 0 || v < 0 || u > whole.w || v > whole.h) return std::array<float, 4>{};
        auto s = sample(*from, u / k, v / k, c.s.smooth);
        for (float& f : s) f *= alpha;
        return s;
    };
    if (c.s.shadow[3] > 0 && (c.s.blur > 0 || c.s.sx != 0 || c.s.sy != 0)) {
        Mask shape = m;
        for (int y = 0; y < m.h; ++y)
            for (int x = 0; x < m.w; ++x) {
                std::uint8_t& a = shape.a[static_cast<std::size_t>(y) * static_cast<std::size_t>(m.w) + static_cast<std::size_t>(x)];
                a = static_cast<std::uint8_t>(static_cast<float>(a) * colour(m.x + x, m.y + y)[3]);
            }
        shadow(c, shape, 1);
    }
    compose(c, m, c.s.op, colour);
}

// ── text ────────────────────────────────────────────────────────────────

void draw_text(Canvas& c, const std::string& text, double x, double y, double most, bool stroked) {
    const WebText t = web_text(c.s.family);
    if (!t.stack || c.s.size <= 0) return;
    const State& s = c.s;
    mayag::TextStyle st;
    st.family = t.face;
    st.size = static_cast<float>(s.size);
    st.weight = static_cast<mayag::FontWeight>(std::clamp(s.weight, 100, 900));
    st.italic = s.italic;
    st.letter_spacing = static_cast<float>(s.spacing);
    const auto params = mayag::typo::detail::shape_params_of(st);
    const auto run = t.stack->shaped(text, params);
    const double width = static_cast<double>(run->width);
    const double squeeze = most > 0 && width > most ? most / width : 1;
    if (s.align == 1) x -= width * squeeze / 2;
    else if (s.align == 2) x -= width * squeeze;
    const auto fm = t.stack->metrics(static_cast<float>(s.size), t.face);
    const double all = static_cast<double>(fm.ascent + fm.descent), em = all > 0 ? s.size / all : 1;
    const double up = static_cast<double>(fm.ascent) * em, down = static_cast<double>(fm.descent) * em;   // the em square, around the baseline
    switch (s.baseline) {
        case 1: y += up; break;
        case 2: y += (up - down) / 2; break;
        case 3: y -= down; break;
        case 4: y += 0.8 * static_cast<double>(fm.ascent); break;
        default: break;
    }
    const Matrix place = s.m * Matrix{squeeze, 0, 0, 1, x, y};
    Edges e;
    Path lines;
    double pen = 0;
    for (const auto& g : run->glyphs) {
        const double gx = pen + static_cast<double>(g.offset.x), gy = static_cast<double>(g.offset.y);
        pen += static_cast<double>(g.advance);
        const auto face = t.stack->instance_for(g.face_index, params.weight, {params.axes.data(), params.axis_count}, params.italic);
        const double px = s.size * std::max(0.01, s.m.scale());
        mayag::typo::ColorBitmap cb;
        if (face->has_colr(g.glyph_id)) cb = face->render_colr(g.glyph_id, static_cast<float>(px), mayag::typo::colr::Rgba{0, 0, 0, 255});
        else if (face->is_color()) cb = mayag::typo::color_bitmap_for(face->file(), g.glyph_id, static_cast<int>(std::ceil(px)));
        if (cb.valid()) {
            Picture pic{cb.width, cb.height, std::move(cb.rgba)};
            for (std::size_t i = 0; i < pic.px.size(); i += 4)
                for (std::size_t j = 0; j < 3; ++j) pic.px[i + j] = static_cast<std::uint8_t>((pic.px[i + j] * pic.px[i + 3] + 127) / 255);
            const double k = cb.ppem > 0 ? s.size / cb.ppem : 1 / std::max(0.01, s.m.scale());
            draw_picture(c, pic, 0, 0, pic.w, pic.h, x + (gx + static_cast<double>(cb.bearing_x) * k) * squeeze, y + gy - static_cast<double>(cb.bearing_y) * k, pic.w * k * squeeze, pic.h * k);
            continue;
        }
        const auto outline = face->outline(g.glyph_id);
        if (outline.empty()) continue;
        const double u = static_cast<double>(face->scale_for(st.size));
        const double lean = s.italic && !face->has_slant_axis() && !face->is_italic() ? 0.2125 : 0;
        const Matrix m = place * Matrix{u, 0, lean * u, -u, gx, gy};
        const mayag::Affine xf{static_cast<float>(m.a), static_cast<float>(m.b), static_cast<float>(m.c), static_cast<float>(m.d), static_cast<float>(m.e), static_cast<float>(m.f)};
        Edges own;
        mayag::typo::flatten(outline, xf, 0.05f, own);
        const bool bold = s.weight >= 600 && !face->can_reach_weight(static_cast<float>(s.weight));
        if (stroked || bold) {   // the outline as lines, to be drawn along
            Line l;
            const auto end = [&] {
                l.closed = true;
                if (l.p.size() > 1) lines.push_back(std::move(l));
                l = {};
            };
            for (const auto& [p, q] : own) {
                if (l.p.empty() || std::abs(l.p.back().x - static_cast<double>(p.x)) + std::abs(l.p.back().y - static_cast<double>(p.y)) > 1e-3) {
                    end();
                    l.p.push_back({static_cast<double>(p.x), static_cast<double>(p.y)});
                }
                l.p.push_back({static_cast<double>(q.x), static_cast<double>(q.y)});
            }
            end();
        }
        e.insert(e.end(), own.begin(), own.end());
    }
    if (stroked) {
        put(c, cover(c, stroke_edges(s, lines), false), s.stroke);
        return;
    }
    Mask m = cover(c, e, false);
    if (!lines.empty()) {   // a face with no bold of its own is made heavier
        State thick = s;
        thick.width = s.size * 0.03;
        thick.dash.clear();
        const Mask more = cover(c, stroke_edges(thick, lines), false);
        Mask both;
        both.x = std::min(m.x, more.x);
        both.y = std::min(m.y, more.y);
        both.w = std::max(m.x + m.w, more.x + more.w) - both.x;
        both.h = std::max(m.y + m.h, more.y + more.h) - both.y;
        both.a.assign(static_cast<std::size_t>(std::max(0, both.w)) * static_cast<std::size_t>(std::max(0, both.h)), 0);
        for (const Mask* one : {&std::as_const(m), &more})
            for (int yy = 0; yy < one->h; ++yy)
                for (int xx = 0; xx < one->w; ++xx) {
                    std::uint8_t& a = both.a[static_cast<std::size_t>(one->y + yy - both.y) * static_cast<std::size_t>(both.w) + static_cast<std::size_t>(one->x + xx - both.x)];
                    a = std::max(a, one->a[static_cast<std::size_t>(yy) * static_cast<std::size_t>(one->w) + static_cast<std::size_t>(xx)]);
                }
        m = std::move(both);
    }
    put(c, m, s.fill);
}

// ── paths ───────────────────────────────────────────────────────────────

void to_point(Canvas& c, Point user, bool fresh) {
    const Point p = c.s.m(user.x, user.y);
    if (fresh || c.path.empty()) c.path.push_back({{p}, false});
    else if (c.path.back().closed) c.path.push_back({{c.path.back().p.front(), p}, false});
    else c.path.back().p.push_back(p);
}
[[nodiscard]] Point here(const Canvas& c) {
    if (c.path.empty()) return {};
    const Line& l = c.path.back();
    const Point p = l.closed ? l.p.front() : l.p.back();
    return c.s.m.inverse()(p.x, p.y);
}
void curve(Canvas& c, Point b, Point d, Point e) {
    const Point a = here(c);
    const double len = (std::hypot(b.x - a.x, b.y - a.y) + std::hypot(d.x - b.x, d.y - b.y) + std::hypot(e.x - d.x, e.y - d.y)) * c.s.m.scale();
    const int n = std::clamp(static_cast<int>(std::sqrt(len) * 2), 4, 300);
    for (int i = 1; i <= n; ++i) {
        const double t = static_cast<double>(i) / n, u = 1 - t;
        to_point(c, {u * u * u * a.x + 3 * u * u * t * b.x + 3 * u * t * t * d.x + t * t * t * e.x, u * u * u * a.y + 3 * u * u * t * b.y + 3 * u * t * t * d.y + t * t * t * e.y}, false);
    }
}
void arc(Canvas& c, double x, double y, double rx, double ry, double turn, double from, double to, bool back) {
    double sweep = to - from;
    if (!back && sweep >= 2 * kPi) sweep = 2 * kPi;
    else if (back && sweep <= -2 * kPi) sweep = -2 * kPi;
    else {
        sweep = std::fmod(sweep, 2 * kPi);
        if (!back && sweep < 0) sweep += 2 * kPi;
        if (back && sweep > 0) sweep -= 2 * kPi;
    }
    const int n = std::clamp(static_cast<int>(std::ceil(std::sqrt(std::max(rx, ry) * c.s.m.scale() + 1) * std::abs(sweep) * 1.6)), 1, 720);
    const double ct = std::cos(turn), st = std::sin(turn);
    for (int i = 0; i <= n; ++i) {
        const double a = from + sweep * i / n, px = rx * std::cos(a), py = ry * std::sin(a);
        to_point(c, {x + px * ct - py * st, y + px * st + py * ct}, false);
    }
}
void arc_to(Canvas& c, Point p1, Point p2, double r) {
    if (c.path.empty()) to_point(c, p1, true);
    const Point p0 = here(c);
    const double ax = p0.x - p1.x, ay = p0.y - p1.y, bx = p2.x - p1.x, by = p2.y - p1.y, la = std::hypot(ax, ay), lb = std::hypot(bx, by), cross = ax * by - ay * bx;
    if (la < 1e-9 || lb < 1e-9 || std::abs(cross) < 1e-9 * la * lb || r <= 0) {
        to_point(c, p1, false);
        return;
    }
    const double angle = std::acos(std::clamp((ax * bx + ay * by) / (la * lb), -1.0, 1.0)), away = r / std::tan(angle / 2);
    const Point t1{p1.x + ax / la * away, p1.y + ay / la * away}, t2{p1.x + bx / lb * away, p1.y + by / lb * away};
    const double k = cross > 0 ? -1 : 1;
    const Point mid{t1.x + ay / la * r * k, t1.y - ax / la * r * k};
    to_point(c, t1, false);
    arc(c, mid.x, mid.y, r, r, 0, std::atan2(t1.y - mid.y, t1.x - mid.x), std::atan2(t2.y - mid.y, t2.x - mid.x), cross > 0);
}
void rect(Canvas& c, double x, double y, double w, double h) {
    to_point(c, {x, y}, true);
    to_point(c, {x + w, y}, false);
    to_point(c, {x + w, y + h}, false);
    to_point(c, {x, y + h}, false);
    c.path.back().closed = true;
}

void clip(Canvas& c, bool even_odd) {
    Clip& k = c.s.clip;
    // a box of whole pixels is only a smaller box
    if (c.path.size() == 1 && c.path[0].p.size() == 4) {
        const auto& p = c.path[0].p;
        const auto whole = [](double v) { return std::abs(v - std::round(v)) < 1e-3; };
        if (std::ranges::all_of(p, [&](const Point& q) { return whole(q.x) && whole(q.y); }) && std::abs(p[0].x - p[3].x) < 1e-6 && std::abs(p[1].x - p[2].x) < 1e-6 &&
            std::abs(p[0].y - p[1].y) < 1e-6 && std::abs(p[2].y - p[3].y) < 1e-6) {
            const auto in = [](double v) { return static_cast<int>(std::clamp(std::round(v), -1e6, 1e6)); };
            k.x0 = std::max(k.x0, in(std::min(p[0].x, p[1].x)));
            k.x1 = std::max(k.x0, std::min(k.x1, in(std::max(p[0].x, p[1].x))));
            k.y0 = std::max(k.y0, in(std::min(p[0].y, p[2].y)));
            k.y1 = std::max(k.y0, std::min(k.y1, in(std::max(p[0].y, p[2].y))));
            return;
        }
    }
    const Mask m = cover(c, edges_of(c.path), even_odd);
    const auto W = static_cast<std::size_t>(c.pic.w);
    auto made = std::make_shared<Bytes>(W * static_cast<std::size_t>(c.pic.h), std::uint8_t{0});
    for (int y = 0; y < m.h; ++y)
        for (int x = 0; x < m.w; ++x) {
            const std::size_t i = static_cast<std::size_t>(m.y + y) * W + static_cast<std::size_t>(m.x + x);
            const int a = m.a[static_cast<std::size_t>(y) * static_cast<std::size_t>(m.w) + static_cast<std::size_t>(x)];
            (*made)[i] = static_cast<std::uint8_t>(k.mask ? a * (*k.mask)[i] / 255 : a);
        }
    k = {m.x, m.y, m.x + m.w, m.y + m.h, std::move(made)};
}

/// (KIND, places..., COLOUR AT, ...) → a gradient.
[[nodiscard]] Paint gradient(const std::vector<double>& n) {
    Paint p;
    const int kind = static_cast<int>(n[0]);
    p.kind = kind == 0 ? Paint::Kind::linear : kind == 1 ? Paint::Kind::radial : Paint::Kind::conic;
    const std::size_t places = kind == 0 ? 4 : kind == 1 ? 6 : 3;
    for (std::size_t i = 0; i < places && i + 1 < n.size(); ++i) p.at[i] = n[i + 1];
    for (std::size_t i = places + 1; i + 1 < n.size(); i += 2) p.stops.emplace_back(n[i + 1], colour_of(n[i]));
    std::ranges::stable_sort(p.stops, {}, &std::pair<double, std::array<float, 4>>::first);
    return p;
}

void run(Canvas& c, const CanvasOp& o) {
    State& s = c.s;
    const auto n = [&](std::size_t i) { return i < o.n.size() ? o.n[i] : 0.0; };
    switch (o.kind) {   // web-canvas.el numbers them
        case 0: resize(c, static_cast<int>(n(0)), static_cast<int>(n(1))); break;
        case 1: if (c.saved.size() < 1000) c.saved.push_back(s); break;
        case 2:
            if (!c.saved.empty()) {
                s = std::move(c.saved.back());
                c.saved.pop_back();
            }
            break;
        case 3: s.m = {n(0), n(1), n(2), n(3), n(4), n(5)}; break;
        case 5: c.path.clear(); break;
        case 6: if (!c.path.empty()) c.path.back().closed = true; break;
        case 7: to_point(c, {n(0), n(1)}, true); break;
        case 8: to_point(c, {n(0), n(1)}, false); break;
        case 9: {
            if (c.path.empty()) to_point(c, {n(0), n(1)}, true);
            const Point a = here(c), q{n(0), n(1)}, e{n(2), n(3)};
            curve(c, {a.x + (q.x - a.x) * 2 / 3, a.y + (q.y - a.y) * 2 / 3}, {e.x + (q.x - e.x) * 2 / 3, e.y + (q.y - e.y) * 2 / 3}, e);
            break;
        }
        case 10:
            if (c.path.empty()) to_point(c, {n(0), n(1)}, true);
            curve(c, {n(0), n(1)}, {n(2), n(3)}, {n(4), n(5)});
            break;
        case 12: arc_to(c, {n(0), n(1)}, {n(2), n(3)}, n(4)); break;
        case 13: arc(c, n(0), n(1), n(2), n(3), n(4), n(5), n(6), n(7) != 0); break;
        case 14: rect(c, n(0), n(1), n(2), n(3)); break;
        case 15: {
            const double x = n(0), y = n(1), w = n(2), h = n(3), a = n(4), b = n(5), d = n(6), e = n(7);
            to_point(c, {x + a, y}, true);
            arc(c, x + w - b, y + b, b, b, 0, -kPi / 2, 0, false);
            arc(c, x + w - d, y + h - d, d, d, 0, 0, kPi / 2, false);
            arc(c, x + e, y + h - e, e, e, 0, kPi / 2, kPi, false);
            arc(c, x + a, y + a, a, a, 0, kPi, 1.5 * kPi, false);
            c.path.back().closed = true;
            break;
        }
        case 16: put(c, cover(c, edges_of(c.path), n(0) != 0), s.fill); break;
        case 17: put(c, cover(c, stroke_edges(s, c.path), false), s.stroke); break;
        case 18: clip(c, n(0) != 0); break;
        case 19: case 21: {
            Mask m;
            if (s.m.upright()) {
                const Point p = s.m(n(0), n(1)), q = s.m(n(0) + n(2), n(1) + n(3));
                m = cover_box(s.clip, p.x, p.y, q.x, q.y);
            } else {
                Edges e;
                add_polygon(e, {s.m(n(0), n(1)), s.m(n(0) + n(2), n(1)), s.m(n(0) + n(2), n(1) + n(3)), s.m(n(0), n(1) + n(3))});
                m = cover(c, e, false);
            }
            if (o.kind == 19) put(c, m, s.fill);
            else compose(c, m, 6, [](int, int) { return std::array<float, 4>{0, 0, 0, 1}; });
            break;
        }
        case 20: {
            Path kept = std::exchange(c.path, {});
            rect(c, n(0), n(1), n(2), n(3));
            put(c, cover(c, stroke_edges(s, c.path), false), s.stroke);
            c.path = std::move(kept);
            break;
        }
        case 22: draw_text(c, o.text, n(0), n(1), n(2), false); break;
        case 23: draw_text(c, o.text, n(0), n(1), n(2), true); break;
        case 24:
            if (const auto pic = picture_of(o.text)) draw_picture(c, *pic, n(0), n(1), n(2), n(3), n(4), n(5), n(6), n(7));
            break;
        case 25: s.fill = {}; s.fill.colour = colour_of(n(0)); break;
        case 26: s.stroke = {}; s.stroke.colour = colour_of(n(0)); break;
        case 27: if (!o.n.empty()) s.fill = gradient(o.n); break;
        case 28: if (!o.n.empty()) s.stroke = gradient(o.n); break;
        case 29: s.width = n(0); break;
        case 30: s.cap = static_cast<int>(n(0)); break;
        case 31: s.join = static_cast<int>(n(0)); break;
        case 32: s.miter = n(0); break;
        case 33: s.dash = o.n; break;
        case 34: s.alpha = std::clamp(n(0), 0.0, 1.0); break;
        case 35: s.op = static_cast<int>(n(0)); break;
        case 36: s.size = n(0); s.weight = static_cast<int>(n(1)); s.italic = n(2) != 0; s.family = o.text; break;
        case 37: s.align = static_cast<int>(n(0)); break;
        case 38: s.baseline = static_cast<int>(n(0)); break;
        case 39: s.spacing = n(0); break;
        case 40: s.shadow = colour_of(n(0)); s.blur = std::max(0.0, n(1)); s.sx = n(2); s.sy = n(3); break;
        case 41: {   // X Y W H, RGBA not premultiplied; nothing of the state counts
            const int x0 = static_cast<int>(n(0)), y0 = static_cast<int>(n(1)), w = static_cast<int>(n(2)), h = static_cast<int>(n(3));
            if (w <= 0 || h <= 0 || o.text.size() < static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4) break;
            for (int y = std::max(0, -y0); y < h && y0 + y < c.pic.h; ++y)
                for (int x = std::max(0, -x0); x < w && x0 + x < c.pic.w; ++x) {
                    const auto* p = reinterpret_cast<const std::uint8_t*>(o.text.data()) + (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4;
                    std::uint8_t* d = &c.pic.px[(static_cast<std::size_t>(y0 + y) * static_cast<std::size_t>(c.pic.w) + static_cast<std::size_t>(x0 + x)) * 4];
                    for (std::size_t i = 0; i < 3; ++i) d[i] = static_cast<std::uint8_t>((p[i] * p[3] + 127) / 255);
                    d[3] = p[3];
                }
            break;
        }
        case 42: s.smooth = n(0) != 0; break;
        case 43: case 44: {   // a pattern: RX RY, of what the text names
            Paint p;
            p.kind = Paint::Kind::pattern;
            p.tile = picture_of(o.text);
            p.rx = n(0) != 0;
            p.ry = n(1) != 0;
            (o.kind == 43 ? s.fill : s.stroke) = std::move(p);
            break;
        }
        case 45: c.kept.push_back(std::exchange(c.path, {})); break;
        case 46:
            if (!c.kept.empty()) {
                c.path = std::move(c.kept.back());
                c.kept.pop_back();
            }
            break;
        case 47: s.dash_at = n(0); break;
        default: break;
    }
}

/// W by H pixels at X, Y, not premultiplied.
[[nodiscard]] Bytes straight(const Picture& p, int x0, int y0, int w, int h) {
    Bytes out(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 0);
    for (int y = std::max(0, -y0); y < h && y0 + y < p.h; ++y)
        for (int x = std::max(0, -x0); x < w && x0 + x < p.w; ++x) {
            const std::uint8_t* s = &p.px[(static_cast<std::size_t>(y0 + y) * static_cast<std::size_t>(p.w) + static_cast<std::size_t>(x0 + x)) * 4];
            std::uint8_t* d = &out[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4];
            if (s[3] == 0) continue;
            for (std::size_t i = 0; i < 3; ++i) d[i] = static_cast<std::uint8_t>(std::min(255, (s[i] * 255 + s[3] / 2) / s[3]));
            d[3] = s[3];
        }
    return out;
}

} // namespace

std::string web_canvas(int id, const std::vector<CanvasOp>& ops, const std::string& ask) {
    if (ask == "drop") {
        g_canvases.erase(id);
        return {};
    }
    Canvas& c = g_canvases[id];
    for (const CanvasOp& o : ops) run(c, o);
    if (ask.starts_with("file ")) {
        const Bytes px = straight(c.pic, 0, 0, c.pic.w, c.pic.h);
        std::ofstream f(ask.substr(5), std::ios::binary);
        f << c.pic.w << ' ' << c.pic.h << '\n';
        f.write(reinterpret_cast<const char*>(px.data()), static_cast<std::streamsize>(px.size()));
        return f ? "ok" : "";
    }
    if (ask == "png") {
        const Bytes png = mayag::imageio::encode_png(straight(c.pic, 0, 0, c.pic.w, c.pic.h), c.pic.w, c.pic.h);
        return {png.begin(), png.end()};
    }
    int x = 0, y = 0, w = 0, h = 0;
    if (std::sscanf(ask.c_str(), "read %d %d %d %d", &x, &y, &w, &h) == 4 && w > 0 && h > 0 && static_cast<long long>(w) * h <= kMostPixels) {
        const Bytes px = straight(c.pic, x, y, w, h);
        return {px.begin(), px.end()};
    }
    double u = 0, v = 0;
    int how = 0;
    if (std::sscanf(ask.c_str(), "hit %lf %lf %d", &u, &v, &how) == 3) {   // HOW: 0 fill, 1 even-odd, 2 stroke
        const Edges e = how == 2 ? stroke_edges(c.s, c.path) : edges_of(c.path);
        int turns = 0;
        for (const auto& [p, q] : e) {
            const double py = static_cast<double>(p.y), qy = static_cast<double>(q.y);
            if ((py <= v) == (qy <= v)) continue;
            if (static_cast<double>(p.x) + (v - py) / (qy - py) * static_cast<double>(q.x - p.x) > u) turns += py < qy ? 1 : -1;
        }
        return (how == 1 ? turns % 2 != 0 : turns != 0) ? "yes" : "";
    }
    return {};
}

} // namespace eemacs::app
