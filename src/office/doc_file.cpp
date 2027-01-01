#include "doc_file.hpp"
#include "words.hpp"
#include "xml.hpp"

#include <algorithm>
#include <map>

namespace eemacs::office {

namespace {

/// The orders of Word 6 by the numbers they got later, 0 for those that don't matter here; and how long they are (255: they say so).
struct Old { std::uint16_t is = 0; std::uint8_t size = 0; bool known = false; };
[[nodiscard]] Old old_order(std::uint32_t n) {
    static const std::map<std::uint32_t, std::uint16_t> same{{2, 0x4600}, {5, 0x2403}, {9, 0x2407}, {13, 0x260A}, {24, 0x2416}, {25, 0x2417}, {65, 0x0800}, {66, 0x0801}, {68, 0x6A03}, {80, 0x4A30}, {85, 0x0835},
                                                             {86, 0x0836}, {87, 0x0837}, {91, 0x083B}, {92, 0x083C}, {93, 0x4A4F}, {94, 0x2A3E}, {104, 0x2A48}, {117, 0x0855}, {75, 0x080A}, {190, 0xD608}, {142, 0x3009}};
    static constexpr std::uint8_t kSizes[] = {
        0, 0, 2, 255, 1, 1, 1, 1, 1, 1, 1, 1, 255, 1, 1, 255, 2, 2, 2, 2, 4, 2, 2, 255, 1, 1, 2, 2, 2, 1, 2, 2,   // 0
        2, 2, 2, 2, 2, 1, 2, 2, 2, 2, 2, 2, 1, 2, 2, 2, 2, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,           // 32
        0, 1, 1, 1, 255, 2, 4, 1, 2, 3, 255, 1, 0, 0, 0, 0, 2, 255, 255, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 2, 1, 3,   // 64
        2, 2, 1, 1, 1, 1, 1, 255, 1, 255, 255, 2, 255, 2, 2, 0, 0, 0, 0, 0, 0, 1, 1, 1, 255, 2, 2, 2, 2, 0, 0, 0, // 96
        0, 0, 0, 1, 1, 255, 3, 3, 1, 1, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2,         // 128: a section's
    };
    const auto it = same.find(n);
    return {it == same.end() ? std::uint16_t{0} : it->second, n < std::size(kSizes) ? kSizes[n] : std::uint8_t{255}, n < std::size(kSizes) || n == 190};
}

/// Each order in `b` to `see`: its number, and what follows it.
template <class See> void orders(Bytes b, bool old, const See& see) {
    for (std::size_t at = 0; at + (old ? 1 : 2) <= b.size();) {
        std::uint32_t is = 0;
        std::size_t size = 0;
        if (old) {
            const Old o = old_order(b[at]);
            if (!o.known) return;
            is = o.is, size = o.size, ++at;
            if (size == 255 && is != 0xD608) size = at8(b, at++);
        } else {
            is = le16(b, at), at += 2;
            constexpr std::uint8_t kSizes[] = {1, 1, 2, 4, 2, 2, 0, 3};
            size = kSizes[is >> 13];
            if (is >> 13 == 6 && is != 0xD608) { size = at8(b, at++); if (is == 0xC615 && size == 255) { size = 1 + at8(b, at) * std::size_t{4}; size += 1 + at8(b, at + size) * std::size_t{3}; } }
        }
        if (is == 0xD608) { size = le16(b, at), at += 2; if (size > 0) --size; }
        see(is, part(b, at, size));
        at += size;
    }
}

[[nodiscard]] std::string code_page_of(std::uint32_t language) {
    static const std::map<std::uint32_t, std::uint32_t> pages{{0x19, 1251}, {0x22, 1251}, {0x23, 1251}, {0x02, 1251}, {0x2F, 1251}, {0x05, 1250}, {0x0E, 1250}, {0x15, 1250}, {0x18, 1250}, {0x1A, 1250}, {0x1B, 1250}, {0x24, 1250},
                                                             {0x08, 1253}, {0x1F, 1254}, {0x0D, 1255}, {0x01, 1256}, {0x25, 1257}, {0x26, 1257}, {0x27, 1257}};   // (Japanese and Chinese have letters of two bytes: not here)
    const auto it = pages.find(language & 0x3FF);
    return code_page(it == pages.end() ? 1252 : it->second);
}

[[nodiscard]] std::u16string units(const std::string& s) {   // (one unit a letter: what comes from a table of 256 has no others)
    std::u16string out;
    for (std::size_t i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i]);
        const std::size_t n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        char32_t v = n == 1 ? c : c & (0x7F >> n);
        for (std::size_t k = 1; k < n && i + k < s.size(); ++k) v = v << 6 | (static_cast<unsigned char>(s[i + k]) & 63);
        out += static_cast<char16_t>(v), i += n;
    }
    return out;
}

} // namespace

