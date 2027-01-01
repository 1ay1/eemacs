#include <eemacs/core/sheet.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <numeric>
#include <thread>
#include <unordered_set>

#include <eemacs/core/display.hpp>

namespace eemacs::core {

namespace {

[[nodiscard]] std::string_view trimmed(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}
[[nodiscard]] bool digit(char c) noexcept { return c >= '0' && c <= '9'; }

/// The next cell of `s` from `i`, and `i` on what ends it. Quotes open only at
/// a cell's start: `5" pipe` is a size, not a cell that never ends.
[[nodiscard]] std::string_view next_cell(std::string_view s, std::size_t& i, char sep) noexcept {
    const std::size_t from = i;
    if (i < s.size() && s[i] == '"') {
        for (++i; i < s.size(); ++i) {
            const void* q = std::memchr(s.data() + i, '"', s.size() - i);
            if (q == nullptr) { i = s.size(); break; }
            i = static_cast<std::size_t>(static_cast<const char*>(q) - s.data());
            if (i + 1 < s.size() && s[i + 1] == '"') { ++i; continue; }
            ++i;
            break;
        }
    }
    const void* e = i < s.size() ? std::memchr(s.data() + i, sep, s.size() - i) : nullptr;
    i = e != nullptr ? static_cast<std::size_t>(static_cast<const char*>(e) - s.data()) : s.size();
    return s.substr(from, i - from);
}

constexpr std::size_t kLongestCell = 1 << 20;   // a quote that isn't closed by then never was one

/// The record that begins at `i`, whose quoted cells may hold line ends: where
/// it ends, its cells and its lines. nullopt when a quote is never closed.
struct Quoted { std::size_t end = 0, cells = 1; std::uint32_t lines = 1; };
[[nodiscard]] std::optional<Quoted> quoted_record(std::string_view t, std::size_t i, char sep) noexcept {
    Quoted q;
    for (bool start = true; i < t.size(); ++i) {
        if (start && t[i] == '"') {
            const std::size_t open = i;
            for (++i;; i += 2) {
                const void* e = i < t.size() ? std::memchr(t.data() + i, '"', std::min(t.size() - i, kLongestCell)) : nullptr;
                if (e == nullptr) return std::nullopt;
                const auto at = static_cast<std::size_t>(static_cast<const char*>(e) - t.data());
                q.lines += static_cast<std::uint32_t>(std::count(t.data() + i, t.data() + at, '\n'));
                i = at;
                if (i + 1 >= t.size() || t[i + 1] != '"') break;   // (a doubled one is a quote of the text)
            }
            if (i - open > kLongestCell) return std::nullopt;
            start = false;
            continue;
        }
        start = t[i] == sep;
        q.cells += start;
        if (t[i] == '\n') break;
    }
    q.end = std::min(i, t.size());
    return q;
}

/// Which separator cuts the first lines most evenly.
[[nodiscard]] char separator_of(std::string_view text) {
    std::vector<std::string_view> head;
    for (std::size_t i = 0; i < text.size() && head.size() < 20;) {
        const std::size_t e = std::min(text.find('\n', i), text.size());
        if (e > i) head.push_back(text.substr(i, std::min<std::size_t>(e - i, 20000)));
        i = e + 1;
    }
    char best = ',';
    double score = 0;
    for (const char sep : {',', '\t', ';', '|'}) {
        int first = -1, same = 0, all = 0;
        for (const std::string_view l : head) {
            int n = 0;
            for (std::size_t i = 0; i <= l.size(); ++i) (void)next_cell(l, i, sep), ++n;
            if (first < 0) first = n;
            same += n == first;
            ++all;
        }
        if (first < 2) continue;
        const double s = static_cast<double>(same) / std::max(all, 1) + std::min(first, 50) * 0.001;
        if (s > score) score = s, best = sep;
    }
    return best;
}

/// Eight letters as a number that sorts as they do, whatever their case: most
/// comparisons of a sort end there and never touch the text.
[[nodiscard]] std::uint64_t first_letters(std::string_view s) noexcept {
    std::uint64_t k = 0;
    for (std::size_t i = 0; i < 8; ++i) {
        unsigned char c = i < s.size() ? static_cast<unsigned char>(s[i]) : 0;
        if (c >= 'A' && c <= 'Z') c = static_cast<unsigned char>(c + 32);
        k = k << 8 | c;
    }
    return k;
}
[[nodiscard]] int letters_order(std::string_view a, std::string_view b) noexcept {
    const std::size_t n = std::min(a.size(), b.size());
    for (std::size_t i = 0; i < n; ++i) {
        auto x = static_cast<unsigned char>(a[i]), y = static_cast<unsigned char>(b[i]);
        if (x == y) continue;
        if (x >= 'A' && x <= 'Z') x = static_cast<unsigned char>(x + 32);
        if (y >= 'A' && y <= 'Z') y = static_cast<unsigned char>(y + 32);
        if (x != y) return x < y ? -1 : 1;
    }
    return a.size() == b.size() ? 0 : a.size() < b.size() ? -1 : 1;
}
/// A cell for comparing: without its quotes (doubled ones inside stay doubled, which sorts them no differently).
[[nodiscard]] std::string_view bare(std::string_view c) noexcept {
    c = trimmed(c);
    if (c.size() >= 2 && c.front() == '"' && c.back() == '"') c = c.substr(1, c.size() - 2);
    return c;
}

[[nodiscard]] std::string grouped(long long n) {
    std::string s = std::to_string(n);
    for (std::size_t i = s.size(); i > (s.front() == '-' ? 4u : 3u);) s.insert(i -= 3, ",");
    return s;
}

} // namespace

std::optional<double> cell_number(std::string_view s) noexcept {
    s = bare(s);
    bool minus = false;
    if (s.size() > 2 && s.front() == '(' && s.back() == ')') minus = true, s = s.substr(1, s.size() - 2);   // (as accounts write it)
    if (!s.empty() && (s.front() == '-' || s.front() == '+')) minus ^= s.front() == '-', s.remove_prefix(1);
    for (const std::string_view sign : {std::string_view("$"), std::string_view("€"), std::string_view("£"), std::string_view("¥"), std::string_view("₹")})
        if (s.starts_with(sign)) { s = trimmed(s.substr(sign.size())); break; }
    if (!s.empty() && s.front() == '-' && !minus) minus = true, s.remove_prefix(1);
    if (!s.empty() && s.back() == '%') s = trimmed(s.substr(0, s.size() - 1));
    if (s.empty() || s.size() > 40 || !(digit(s.front()) || (s.front() == '.' && s.size() > 1 && digit(s[1])))) return std::nullopt;
    char plain[48];
    std::size_t n = 0, commas = 0, since = 0;
    std::uint64_t whole = 0;
    int digits = 0, after = 0;
    bool dot = false, odd = false;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (digit(c)) {
            whole = whole * 10 + static_cast<std::uint64_t>(c - '0');
            ++digits, ++since;
            after += dot;
        } else if (c == ',' && !dot && !odd) {   // thousands: three digits after each but the first
            if (since == 0 || (commas == 0 ? since > 3 : since != 3)) return std::nullopt;
            ++commas, since = 0;
            continue;
        } else if (c == '.' && !dot && !odd) {
            if (commas != 0 && since != 3) return std::nullopt;
            dot = true;
        } else if ((c == 'e' || c == 'E') && !odd && digits > 0) odd = true;
        else if (!((c == '-' || c == '+') && odd && (s[i - 1] == 'e' || s[i - 1] == 'E'))) return std::nullopt;
        plain[n++] = c;
    }
    if (commas != 0 && !dot && since != 3) return std::nullopt;
    static constexpr double kTens[] = {1, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15};
    double v = 0;
    if (!odd && digits <= 15) v = static_cast<double>(whole) / kTens[after];   // (exact: both fit a double)
    else {
        plain[n] = 0;
        char* end = nullptr;
        v = std::strtod(plain, &end);
        if (end != plain + n || !std::isfinite(v)) return std::nullopt;
    }
    return minus ? -v : v;
}

