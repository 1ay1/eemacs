// eemacs::office — Excel's workbooks from before 2007 (.xls): records one after
// the other, each a number, a length and what it says. Excel 97 and later
// ("8"), 5 and 95 ("5"), and 2 to 4, which had one sheet and no container.

#include "csv.hpp"
#include "kinds.hpp"
#include "numbers.hpp"
#include "ole.hpp"
#include "xml.hpp"

#include <algorithm>
#include <bit>
#include <map>
#include <utility>

namespace eemacs::office {

namespace {

// what the records are called where they are described
enum : std::uint32_t {
    kEnd = 0x0A, kFrom1904 = 0x22, kLocked = 0x2F, kMore = 0x3C, kCodePage = 0x42, kSheet = 0x85, kSheetIn4 = 0x8F, kManySmall = 0xBD, kRichLabel = 0xD6, kLook = 0xE0,
    kWords = 0xFC, kWord = 0xFD, kSmall = 0x27E, kBegin = 0x809
};

struct Record { std::uint32_t is = 0; Bytes in; std::size_t next = 0; };
[[nodiscard]] Record record(Bytes b, std::size_t at) { const std::size_t n = le16(b, at + 2); return {le16(b, at), part(b, at + 4, n), at + 4 + n}; }

/// A record and those that go on where it ended.
class Long {
  public:
    Long(Bytes book, const Record& r) : parts_{r.in} {
        for (std::size_t at = r.next; at + 4 <= book.size();) {
            const Record more = record(book, at);
            if (more.is != kMore) break;
            parts_.push_back(more.in), at = more.next;
        }
    }
    [[nodiscard]] bool done() { while (n_ < parts_.size() && at_ >= parts_[n_].size()) ++n_, at_ = 0; return n_ >= parts_.size(); }
    [[nodiscard]] std::uint32_t one() { return done() ? 0 : parts_[n_][at_++]; }
    [[nodiscard]] std::uint32_t two() { const auto low = one(); return low | one() << 8; }
    [[nodiscard]] std::uint32_t four() { const auto low = two(); return low | two() << 16; }
    void skip(std::size_t n) { while (n > 0 && !done()) { const auto now = std::min(n, parts_[n_].size() - at_); at_ += now, n -= now; } }

    /// `n` letters after the byte that says how they are written, which is there again where the record was cut.
    [[nodiscard]] std::string words(std::size_t n) {
        const std::uint32_t how = one();
        const std::size_t looks = how & 8 ? two() : 0, aside = how & 4 ? four() : 0;
        bool two_bytes = how & 1;
        std::string units;
        while (n > 0 && n_ < parts_.size()) {
            if (at_ >= parts_[n_].size()) { if (done()) break; two_bytes = one() & 1; continue; }
            const Bytes here = parts_[n_].subspan(at_);
            const std::size_t now = std::min(n, two_bytes ? here.size() / 2 : here.size());
            if (now == 0) break;
            if (two_bytes) units += text(here.first(now * 2)); else for (const auto c : here.first(now)) units += static_cast<char>(c), units += '\0';
            at_ += two_bytes ? now * 2 : now, n -= now;
        }
        skip(looks * 4 + aside);
        return wide(bytes(units));
    }

  private:
    std::vector<Bytes> parts_;
    std::size_t        n_ = 0, at_ = 0;
};

[[nodiscard]] std::string_view mistake(std::uint32_t code) {
    static const std::map<std::uint32_t, std::string_view> all{{0x00, "#NULL!"}, {0x07, "#DIV/0!"}, {0x0F, "#VALUE!"}, {0x17, "#REF!"}, {0x1D, "#NAME?"}, {0x24, "#NUM!"}, {0x2A, "#N/A"}};
    const auto it = all.find(code);
    return it == all.end() ? "#ERROR!" : it->second;
}
[[nodiscard]] double small(std::uint32_t v) {
    const double d = v & 2 ? static_cast<double>(static_cast<std::int32_t>(v) >> 2) : std::bit_cast<double>(static_cast<std::uint64_t>(v & ~3u) << 32);
    return v & 1 ? d / 100 : d;
}

class Old {
  public:
    struct Sheet { std::string name; std::size_t at = 0; };