DocFile::DocFile(Bytes file) {
    if (Ole::is(file)) {
        const Ole o(file);
        if (o.has("EncryptedPackage")) throw Trouble("This document is locked with a password.");
        held_ = o.read("WordDocument"), data_ = o.read("Data"), main_ = bytes(held_);
        if (main_.size() < 0x200) throw Trouble("This Word document is damaged: its text can't be found.");
        old_ = le16(main_, 2) < 105;
        if (!old_) tables_ = o.read(le16(main_, 10) & 0x200 ? "1Table" : "0Table");
    } else main_ = file, old_ = true;
    if (le16(main_, 10) & 0x100) throw Trouble("This document is locked with a password.");
    about_ = old_ ? main_ : bytes(tables_);
    if (old_) charset_ = code_page_of(le16(main_, 6));

    std::size_t at = 0;
    for (int i = 0; i < kStories; ++i) { const std::size_t n = le32(main_, (old_ ? 0x34 : 0x4C) + static_cast<std::size_t>(i) * 4); stories_[i] = {at, at + n}, at += n; }
    read_letters();
    for (auto& [from, to] : stories_) from = std::min(from, letters_.size()), to = std::min(to, letters_.size());
    if (le16(main_, 0) == 0xA5DB) return;   // Word 2: its letters, and nothing about them
    read_runs(12, false, looks_);
    read_runs(13, true, paras_);
    read_styles();
    read_fonts();
    if (!old_) read_lists();
}

Bytes DocFile::table(int n) const {
    const std::size_t i = (old_ ? 0x58 : 0x9A) + static_cast<std::size_t>(n) * 8;
    if (old_ ? n > 33 || le16(main_, 0) == 0xA5DB : false) return {};
    return part(about_, le32(main_, i), le32(main_, i + 4));
}

DocFile::Places DocFile::places(int n, std::size_t each) const {
    const Bytes b = table(n);
    Places out;
    if (b.size() < 4) return out;
    const std::size_t count = (b.size() - 4) / (4 + each);
    for (std::size_t i = 0; i <= count; ++i) out.at.push_back(le32(b, i * 4));
    for (std::size_t i = 0; i < count; ++i) out.of.push_back(part(b, (count + 1) * 4 + i * each, each));
    return out;
}

void DocFile::read_letters() {
    std::vector<Bytes> also;
    Bytes list;
    const Bytes all = table(33);
    for (std::size_t at = 0; at < all.size() && list.empty();) {
        if (all[at] == 1) also.push_back(part(all, at + 3, le16(all, at + 1))), at += 3 + le16(all, at + 1);
        else if (all[at] == 2) list = part(all, at + 5, le32(all, at + 1)); else break;
    }
    const std::size_t count = list.size() < 16 ? 0 : (list.size() - 4) / 12;
    if (count == 0) {   // in one piece
        const std::size_t from = le32(main_, 0x18), to = std::min<std::size_t>(le32(main_, 0x1C), main_.size());
        if (to > from) pieces_.push_back({0, to - from, from, false, {}});
    }
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t from = le32(list, i * 4), to = le32(list, i * 4 + 4), e = (count + 1) * 4 + i * 8;
        const std::uint32_t at = le32(list, e + 2), more = le16(list, e + 6);
        if (to <= from || (!pieces_.empty() && from != pieces_.back().to) || (pieces_.empty() && from != 0)) continue;
        const bool narrow = old_ || at & 0x40000000;
        pieces_.push_back({from, to, old_ ? at : narrow ? (at & 0x3FFFFFFF) / 2 : at & 0x3FFFFFFF, !narrow, more & 1 && more >> 1 < also.size() ? also[more >> 1] : Bytes{}});
    }
    for (auto& p : pieces_) {
        const std::size_t n = p.to - p.from;
        const Bytes b = part(main_, p.at, p.wide ? n * 2 : n);
        p.from = letters_.size();
        if (letters_.size() > main_.size()) { p.to = p.from; continue; }   // (no file has more of them than bytes)
        if (p.wide) for (std::size_t i = 0; i + 1 < b.size(); i += 2) letters_ += static_cast<char16_t>(le16(b, i));
        else {
            const std::u16string s = units(xml::from_charset(text(b), charset_));
            if (s.size() == b.size()) letters_ += s; else for (const auto c : b) letters_ += static_cast<char16_t>(c);
        }
        p.to = letters_.size();
    }
}