std::string said_number(double v) {
    if (!std::isfinite(v)) return "—";
    if (std::abs(v) >= 1e15 || (v != 0 && std::abs(v) < 1e-4)) {
        char b[40];
        std::snprintf(b, sizeof b, "%.6g", v);
        return b;
    }
    char b[64];
    std::snprintf(b, sizeof b, "%.*f", std::abs(v) < 1 ? 4 : 2, std::abs(v));
    std::string s = b;
    const std::size_t dot = s.find('.');
    std::string tail = s.substr(dot);
    while (tail.back() == '0') tail.pop_back();
    if (tail == ".") tail.clear();
    const std::string whole = grouped(std::atoll(s.c_str()));
    return (v < 0 && (whole != "0" || !tail.empty()) ? "-" : "") + whole + tail;
}

// ── Sheet ───────────────────────────────────────────────────────────────

std::string_view Sheet::record(std::size_t i) const noexcept {
    const auto from = static_cast<std::size_t>(starts_[i]);
    std::size_t to = i + 1 < starts_.size() ? static_cast<std::size_t>(starts_[i + 1]) : text_.size();
    while (to > from && (text_[to - 1] == '\n' || text_[to - 1] == '\r')) --to;
    return std::string_view(text_).substr(from, to - from);
}

std::shared_ptr<const Sheet> Sheet::read(std::string text, char separator) {
    auto s = std::make_shared<Sheet>();
    if (text.starts_with("\xEF\xBB\xBF")) text.erase(0, 3);
    s->text_ = std::move(text);
    const std::string_view t = s->text_;
    // a first line "sep=;" says what is between the cells, and that names come next (spreadsheets write it, and so does src/office)
    const std::size_t said = t.starts_with("sep=") && t.size() > 5 ? (t[5] == '\n' ? 6 : t.substr(5, 2) == "\r\n" ? 7 : 0) : 0;
    if (said != 0) separator = t[4];
    s->separator_ = separator != 0 ? separator : separator_of(t);
    const char sep = s->separator_;

    const bool quoted = std::memchr(t.data(), '"', t.size()) != nullptr;
    std::size_t most = 1;
    std::uint32_t line = said != 0 ? 1 : 0;
    bool in_step = true;   // record i is line i
    s->starts_.reserve(t.size() / 64 + 1);
    const auto line_end = [&](std::size_t i) {
        const void* e = i < t.size() ? std::memchr(t.data() + i, '\n', t.size() - i) : nullptr;
        return e != nullptr ? static_cast<std::size_t>(static_cast<const char*>(e) - t.data()) : t.size();
    };
    for (std::size_t i = said; i < t.size();) {
        const std::size_t from = i;
        std::size_t e = line_end(i);
        std::uint32_t lines = 1;
        std::size_t cut = 0;
        if (quoted && e > i && std::memchr(t.data() + i, '"', e - i) != nullptr) {
            if (const auto q = quoted_record(t, from, sep)) e = q->end, lines = q->lines, cut = q->cells;
        }
        if (cut == 0) cut = 1 + static_cast<std::size_t>(std::count(t.data() + from, t.data() + e, sep));
        if (e > from && !(e == from + 1 && t[from] == '\r')) {   // (an empty line is no row)
            if (in_step && line != s->starts_.size()) {
                in_step = false;
                s->lines_.resize(s->starts_.size());
                std::iota(s->lines_.begin(), s->lines_.end(), 0u);
            }
            if (!in_step) s->lines_.push_back(line);
            s->starts_.push_back(from);
            most = std::max(most, cut);
        }
        line += lines;
        i = e + 1;
    }
    if (s->starts_.empty()) return s;

    // the header is a first row of names: a number in it makes it a row like any other
    std::vector<std::string_view> c;
    const auto count = std::min<std::size_t>(most, kMostColumns);
    s->cells(0, c);
    const bool names = said != 0 || (s->starts_.size() > 1 && std::ranges::none_of(c, [](std::string_view x) { return cell_number(x).has_value(); }) &&
                       std::ranges::any_of(c, [](std::string_view x) { return !bare(x).empty(); }));
    s->columns_.resize(count);
    for (std::size_t k = 0; k < count; ++k) {
        auto& col = s->columns_[k];
        if (names && k < c.size()) col.name = plain(c[k]);
        if (col.name.empty()) col.name = "Column " + std::to_string(k + 1);
        col.width = std::clamp(text_cells(col.name) + 2, 4, kWidest);   // (room for the sort's arrow)
    }
    s->first_ = names ? 1 : 0;

    // how wide, and whether numbers: the first rows, then some of all the others
    struct Seen { int filled = 0, numbers = 0; bool code = false; };   // code: "00123" is a name made of digits
    std::vector<Seen> seen(count);
    const auto rows = static_cast<std::size_t>(s->rows());
    const std::size_t step = rows > 1000 ? std::max<std::size_t>(1, (rows - 500) / 500) : 1;
    const std::size_t each = count > 200 ? 50 : 500;   // (a sheet of thousands of columns: fewer rows of it)
    for (std::size_t r = 0; r < rows; r += r < each ? 1 : count > 200 ? step * 10 : step) {
        s->cells(static_cast<int>(r), c);
        for (std::size_t k = 0; k < std::min(count, c.size()); ++k) {
            const std::string_view b = bare(c[k]);
            if (b.empty()) continue;
            auto& col = s->columns_[k];
            auto& at = seen[k];
            ++at.filled;
            at.numbers += cell_number(b).has_value();
            at.code |= b.size() > 1 && b[0] == '0' && digit(b[1]);
            if (col.width < kWidest) col.width = std::clamp(text_cells(b.substr(0, 400)), col.width, kWidest);
        }
    }
    for (std::size_t k = 0; k < count; ++k)
        s->columns_[k].number = seen[k].filled > 0 && !seen[k].code && seen[k].numbers * 20 >= seen[k].filled * 19;
    return s;
}

