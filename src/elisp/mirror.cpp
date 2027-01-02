// eemacs::elisp — mirrors: elispp buffer changes applied to core::Documents.

#include "mirror.hpp"

#include <algorithm>
#include <cstring>

#include <eemacs/core/edit.hpp>
#include <eemacs/core/parallel.hpp>

namespace eemacs::elisp {

namespace {

[[nodiscard]] std::int32_t code_points(std::string_view s) noexcept {
    std::int32_t n = 0;
    for (const char c : s) n += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    return n;
}

} // namespace

// ── LineIndex ───────────────────────────────────────────────────────────

LineIndex::LineIndex(std::string_view text) {
    const std::size_t n = core::pieces_of(text.size(), 1 << 18);
    std::vector<std::vector<std::int32_t>> parts(n);   // (a line over the edge of two pieces: some of it in each)
    core::at_once(n, [&](std::size_t k) {
        auto& all = parts[k];
        const std::size_t end = k + 1 == n ? text.size() : text.size() / n * (k + 1);
        for (std::size_t at = text.size() / n * k;;) {
            const std::size_t nl = std::min(text.find('\n', at), end);
            all.push_back(code_points(text.substr(at, nl - at)) + (nl < end));
            if (nl == end) break;
            at = nl + 1;
        }
    });
    for (std::size_t k = 1; k < n; ++k) {
        parts[0].back() += parts[k].front();
        parts[0].insert(parts[0].end(), parts[k].begin() + 1, parts[k].end());
    }
    replace(0, 0, parts[0]);
}

void LineIndex::rebuild_sums(Block& b) noexcept {
    b.sum = 0;
    for (const auto l : b.len) b.sum += l;
}

core::TextPos LineIndex::locate(std::int64_t pos) const noexcept {
    pos = std::clamp<std::int64_t>(pos, 0, total_);
    std::int64_t acc = 0;
    int line = 0;
    for (std::size_t bi = 0; bi < blocks_.size(); ++bi) {
        const Block& b = blocks_[bi];
        const bool last_block = bi + 1 == blocks_.size();
        if (!last_block && pos >= acc + b.sum) {
            acc += b.sum;
            line += static_cast<int>(b.len.size());
            continue;
        }
        for (std::size_t k = 0; k < b.len.size(); ++k) {
            const bool last = last_block && k + 1 == b.len.size();
            if (last || pos < acc + b.len[k]) return {line, static_cast<int>(pos - acc)};
            acc += b.len[k];
            ++line;
        }
    }
    return {0, 0};
}

std::int64_t LineIndex::start_of(int line) const noexcept {
    std::int64_t acc = 0;
    for (const Block& b : blocks_) {
        if (line < static_cast<int>(b.len.size())) {
            for (int k = 0; k < line; ++k) acc += b.len[static_cast<std::size_t>(k)];
            return acc;
        }
        line -= static_cast<int>(b.len.size());
        acc += b.sum;
    }
    return acc;
}

void LineIndex::replace(int first, int n, const std::vector<std::int32_t>& lengths) {
    // gather the blocks the change touches into one run, splice, re-block it
    const auto size = [&](std::size_t k) { return static_cast<int>(blocks_[k].len.size()); };
    std::size_t bi = 0;
    int start = 0;   // first line of block bi
    while (bi + 1 < blocks_.size() && first >= start + size(bi)) start += size(bi++);
    std::size_t be = bi;   // one past the last block the change touches
    int covered = start;
    do {
        if (be < blocks_.size()) covered += size(be++);
    } while (be < blocks_.size() && covered < first + n);
    // take the next block too while the run is small: remnants merge back
    if (be < blocks_.size() && covered - start < static_cast<int>(kBlock)) covered += size(be++);

    std::vector<std::int32_t> run;
    for (std::size_t k = bi; k < be; ++k) {
        run.insert(run.end(), blocks_[k].len.begin(), blocks_[k].len.end());
        total_ -= blocks_[k].sum;
        count_ -= static_cast<int>(blocks_[k].len.size());
    }
    const auto at = static_cast<std::size_t>(first - start);
    const auto gone = std::min<std::size_t>(static_cast<std::size_t>(n), run.size() - std::min(at, run.size()));
    run.erase(run.begin() + static_cast<std::ptrdiff_t>(std::min(at, run.size())),
              run.begin() + static_cast<std::ptrdiff_t>(std::min(at, run.size()) + gone));
    run.insert(run.begin() + static_cast<std::ptrdiff_t>(std::min(at, run.size())), lengths.begin(), lengths.end());

    std::vector<Block> fresh;
    for (std::size_t k = 0; k < run.size(); k += kBlock) {
        Block b;
        b.len.assign(run.begin() + static_cast<std::ptrdiff_t>(k),
                     run.begin() + static_cast<std::ptrdiff_t>(std::min(run.size(), k + kBlock)));
        rebuild_sums(b);
        total_ += b.sum;
        count_ += static_cast<int>(b.len.size());
        fresh.push_back(std::move(b));
    }
    blocks_.erase(blocks_.begin() + static_cast<std::ptrdiff_t>(bi), blocks_.begin() + static_cast<std::ptrdiff_t>(be));
    blocks_.insert(blocks_.begin() + static_cast<std::ptrdiff_t>(bi), std::make_move_iterator(fresh.begin()),
                   std::make_move_iterator(fresh.end()));
}

// ── UTF-8 ───────────────────────────────────────────────────────────────

namespace {
constexpr std::size_t kStep = 32;   // nearly all text is ASCII, nearly all of the time: this much of it at once, with no branch

[[nodiscard]] bool plain(const char32_t* s) noexcept {
    char32_t all = 0;
    for (std::size_t k = 0; k < kStep; ++k) all |= s[k];
    return all < 0x80;
}
/// (raw bytes and what isn't a character: U+FFFD)
[[nodiscard]] char32_t shown(char32_t c) noexcept { return c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF) ? U'\uFFFD' : c; }

[[nodiscard]] std::size_t utf8_size(const char32_t* s, std::size_t n) noexcept {
    std::size_t size = n, i = 0;
    while (i < n) {
        if (n - i >= kStep && plain(s + i)) { i += kStep; continue; }
        for (const std::size_t end = std::min(n, i + kStep); i < end; ++i)
            if (const char32_t c = shown(s[i]); c >= 0x80) size += c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
    }
    return size;
}

void put_utf8(char* o, const char32_t* s, std::size_t n) noexcept {
    std::size_t i = 0;
    while (i < n) {
        if (n - i >= kStep && plain(s + i)) {
            for (std::size_t k = 0; k < kStep; ++k) o[k] = static_cast<char>(s[i + k]);
            o += kStep, i += kStep;
            continue;
        }
        for (const std::size_t end = std::min(n, i + kStep); i < end; ++i) {
            const char32_t c = shown(s[i]);
            if (c < 0x80) { *o++ = static_cast<char>(c); continue; }
            if (c < 0x800) *o++ = static_cast<char>(0xC0 | (c >> 6));
            else {
                if (c < 0x10000) *o++ = static_cast<char>(0xE0 | (c >> 12));
                else {
                    *o++ = static_cast<char>(0xF0 | (c >> 18));
                    *o++ = static_cast<char>(0x80 | ((c >> 12) & 0x3F));
                }
                *o++ = static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            }
            *o++ = static_cast<char>(0x80 | (c & 0x3F));
        }
    }
}
}  // namespace