void DocFile::read_runs(int table_, bool paragraphs, std::vector<Run>& to) {
    // pages of 512 bytes: places in the file, and what is said of what is between them
    for (const Bytes n : places(table_, old_ ? 2 : 4).of) {
        const Bytes page = part(main_, (old_ ? le16(n, 0) : le32(n, 0) & 0x3FFFFF) * std::size_t{512}, 512);
        const std::size_t count = at8(page, 511), each = paragraphs ? old_ ? 7 : 13 : 1;
        for (std::size_t i = 0; i < count && (count + 1) * 4 + count * each < 511; ++i) {
            Run r{le32(page, i * 4), le32(page, i * 4 + 4), {}};
            if (const std::size_t at = at8(page, (count + 1) * 4 + i * each) * std::size_t{2}; at > 0) {
                const std::size_t size = at8(page, at);
                r.says = !paragraphs ? part(page, at + 1, size) : size > 0 ? part(page, at + 1, size * 2 - 1) : part(page, at + 2, at8(page, at + 1) * std::size_t{2});
            }
            if (r.to > r.from) to.push_back(r);
        }
    }
    std::ranges::stable_sort(to, {}, &Run::from);
}

const DocFile::Run* DocFile::run(const std::vector<Run>& runs, std::size_t at) {
    auto it = std::ranges::upper_bound(runs, at, {}, &Run::from);
    return it == runs.begin() || at >= (--it)->to ? nullptr : &*it;
}
const DocFile::Piece* DocFile::piece(std::size_t at) const {
    auto it = std::ranges::upper_bound(pieces_, at, {}, &Piece::from);
    while (it != pieces_.begin()) if (--it; at < it->to) return &*it; else if (it->to > it->from) break;
    return nullptr;
}

void DocFile::say(Bytes says, DocLook& l, const DocLook& usual) const {
    orders(says, old_, [&](std::uint32_t is, Bytes v) {
        const auto toggled = [&](bool was) { const auto n = at8(v, 0); return n == 0x80 ? was : n == 0x81 ? !was : n != 0; };
        switch (is) {
        case 0x4A30: if (const DocStyle& s = style(le16(v, 0)); s.letters) { const DocLook was = l; l = s.look, l.special = was.special, l.picture = was.picture, l.gone = was.gone, l.fresh = was.fresh, l.object = was.object, l.bold |= usual.bold, l.italic |= usual.italic; if (l.font == 0) l.font = usual.font; } break;
        case 0x0835: l.bold = toggled(usual.bold); break;
        case 0x0836: l.italic = toggled(usual.italic); break;
        case 0x0837: case 0x2A53: l.strike = toggled(usual.strike); break;
        case 0x083B: l.caps = toggled(usual.caps); break;
        case 0x083C: l.hidden = toggled(usual.hidden); break;
        case 0x2A3E: l.under = at8(v, 0) != 0 && at8(v, 0) != 5; break;
        case 0x2A48: l.lift = at8(v, 0) == 1 ? 1 : at8(v, 0) == 2 ? -1 : 0; break;
        case 0x2A0C: l.mark = at8(v, 0) != 0; break;
        case 0x4A4F: l.font = le16(v, 0); break;
        case 0x0800: l.gone = at8(v, 0) != 0; break;
        case 0x0801: l.fresh = at8(v, 0) != 0; break;
        case 0x0855: l.special = at8(v, 0) != 0; break;
        case 0x080A: l.object = at8(v, 0) != 0; break;
        case 0x6A03: l.picture = le32(v, 0), l.special = true; break;
        case 0x6A09: l.sign = le32(v, 0), l.special = true; break;
        default: break;
        }
    });
}