void Sheet::cells(int r, std::vector<std::string_view>& out) const {
    out.clear();
    const auto i = static_cast<std::size_t>(r + first_);
    if (r + first_ < 0 || i >= starts_.size()) return;
    const std::string_view s = record(i);
    for (std::size_t at = 0; at <= s.size() && out.size() < static_cast<std::size_t>(kMostColumns); ++at) out.push_back(next_cell(s, at, separator_));
}

std::string Sheet::plain(std::string_view c) {
    if (c.size() < 2 || c.front() != '"') return std::string(trimmed(c));
    std::string out;
    std::size_t i = 1;
    for (; i < c.size(); ++i) {
        if (c[i] == '"') {
            if (i + 1 < c.size() && c[i + 1] == '"') ++i;
            else { ++i; break; }
        }
        out += c[i];
    }
    if (i < c.size()) out += trimmed(c.substr(i));   // (more after its closing quote: shown, not lost)
    return out;
}

std::string Sheet::cell(int r, int c) const {
    std::vector<std::string_view> all;
    cells(r, all);
    return c >= 0 && static_cast<std::size_t>(c) < all.size() ? plain(all[static_cast<std::size_t>(c)]) : std::string();
}

int Sheet::line(int r) const noexcept {
    const auto i = static_cast<std::size_t>(std::max(0, r + first_));
    return i < lines_.size() ? static_cast<int>(lines_[i]) : static_cast<int>(i);
}

