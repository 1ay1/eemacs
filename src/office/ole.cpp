#include "ole.hpp"
#include "words.hpp"
#include "xml.hpp"

#include <algorithm>

namespace eemacs::office {

namespace {

constexpr std::uint32_t kLast = 0xFFFFFFFA;   // from here on it is no piece's number

void numbers(Bytes b, std::vector<std::uint32_t>& out) { for (std::size_t i = 0; i + 4 <= b.size(); i += 4) out.push_back(le32(b, i)); }

} // namespace

std::string wide(Bytes b) {
    std::string out;
    for (std::size_t i = 0; i + 1 < b.size(); i += 2) {
        char32_t c = le16(b, i);
        if (c >= 0xD800 && c < 0xDC00) if (const char32_t d = le16(b, i + 2); d >= 0xDC00 && d < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00), i += 2;
        xml::put(out, c);
    }
    return out;
}

std::string code_page(std::uint32_t n) {
    if (n == 1200) return "UTF-16LE";
    if (n == 65001) return "utf-8";
    if (n == 10000 || n == 32768) return "macintosh";
    if (n == 10007) return "MAC-CYRILLIC";
    if (n == 1361) return "JOHAB";
    if (n >= 1250 && n <= 1258) return "windows-" + std::to_string(n);
    if (n == 0 || n == 32769 || n == 367) return "windows-1252";
    return "cp" + std::to_string(n);
}

Ole::Ole(Bytes b) : b_(b) {
    if (!is(b) || b.size() < 512) return;
    shift_ = le16(b, 30), small_shift_ = le16(b, 32);
    if (shift_ < 7 || shift_ > 16) shift_ = 9;
    if (small_shift_ < 4 || small_shift_ >= shift_) small_shift_ = 6;
    const std::size_t pieces = (b.size() >> shift_) + 1;   // no more than that, whatever the file says
    // which piece follows which: a list, in pieces that are listed in the header and then in pieces of their own
    std::vector<std::uint32_t> lists;
    numbers(b.subspan(76, 109 * 4), lists);
    std::uint32_t more = le32(b, 68);
    for (std::size_t n = 0; more < kLast && n < pieces && lists.size() < pieces + 109; ++n) {
        const Bytes s = sector(more);
        if (s.size() < 8) break;
        numbers(s.first(s.size() - 4), lists);
        more = le32(s, s.size() - 4);
    }
    for (const auto n : lists) {
        if (n >= kLast) continue;
        if (next_.size() > pieces) break;
        numbers(sector(n), next_);
    }
    directory(le32(b, 48));
    const std::string small = chain(le32(b, 60), b.size());
    numbers(bytes(small), small_next_);
}

std::string Ole::chain(std::uint32_t start, std::uint64_t most) const {
    std::string out;
    // (a chain that goes round is as long as the file at most)
    for (std::uint32_t n = start; n < kLast && out.size() < std::min<std::uint64_t>(most, b_.size()); n = n < next_.size() ? next_[n] : kLast) {
        const Bytes s = sector(n);
        if (s.empty()) break;
        out += text(s);
    }
    if (out.size() > most) out.resize(static_cast<std::size_t>(most));
    return out;
}

void Ole::directory(std::uint32_t start) {
    const std::string all = chain(start, 64u << 20);
    const Bytes d = bytes(all);
    const std::size_t count = d.size() / 128;
    if (count == 0) return;
    little_ = chain(le32(d, 116), le32(d, 120));
    // what is in a folder is a tree: each has one before it and one after it
    std::vector<bool> seen(count);
    std::vector<std::pair<std::uint32_t, std::string>> todo{{le32(d, 76), ""}};
    while (!todo.empty()) {
        const auto [n, folder] = std::move(todo.back());
        todo.pop_back();
        if (n >= count || seen[n]) continue;
        seen[n] = true;
        const Bytes e = d.subspan(n * std::size_t{128}, 128);
        todo.emplace_back(le32(e, 68), folder), todo.emplace_back(le32(e, 72), folder);
        const std::string name = folder + lower(wide(e.first(std::clamp<std::size_t>(le16(e, 64), 2, 64) - 2)));
        if (at8(e, 66) == 1 && folder.empty()) todo.emplace_back(le32(e, 76), name + "/");   // (folders in folders have nothing for us)
        if (at8(e, 66) != 2) continue;
        entries_.push_back({name, le32(e, 116), shift_ > 9 ? le64(e, 120) : le32(e, 120)});
    }
}

const Ole::Entry* Ole::find(std::string_view name) const {
    const auto it = std::ranges::find(entries_, lower(name), &Entry::name);
    return it == entries_.end() ? nullptr : &*it;
}

std::string Ole::read(std::string_view name) const {
    const Entry* const e = find(name);
    if (!e) return {};
    if (e->size >= kSmall) return chain(e->start, e->size);
    std::string out;
    const std::size_t piece = std::size_t{1} << small_shift_;
    for (std::uint32_t n = e->start; n < kLast && out.size() < e->size; n = n < small_next_.size() ? small_next_[n] : kLast) {
        const Bytes s = part(bytes(little_), n * piece, piece);
        if (s.empty()) break;
        out += text(s);
    }
    if (out.size() > e->size) out.resize(static_cast<std::size_t>(e->size));
    return out;
}

} // namespace eemacs::office