void append_utf8(std::string& out, const char32_t* s, std::size_t n) {
    const std::size_t had = out.size();
    if (had + n > out.capacity()) out.reserve(std::max(had + n, 2 * out.capacity()));   // (asked for a few characters at a time)
    out.resize_and_overwrite(had + utf8_size(s, n), [&](char* o, std::size_t all) {
        put_utf8(o + had, s, n);
        return all;
    });
}

namespace {
// (ASCII is as long as it was, and needs no changing)
[[nodiscard]] std::size_t utf8_size(const char*, std::size_t n) noexcept { return n; }
void put_utf8(char* o, const char* s, std::size_t n) noexcept { std::memcpy(o, s, n); }

template <class Run> [[nodiscard]] std::string in_pieces(const std::vector<Run>& runs) {
    std::size_t chars = 0;
    for (const auto& r : runs) chars += r.size();
    const std::size_t n = core::pieces_of(chars, 1 << 18), most = chars / n + 1;
    std::vector<Run> cut;
    for (auto r : runs)
        for (; !r.empty(); r.remove_prefix(std::min(most, r.size()))) cut.push_back(r.substr(0, most));
    std::vector<std::size_t> at(cut.size() + 1, 0);
    std::string out;
    if (cut.empty()) return out;
    core::at_once(cut.size(), [&](std::size_t k) { at[k + 1] = utf8_size(cut[k].data(), cut[k].size()); });
    for (std::size_t k = 0; k < cut.size(); ++k) at[k + 1] += at[k];
    out.resize_and_overwrite(at.back(), [&](char* o, std::size_t all) {
        core::at_once(cut.size(), [&](std::size_t k) { put_utf8(o + at[k], cut[k].data(), cut[k].size()); });
        return all;
    });
    return out;
}
}  // namespace

std::string utf8_of(const std::vector<std::u32string_view>& runs) { return in_pieces(runs); }
std::string utf8_of(const std::vector<std::string_view>& runs) { return in_pieces(runs); }

// ── Mirror ──────────────────────────────────────────────────────────────

Mirror::Mirror(const std::shared_ptr<const std::string>& utf8, core::Lang lang, bool external) : doc(core::Document::from(utf8, lang, external)), index(*utf8) {}
Mirror::Mirror(const Mirror& was, const std::shared_ptr<const std::string>& utf8)
    : doc(was.doc.reread(*utf8)), index(*utf8), font_lock(was.font_lock), parsing(was.parsing), over(was.over), gen(was.gen) {}

void Mirror::change(std::int64_t start, std::int64_t old_end, std::string_view inserted) {
    const core::TextPos beg = pos(start), end = pos(old_end);
    if (old_end - start == code_points(inserted)) {
        // same length: a property or overlay change, or a real replacement
        // (transpose, upcase): compare before relexing anything
        std::string old;
        for (int l = beg.line; l <= end.line; ++l) {
            const std::string_view s = doc.line(l);
            const std::size_t from = l == beg.line ? core::col_to_byte(s, beg.col) : 0;
            const std::size_t to = l == end.line ? core::col_to_byte(s, end.col) : s.size();
            old.append(s.substr(from, to - from));
            if (l < end.line) old.push_back('\n');
        }
        if (old == inserted) return;
    }
    const core::TextEdit e = core::replace_range(doc, beg, end, inserted);
    // relex until the state settles, but don't chase a runaway comment more
    // than a screenful past the edit: the rest is finished in idle slices
    doc = doc.apply(e, nullptr, e.first + e.added + 200);
    std::vector<std::int32_t> lengths;
    lengths.reserve(static_cast<std::size_t>(e.added + 1));
    const int last = doc.line_count() - 1;
    for (int k = 0; k <= e.added; ++k)
        lengths.push_back(code_points(e.new_line(k)) + (e.first + k < last ? 1 : 0));
    index.replace(e.first, e.removed + 1, lengths);
}

} // namespace eemacs::elisp