int Sheet::lines(int r) const noexcept {
    const auto i = static_cast<std::size_t>(std::max(0, r + first_));
    if (i >= starts_.size()) return 1;
    return 1 + static_cast<int>(std::ranges::count(record(i), '\n'));
}

int Sheet::row_at(int line_) const noexcept {
    if (rows() <= 0) return 0;
    int i = line_;
    if (!lines_.empty()) i = static_cast<int>(std::ranges::upper_bound(lines_, static_cast<std::uint32_t>(std::max(0, line_))) - lines_.begin()) - 1;
    return std::clamp(i - first_, 0, rows() - 1);
}

Sheet::Place Sheet::place(int r, int c) const {
    std::vector<std::string_view> all;
    cells(r, all);
    Place p{.line = line(r)};
    if (all.empty() || c < 0) return p;
    p.there = static_cast<std::size_t>(c) < all.size();
    const std::string_view whole = record(static_cast<std::size_t>(r + first_)), it = p.there ? all[static_cast<std::size_t>(c)] : whole.substr(whole.size());
    const auto letters = [](std::string_view s) { return static_cast<int>(std::ranges::count_if(s, [](char ch) { return (static_cast<unsigned char>(ch) & 0xC0) != 0x80; })); };
    p.col = letters(whole.substr(0, static_cast<std::size_t>(it.data() - whole.data())));   // (a line end before it counts as the character it is)
    p.length = letters(it);
    return p;
}