void DocFile::say(Bytes says, DocPara& p) const {
    orders(says, old_, [&](std::uint32_t is, Bytes v) {
        const bool on = at8(v, 0) != 0;
        switch (is) {
        case 0x4600: p.style = le16(v, 0); break;
        case 0x2403: case 0x2461: p.side = at8(v, 0) == 1 ? 'c' : at8(v, 0) == 2 ? 'r' : 'l'; break;
        case 0x2407: p.new_page = on; break;
        case 0x260A: p.level = static_cast<int>(at8(v, 0)); break;
        case 0x460B: p.list = static_cast<int>(le16(v, 0)); break;
        case 0x2640: p.outline = static_cast<int>(at8(v, 0)); break;
        case 0x2416: p.in_table = on, p.deep = std::max(p.deep, on ? 1 : 0); break;
        case 0x2417: p.row_ends = on; break;
        case 0x6649: p.deep = static_cast<int>(std::min(le32(v, 0), 100u)), p.in_table = p.deep > 0; break;
        case 0x244B: p.inner_cell = on; break;
        case 0xD608: p.columns = v; break;
        default: break;
        }
    });
}

DocPara DocFile::para(std::size_t at) const {
    DocPara p;
    const Piece* const in = piece(at);
    if (!in) return p;
    const Run* const r = run(paras_, in->at + (at - in->from) * (in->wide ? 2 : 1));
    if (r && r->says.size() >= 2) {
        const std::uint32_t n = le16(r->says, 0);
        p = style(n).para, p.style = n;
        say(r->says.subspan(2), p);
    }
    say(in->also, p);
    return p;
}

std::pair<DocLook, std::size_t> DocFile::look(std::size_t at, std::uint32_t style_) const {
    const DocLook& usual = style(style_).look;
    DocLook l = usual;
    const Piece* const in = piece(at);
    if (!in) return {l, letters_.size()};
    const std::size_t each = in->wide ? 2 : 1, there = in->at + (at - in->from) * each;
    const Run* const r = run(looks_, there);
    if (!r) return {l, at + 1};
    say(r->says, l, usual);
    say(in->also, l, usual);
    return {l, std::min(in->to, at + std::max<std::size_t>(1, (r->to - there + each - 1) / each))};
}

void DocFile::read_styles() {
    const Bytes b = table(1);
    const std::size_t head = le16(b, 0), base = le16(b, 4);
    std::size_t at = 2 + head;
    for (std::uint32_t i = 0, n = le16(b, 2); i < n && at + 2 <= b.size(); ++i) {
        const Bytes s = part(b, at + 2, le16(b, at));
        at += 2 + le16(b, at);
        DocStyle& t = styles_.emplace_back();
        if (s.size() < base + 2 || base < 6) continue;
        t.is = le16(s, 0) & 0xFFF, t.based = le16(s, 2) >> 4;
        const std::uint32_t kind = le16(s, 2) & 15, says = le16(s, 4) & 15;
        const std::size_t letters = old_ ? at8(s, base) : le16(s, base);
        t.name = lower(old_ ? xml::from_charset(text(part(s, base + 1, letters)), charset_) : wide(part(s, base + 2, letters * 2)));
        std::size_t in = old_ ? base + 1 + letters + 1 : base + 2 + letters * 2 + 2;
        const auto next = [&] { in += in & 1; const Bytes v = part(s, in + 2, le16(s, in)); in += 2 + le16(s, in); return v; };
        if (kind == 1 && says > 0) { t.of_para = next(); if (t.of_para.size() >= 2) t.of_para = t.of_para.subspan(2); if (says > 1) t.of_letters = next(); }
        else if (kind == 2 && says > 0) t.of_letters = next(), t.letters = true;
        if (t.is >= 1 && t.is <= 9) t.heading = static_cast<int>(t.is);
        t.title = t.is == 62;
        t.contents = t.is >= 19 && t.is <= 27;
        t.quote = t.name.contains("quote") || t.name == "block text";
        t.code = t.name.contains("source code") || t.name.contains("html preformatted") || t.name == "code" || t.name == "macro text" || t.name.contains("verbatim") || t.name.contains("plain text");
    }
    // each with what it is based on
    for (auto& s : styles_) {
        std::vector<const DocStyle*> chain{&s};
        while (chain.size() < 12 && chain.back()->based < styles_.size()) chain.push_back(&styles_[chain.back()->based]);
        DocLook look;
        DocPara para;
        for (std::size_t i = chain.size(); i-- > 0;) {
            const DocLook usual = look;
            say(chain[i]->of_letters, look, usual);
            say(chain[i]->of_para, para);
            if (s.heading == 0 && chain[i]->heading > 0) s.heading = chain[i]->heading;
        }
        s.look = look, s.para = para;
    }
}