    explicit Old(Bytes file) {
        if (Ole::is(file)) {
            const Ole o(file);
            if (o.has("EncryptedPackage")) throw Trouble("This workbook is locked with a password.");
            held_ = o.read(o.has("Workbook") ? "Workbook" : "Book"), b_ = bytes(held_);
            if (b_.empty()) throw Trouble("This file is damaged, or it isn't a workbook.");
        } else b_ = file;
        const std::uint32_t first = le16(b_, 0);
        version_ = first == 0x09 ? 2 : first == 0x209 ? 3 : first == 0x409 ? 4 : le16(b_, 4) == 0x600 ? 8 : 5;
        about();
    }
    [[nodiscard]] const std::vector<Sheet>& sheets() const { return sheets_; }

    [[nodiscard]] std::string shown(const Sheet& s) {
        int deep = 0;
        for (std::size_t at = s.at; at + 4 <= b_.size();) {
            const Record r = record(b_, at);
            at = r.next;
            if (begins(r)) ++deep;   // (a chart in a sheet is a book of its own)
            else if (r.is == kEnd) { if (--deep <= 0) break; }
            else if (deep == 1) cell(r);
        }
        return written();
    }

  private:
    [[nodiscard]] static bool begins(const Record& r) { return r.is == kBegin || r.is == 0x09 || r.is == 0x209 || r.is == 0x409; }

    /// What is true of the whole book, and which sheets it has.
    void about() {
        const auto say = [&](std::size_t n, std::size_t at, const Record& r) { return version_ == 8 ? Long(b_, {r.is, part(r.in, at, r.in.size()), r.next}).words(n) : xml::from_charset(text(part(r.in, at, n)), charset_); };
        bool only = version_ < 5;
        int formats = 0;
        for (std::size_t at = 0; at + 4 <= b_.size();) {
            const Record r = record(b_, at);
            at = r.next;
            if (r.is == kLocked) throw Trouble("This workbook is locked with a password.");
            if (r.is == kEnd) break;
            if (r.is == kFrom1904) from_1904_ = le16(r.in, 0) == 1;
            else if (r.is == kCodePage) charset_ = code_page(le16(r.in, 0));
            else if (r.is == kWords) { Long l(b_, r); l.skip(4); for (auto n = l.four(); n > 0 && !l.done(); --n) { const auto letters = l.two(); words_.push_back(l.words(letters)); } }
            else if (r.is == kSheet && version_ >= 5 && at8(r.in, 5) == 0) sheets_.push_back({say(at8(r.in, 6), 7, r) + (r.in[4] & 3 ? " (hidden)" : ""), le32(r.in, 0)});
            else if (r.is == kSheetIn4) sheets_.push_back({say(at8(r.in, 4), 5, r), at}), at += le32(r.in, 0);
            else if (r.is == 0x41E && version_ >= 5) formats_[le16(r.in, 0)] = version_ == 8 ? say(le16(r.in, 2), 4, r) : say(at8(r.in, 2), 3, r);
            else if (r.is == 0x41E) formats_[static_cast<std::uint32_t>(formats++)] = say(at8(r.in, 2), 3, r);
            else if (r.is == 0x1E) formats_[static_cast<std::uint32_t>(formats++)] = say(at8(r.in, 0), 1, r);
            else if (r.is == kLook) looks_.push_back(le16(r.in, 2));
            else if (r.is == 0x243 || r.is == 0x443) looks_.push_back(at8(r.in, 1));
        }
        if (only && sheets_.empty()) sheets_.push_back({"Sheet1", 0});
    }

    [[nodiscard]] std::string_view format(std::uint32_t look) const {
        // (Excel 2 had the format's number in the cell)
        const std::uint32_t id = version_ == 2 ? look : look < looks_.size() ? looks_[look] : 0;
        const auto it = formats_.find(id);
        return it != formats_.end() ? std::string_view(it->second) : built_in_format(static_cast<int>(id));
    }
    void put(std::uint32_t row, std::uint32_t column, std::string s) { if (!s.empty() && held_cells_ < kMostHeld) held_cells_ += s.size() + 1, cells_.push_back({row, column, std::move(s)}); }