std::vector<std::uint32_t> Sheet::sorted(int c, bool down) const {
    struct Row { std::uint64_t letters = 0; double value = 0; std::uint32_t row = 0; std::uint32_t kind = 2; const char* at = nullptr; std::size_t size = 0; };   // kind: a number, words, empty
    const auto n = static_cast<std::size_t>(rows());
    std::vector<Row> all(n);
    std::vector<std::string_view> cells_;
    const bool number = c >= 0 && c < columns() && column(c).number;
    for (std::size_t r = 0; r < n; ++r) {
        Row& o = all[r];
        o.row = static_cast<std::uint32_t>(r);
        const std::string_view s = record(r + static_cast<std::size_t>(first_));
        std::size_t at = 0;
        std::string_view cell_;
        int k = 0;
        for (; at <= s.size(); ++at, ++k)
            if (const auto x = next_cell(s, at, separator_); k == c) { cell_ = bare(x); break; }
        if (cell_.empty()) continue;
        if (number)
            if (const auto v = cell_number(cell_)) { o.kind = 0; o.value = *v; continue; }
        o.kind = 1;
        o.letters = first_letters(cell_);
        o.at = cell_.data();
        o.size = cell_.size();
    }
    std::ranges::stable_sort(all, [down](const Row& a, const Row& b) {
        if (a.kind != b.kind) return a.kind == 2 || b.kind == 2 ? a.kind < b.kind : down ? a.kind > b.kind : a.kind < b.kind;
        if (a.kind == 2) return false;
        if (a.kind == 0) return down ? a.value > b.value : a.value < b.value;
        if (a.letters != b.letters) return down ? a.letters > b.letters : a.letters < b.letters;
        const int o = letters_order({a.at, a.size}, {b.at, b.size});
        return down ? o > 0 : o < 0;
    });
    std::vector<std::uint32_t> out(n);
    for (std::size_t i = 0; i < n; ++i) out[i] = all[i].row;
    return out;
}

Sheet::About Sheet::about(int c) const {
    About a;
    std::unordered_set<std::string_view> different;
    const bool number = c >= 0 && c < columns() && column(c).number;
    for (std::size_t r = static_cast<std::size_t>(first_); r < starts_.size(); ++r) {
        const std::string_view s = record(r);
        std::string_view cell_;
        int k = 0;
        for (std::size_t at = 0; at <= s.size(); ++at, ++k)
            if (const auto x = next_cell(s, at, separator_); k == c) { cell_ = bare(x); break; }
        if (cell_.empty()) { ++a.empty; continue; }
        ++a.values;
        if (!number) { different.insert(cell_); continue; }
        if (const auto v = cell_number(cell_)) {
            a.least = a.numbers == 0 ? *v : std::min(a.least, *v);
            a.most = a.numbers == 0 ? *v : std::max(a.most, *v);
            a.sum += *v;
            ++a.numbers;
        }
    }
    a.different = static_cast<int>(different.size());
    return a;
}