void DocFile::read_fonts() {
    const Bytes b = table(15);
    for (std::size_t at = old_ ? 2 : 4; at < b.size() && fonts_.size() < 5000;) {
        const Bytes f = part(b, at, 1 + std::size_t{b[at]});
        at += f.size();
        std::string name = old_ ? std::string(text(part(f, 6, f.size()))) : wide(part(f, 40, f.size()));
        fonts_.push_back(name.substr(0, name.find('\0')));
    }
}

std::size_t DocFile::read_level(Bytes b, std::size_t at, Lists::Level& to) const {
    static const std::map<std::uint32_t, const char*> formats{{1, "upperRoman"}, {2, "lowerRoman"}, {3, "upperLetter"}, {4, "lowerLetter"}, {22, "decimalZero"}, {23, "bullet"}, {255, "none"}};
    to.start = static_cast<int>(std::min(le32(b, at), 1'000'000u));
    const auto it = formats.find(at8(b, at + 4));
    to.format = it == formats.end() ? "decimal" : it->second;
    at += 28 + std::size_t{at8(b, at + 24)} + at8(b, at + 25);
    const std::size_t n = le16(b, at);
    const Bytes s = part(b, at + 2, n * 2);
    to.text.clear();
    for (std::size_t i = 0; i + 1 < s.size(); i += 2) if (const auto c = le16(s, i); c < 9) to.text += "%" + std::to_string(c + 1); else to.text += wide(part(s, i, 2));
    return at + 2 + n * 2;
}

void DocFile::read_lists() {
    // a list's levels come after the table of all lists; a paragraph names a second table, that names the list and changes it
    std::map<std::uint32_t, Lists::Levels> shapes;
    const Bytes list = part(about_, le32(main_, 0x2E2), about_.size()), use = part(about_, le32(main_, 0x2EA), about_.size());
    if (le32(main_, 0x2E6) == 0 || le32(main_, 0x2EE) == 0) return;
    const std::size_t count = le16(list, 0);
    std::size_t at = 2 + count * 28;
    for (std::size_t i = 0; i < count && at < list.size(); ++i) {
        auto& levels = shapes[le32(list, 2 + i * 28)];
        for (std::size_t l = 0; l < (at8(list, 2 + i * 28 + 26) & 1 ? 1u : 9u); ++l) at = read_level(list, at, levels[l]);
    }
    const std::size_t uses = std::min<std::size_t>(le32(use, 0), use.size() / 16);
    at = 4 + uses * 16;
    for (std::size_t i = 0; i < uses; ++i) {
        const std::uint32_t id = le32(use, 4 + i * 16);
        const std::string name = std::to_string(i + 1);
        Lists::Levels levels = shapes[id];
        bool own = false;
        at += 4;
        for (std::uint32_t k = 0; k < at8(use, 4 + i * 16 + 12) && at < use.size(); ++k) {
            const std::uint32_t start = le32(use, at), how = le32(use, at + 4);
            Lists::Level& l = levels[std::min(how & 15, 8u)];
            at += 8;
            if (how & 32) at = read_level(use, at, l);
            else if (how & 16) l.start = static_cast<int>(std::min(start, 1'000'000u));
            own = own || how & 16;
        }
        lists.of[name] = levels, lists.shape[name] = own ? "own " + name : std::to_string(id);
    }
}

bool DocFile::page_ends(std::size_t at) const {
    const Places p = places(6, 12);
    for (std::size_t i = 1; i < p.of.size(); ++i) {
        if (p.at[i] != at + 1) continue;
        const std::size_t there = le32(p.of[i], 2);
        bool ends = true;
        if (there < main_.size()) orders(part(main_, there + 2, le16(main_, there)), old_, [&](std::uint32_t is, Bytes v) { if (is == 0x3009) ends = at8(v, 0) != 0; });
        return ends;
    }
    return true;
}

} // namespace eemacs::office