    void cell(const Record& r) {
        const std::uint32_t row = le16(r.in, 0), column = le16(r.in, 2), look = version_ == 2 ? at8(r.in, 5) & 63 : le16(r.in, 4);
        const std::size_t in = version_ == 2 ? 7 : 6;   // where what it says begins
        const auto number = [&](double v) { put(row, column, number_shown(v, format(look), from_1904_)); };
        const auto real = [&](std::size_t at) { return std::bit_cast<double>(le64(r.in, at)); };
        const auto letters = [&](std::string s) { const auto f = format(look); put(row, column, f.contains('@') && f != "@" ? words_shown(s, f) : std::move(s)); };
        if (r.in.size() < 4 && r.is != 0x207 && r.is != 0x07) return;
        switch (r.is) {
        case 0x02: number(le16(r.in, in)); break;
        case 0x03: case 0x203: number(real(in)); break;
        case 0x04: case 0x204: case kRichLabel: letters(label(r, in)); break;
        case 0x05: case 0x205: truth(row, column, at8(r.in, in), at8(r.in, in + 1) != 0); break;
        case kSmall: number(small(le32(r.in, in))); break;
        case kManySmall:
            for (std::size_t i = 0; 4 + i * 6 + 8 <= r.in.size(); ++i) put(row, column + static_cast<std::uint32_t>(i), number_shown(small(le32(r.in, 6 + i * 6)), format(le16(r.in, 4 + i * 6)), from_1904_));
            break;
        case kWord: if (const auto n = le32(r.in, in); n < words_.size()) letters(words_[n]); break;
        case 0x06: case 0x206: case 0x406:
            words_of_ = {row, column};
            if (le16(r.in, in + 6) != 0xFFFF) number(real(in));
            else if (const auto kind = at8(r.in, in); kind == 1 || kind == 2) truth(row, column, at8(r.in, in + 2), kind == 2);
            break;
        case 0x07: case 0x207: if (words_of_) put(words_of_->first, words_of_->second, label(r, 0)), words_of_.reset(); break;   // the words a formula came to
        default: break;
        }
    }
    void truth(std::uint32_t row, std::uint32_t column, std::uint32_t v, bool wrong) { put(row, column, std::string(wrong ? mistake(v) : v ? "TRUE" : "FALSE")); }
    [[nodiscard]] std::string label(const Record& r, std::size_t at) const {
        if (version_ == 8) return Long(b_, {r.is, part(r.in, at + 2, r.in.size()), r.next}).words(le16(r.in, at));
        return xml::from_charset(text(version_ == 2 ? part(r.in, at + 1, at8(r.in, at)) : part(r.in, at + 2, le16(r.in, at))), charset_);
    }

    [[nodiscard]] std::string written() {
        const auto place = [](const Cell& c) { return std::pair(c.row, c.column); };
        if (!std::ranges::is_sorted(cells_, {}, place)) std::ranges::stable_sort(cells_, {}, place);
        Csv out;
        std::uint32_t row = 0;
        for (std::size_t i = 0; i < cells_.size() && !out.full(); ++i) {
            const Cell& c = cells_[i];
            if (i > 0 && place(c) == place(cells_[i - 1])) continue;
            if (c.row > row) { out.row(); if (c.row > row + 1) out.rows(static_cast<int>(c.row - row - 1)); row = c.row; }
            out.cell(static_cast<int>(c.column), c.words);
        }
        out.row();
        return out.take();
    }

    struct Cell { std::uint32_t row, column; std::string words; };
    static constexpr std::size_t kMostHeld = 400u << 20;
    std::string                          held_;
    Bytes                                b_;
    int                                  version_ = 8;
    bool                                 from_1904_ = false;
    std::string                          charset_ = "windows-1252";
    std::vector<std::string>             words_;
    std::map<std::uint32_t, std::string> formats_;
    std::vector<std::uint32_t>           looks_;
    std::vector<Sheet>                   sheets_;
    std::vector<Cell>                    cells_;
    std::size_t                          held_cells_ = 0;
    std::optional<std::pair<std::uint32_t, std::uint32_t>> words_of_;
};

} // namespace

bool old_workbook(Bytes b) { const auto first = le16(b, 0); return Ole::is(b) || (at8(b, 0) == 9 && (first == 0x09 || first == 0x209 || first == 0x409 || first == 0x809) && at8(b, 3) == 0 && at8(b, 2) < 32 && at8(b, 2) >= 4); }

std::vector<std::string> old_sheets(Bytes b) {
    std::vector<std::string> out;
    const Old book(b);
    for (const auto& s : book.sheets()) out.push_back(s.name);
    return out;
}

std::string old_sheet(Bytes b, std::size_t n) {
    Old book(b);
    if (book.sheets().empty()) throw Trouble("This workbook has no sheets that can be shown.");
    if (n >= book.sheets().size()) throw Trouble("This workbook has no such sheet any more.");
    return book.shown(book.sheets()[n]);
}

} // namespace eemacs::office