// ── SheetView ───────────────────────────────────────────────────────────

struct SheetView::Desk {
    std::mutex                                        mu;
    bool                                              reading = false, sorting = false, adding = false;
    std::optional<Document>                           of;
    std::shared_ptr<const Sheet>                      sheet;
    std::shared_ptr<const Sheet>                      order_sheet, about_sheet;   // which they are of
    std::shared_ptr<const std::vector<std::uint32_t>> order;
    int                                               order_by = -1, about_of = -1;
    bool                                              order_down = false;
    std::optional<Sheet::About>                       about;
};

namespace {
constexpr int kSmall = 20'000;   // rows, or lines: read at once, in less than a frame

[[nodiscard]] char separator_by(std::string_view name) noexcept {
    if (name.contains(".xls") || name.contains(".xlt") || name.contains(".ods") || name.contains(".ots")) return ',';   // (what src/office writes; a second one's buffer is "a.xlsx<2>")
    return name.ends_with(".tsv") || name.ends_with(".tab") || name.ends_with(".TSV") ? '\t' : '\0';
}
[[nodiscard]] bool small(const Document& d) noexcept {
    if (d.line_count() > kSmall) return false;
    std::size_t n = 0;
    for (int i = 0; i < d.line_count(); ++i) n += d.line(i).size();
    return n < 2'000'000;
}
} // namespace

void SheetView::show(const Document& text, std::string_view name, const Wake& wake) {
    if (!desk_) desk_ = std::make_shared<Desk>();
    wake_ = wake;
    take();
    if (of_ && of_->same(text)) return;
    const char sep = separator_by(name);
    const auto settle = [this](std::shared_ptr<const Sheet> s, const Document& d) {
        of_ = d;
        sheet_ = std::move(s);
        order_ = nullptr;
        about_.reset();
        about_of_ = -1;
        ++changes_;
        row_ = std::clamp(row_, 0, std::max(0, sheet_->rows() - 1));
        col_ = std::clamp(col_, 0, std::max(0, sheet_->columns() - 1));
        from_row_ = row_, from_col_ = col_;
        if (by_ >= sheet_->columns()) by_ = -1;
        arrange();
        add_up();
    };
    if (small(text)) { settle(Sheet::read(text.text(), sep), text); return; }
    {
        std::lock_guard lk(desk_->mu);
        if (desk_->reading) return;   // (when that is done, what the text is by then)
        desk_->reading = true;
    }
    std::thread([desk = desk_, text, sep, wake] {
        auto s = Sheet::read(text.text(), sep);
        {
            std::lock_guard lk(desk->mu);
            desk->sheet = std::move(s);
            desk->of = text;
            desk->reading = false;
        }
        if (wake) wake();
    }).detach();
}

/// What the other threads finished.
void SheetView::take() {
    std::shared_ptr<const Sheet> sheet;
    std::optional<Document> of;
    {
        std::lock_guard lk(desk_->mu);
        sheet = std::exchange(desk_->sheet, nullptr);
        of = std::exchange(desk_->of, std::nullopt);
        if (!sheet && desk_->order && desk_->order_sheet == sheet_ && desk_->order_by == by_ && desk_->order_down == down_) {
            order_ = std::exchange(desk_->order, nullptr);
            ++changes_;
        }
        if (!sheet && desk_->about && desk_->about_sheet == sheet_) {
            about_ = std::exchange(desk_->about, std::nullopt);
            about_of_ = desk_->about_of;
            ++changes_;
        }
    }
    if (sheet) {
        of_ = std::move(of);
        sheet_ = std::move(sheet);
        order_ = nullptr;
        about_.reset();
        about_of_ = -1;
        ++changes_;
        row_ = std::clamp(row_, 0, std::max(0, sheet_->rows() - 1));
        col_ = std::clamp(col_, 0, std::max(0, sheet_->columns() - 1));
        from_row_ = row_, from_col_ = col_;
        if (by_ >= sheet_->columns()) by_ = -1;
        arrange();
    }
    add_up();
}

void SheetView::arrange() {
    if (!sheet_ || by_ < 0) { order_ = nullptr; return; }
    if (sheet_->rows() <= kSmall) {
        order_ = std::make_shared<const std::vector<std::uint32_t>>(sheet_->sorted(by_, down_));
        ++changes_;
        return;
    }
    std::thread([desk = desk_, sheet = sheet_, by = by_, down = down_, wake = wake_] {
        auto o = std::make_shared<const std::vector<std::uint32_t>>(sheet->sorted(by, down));
        {
            std::lock_guard lk(desk->mu);
            desk->order = std::move(o);
            desk->order_sheet = sheet;
            desk->order_by = by;
            desk->order_down = down;
        }
        if (wake) wake();
    }).detach();
}

void SheetView::add_up() {
    if (!sheet_ || sheet_->columns() == 0 || about_of_ == col_) return;
    if (sheet_->rows() <= kSmall) {
        about_ = sheet_->about(col_);
        about_of_ = col_;
        return;
    }
    {
        std::lock_guard lk(desk_->mu);
        if (desk_->adding) return;
        desk_->adding = true;
    }
    std::thread([desk = desk_, sheet = sheet_, col = col_, wake = wake_] {
        const auto a = sheet->about(col);
        {
            std::lock_guard lk(desk->mu);
            desk->about = a;
            desk->about_of = col;
            desk->about_sheet = sheet;
            desk->adding = false;
        }
        if (wake) wake();
    }).detach();
}

int SheetView::record(int shown) const noexcept {
    return order_ && shown >= 0 && static_cast<std::size_t>(shown) < order_->size() ? static_cast<int>((*order_)[static_cast<std::size_t>(shown)]) : shown;
}

void SheetView::pick(int row, int col) noexcept {
    if (!sheet_) return;
    row_ = std::clamp(row, 0, std::max(0, sheet_->rows() - 1));
    col_ = std::clamp(col, 0, std::max(0, sheet_->columns() - 1));
    from_row_ = row_, from_col_ = col_;
    reveal_ = true;
    ++changes_;
    add_up();
}
void SheetView::extend(int row, int col) noexcept {
    const int r = from_row_, c = from_col_;
    pick(row, col);
    from_row_ = r, from_col_ = c;
}
SheetView::Range SheetView::chosen() const noexcept {
    return {std::min(row_, from_row_), std::min(col_, from_col_), std::max(row_, from_row_), std::max(col_, from_col_)};
}
std::string SheetView::copied() const {
    if (!sheet_ || sheet_->rows() <= 0) return {};
    const Range r = chosen();
    if (r.one()) return sheet_->cell(record(row_), col_);
    std::string out;
    std::vector<std::string_view> cells;
    for (int i = r.top; i <= r.bottom && out.size() < 200'000'000; ++i) {
        sheet_->cells(record(i), cells);
        for (int c = r.left; c <= r.right; ++c) {
            if (c > r.left) out += '\t';
            if (static_cast<std::size_t>(c) >= cells.size()) continue;
            std::string p = Sheet::plain(cells[static_cast<std::size_t>(c)]);
            for (char& ch : p) if (ch == '\t' || ch == '\n' || ch == '\r') ch = ' ';
            out += p;
        }
        out += '\n';
    }
    return out;
}

void SheetView::move(Move m, int page, bool extending) noexcept {
    if (!sheet_) return;
    int r = row_, c = col_;
    switch (m) {
        case Move::left:      --c; break;
        case Move::right:     ++c; break;
        case Move::up:        --r; break;
        case Move::down:      ++r; break;
        case Move::page_up:   r -= page; break;
        case Move::page_down: r += page; break;
        case Move::home:      c = 0; break;
        case Move::end:       c = sheet_->columns() - 1; break;
        case Move::first:     r = 0; break;
        case Move::last:      r = sheet_->rows() - 1; break;
    }
    if (extending) extend(r, c);
    else pick(r, c);
}

void SheetView::pick_line(int line, std::string_view found) {
    if (!sheet_ || sheet_->rows() == 0) return;
    const int r = sheet_->row_at(line);
    int shown = r, col = col_;
    if (order_) shown = static_cast<int>(std::ranges::find(*order_, static_cast<std::uint32_t>(r)) - order_->begin());
    if (!found.empty()) {   // the cell it is in
        std::vector<std::string_view> c;
        sheet_->cells(r, c);
        const auto low = [](std::string_view s) {
            std::string o(s);
            for (char& ch : o) if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + 32);
            return o;
        };
        const std::string f = low(found);
        for (std::size_t k = 0; k < c.size(); ++k)
            if (low(c[k]).find(f) != std::string::npos) { col = static_cast<int>(k); break; }
    }
    pick(shown, col);
}

void SheetView::sort(int c) {
    if (by_ != c) sort(c, false);
    else if (!down_) sort(c, true);
    else sort(c, std::nullopt);
}
void SheetView::sort(int c, std::optional<bool> down) {
    if (!sheet_ || c < 0 || c >= sheet_->columns()) return;
    by_ = down ? c : -1;
    down_ = down.value_or(false);
    row_ = from_row_ = 0;   // its smallest, or its largest: what a sort is asked for
    col_ = from_col_ = c;
    reveal_ = true;
    ++changes_;
    arrange();
    add_up();
}

int SheetView::width(int c) const noexcept {
    const auto i = static_cast<std::size_t>(c);
    return i < widths_.size() && widths_[i] > 0 ? widths_[i] : sheet_->column(c).width;
}
void SheetView::set_width(int c, int cells) {
    const auto i = static_cast<std::size_t>(c);
    if (widths_.size() <= i) widths_.resize(i + 1);
    widths_[i] = cells == 0 ? 0 : std::clamp(cells, 3, 400);
    ++changes_;
}

std::string SheetView::said() const {
    if (!sheet_ || sheet_->rows() <= 0) return {};
    std::string s = sheet_->cell(record(row_), col_);
    for (char& c : s) if (static_cast<unsigned char>(c) < 0x20) c = ' ';
    return s;
}

std::string SheetView::summed() const {
    if (!sheet_ || sheet_->rows() <= 0) return {};
    std::string s = "Row " + grouped(record(row_) + 1) + " of " + grouped(sheet_->rows());
    if (const Range r = chosen(); !r.one()) {
        const auto cells = static_cast<long long>(r.bottom - r.top + 1) * (r.right - r.left + 1);
        s = grouped(cells) + " cells";
        if (cells > 200'000) return s;   // (more than can be added up while a key waits)
        double sum = 0, least = 0, most = 0;
        int n = 0;
        std::vector<std::string_view> cut;
        for (int i = r.top; i <= r.bottom; ++i) {
            sheet_->cells(record(i), cut);
            for (int c = r.left; c <= r.right && static_cast<std::size_t>(c) < cut.size(); ++c)
                if (const auto v = cell_number(cut[static_cast<std::size_t>(c)])) {
                    least = n == 0 ? *v : std::min(least, *v);
                    most = n == 0 ? *v : std::max(most, *v);
                    sum += *v;
                    ++n;
                }
        }
        if (n > 0) s += "  ·  Sum " + said_number(sum) + "  ·  Average " + said_number(sum / n) + "  ·  " + said_number(least) + " to " + said_number(most);
        return s;
    }
    if (!about_ || about_of_ != col_) return s;
    const auto& a = *about_;
    if (a.numbers > 0)
        s += "  ·  Sum " + said_number(a.sum) + "  ·  Average " + said_number(a.sum / a.numbers) + "  ·  " + said_number(a.least) + " to " + said_number(a.most);
    else if (a.values > 0) s += "  ·  " + grouped(a.different) + " different";
    if (a.empty > 0) s += "  ·  " + grouped(a.empty) + " empty";
    return s;
}

} // namespace eemacs::core
