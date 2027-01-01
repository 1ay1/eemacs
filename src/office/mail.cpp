// eemacs::office — letters: one (.eml), or a box of them (.mbox).

#include <eemacs/office/office.hpp>

#include "kinds.hpp"
#include "markup.hpp"
#include "xml.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <utility>

namespace eemacs::office {

namespace {

constexpr int kPiece = 500;   // how many letters a list shows at a time

/// The line `s` starts with, and `s` behind it.
[[nodiscard]] std::string_view line_of(std::string_view& s) {
    const auto e = s.find('\n');
    std::string_view l = s.substr(0, e);
    s.remove_prefix(e == s.npos ? s.size() : e + 1);
    if (l.ends_with('\r')) l.remove_suffix(1);
    return l;
}
/// What is said is Latin when it isn't UTF-8, and nobody said what it is.
[[nodiscard]] std::string readable(std::string_view s, const std::string& charset) {
    if (!charset.empty() && lower(charset) != "us-ascii" && lower(charset) != "utf-8") return xml::from_charset(s, charset);
    bool fine = true;
    for (std::size_t i = 0; i < s.size() && fine; ++i) {
        const auto c = static_cast<unsigned char>(s[i]);
        const std::size_t more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : 9;
        fine = more < 9 && i + more < s.size();
        for (std::size_t k = 1; fine && k <= more; ++k) fine = (static_cast<unsigned char>(s[i + k]) & 0xC0) == 0x80;
        i += fine ? more : 0;
    }
    return fine ? std::string(s) : xml::from_charset(s, "windows-1252");
}
/// "=?utf-8?B?...?=" in a header as what it says.
[[nodiscard]] std::string said(std::string_view s) {
    std::string out;
    bool after = false;   // spaces between two of them are none
    while (!s.empty()) {
        const auto a = s.find("=?");
        const auto q1 = a == s.npos ? a : s.find('?', a + 2), q2 = q1 == s.npos ? q1 : s.find('?', q1 + 1), e = q2 == s.npos ? q2 : s.find("?=", q2 + 1);
        if (e == s.npos) break;
        const std::string_view gap = s.substr(0, a), how = s.substr(q1 + 1, q2 - q1 - 1);
        if (!after || gap.find_first_not_of(" \t\r\n") != gap.npos) out += readable(gap, "");
        std::string in(s.substr(q2 + 1, e - q2 - 1)), charset(s.substr(a + 2, q1 - a - 2));
        if (lower(how) == "b") in = base64(in);
        else { std::ranges::replace(in, '_', ' '); in = quoted_printable(in); }
        out += readable(in, charset.substr(0, charset.find('*')));
        after = true;
        s.remove_prefix(e + 2);
    }
    out += readable(s, "");
    std::erase_if(out, [](char c) { return static_cast<unsigned char>(c) < 32 && c != '\t'; });
    return trimmed(out);
}

struct Headers {
    std::vector<std::pair<std::string, std::string>> all;   // name in small letters, and what follows on one line
    [[nodiscard]] std::string raw(std::string_view name) const { for (const auto& [n, v] : all) if (n == name) return v; return {}; }
    [[nodiscard]] std::string at(std::string_view name) const { return said(raw(name)); }
    /// Every one of that name.
    [[nodiscard]] std::string every(std::string_view name) const { std::string out; for (const auto& [n, v] : all) if (n == name) out += (out.empty() ? "" : ", ") + v; return said(out); }
};
/// The headers `s` starts with; `s` goes to what is behind them.
[[nodiscard]] Headers headers(std::string_view& s) {
    Headers h;
    while (!s.empty() && h.all.size() < 2000) {
        std::string_view rest = s;
        const std::string_view l = line_of(rest);
        if (l.empty()) { s = rest; break; }
        if ((l[0] == ' ' || l[0] == '\t') && !h.all.empty()) { if (h.all.back().second.size() < 200'000) (h.all.back().second += ' ') += trimmed(l); s = rest; continue; }
        const auto colon = l.find(':');
        if (colon == l.npos || colon == 0 || l.substr(0, colon).find_first_of(" \t") < trimmed(l.substr(0, colon)).size()) {
            if (h.all.empty() && (l.starts_with("From ") || l.starts_with(">From "))) { s = rest; continue; }
            break;   // no header: the words begin without an empty line
        }
        h.all.emplace_back(lower(trimmed(l.substr(0, colon))), trimmed(l.substr(colon + 1)));
        s = rest;
    }
    return h;
}
/// "text/plain; charset=x; name*0*=utf-8''a%20b": the first word small, and its parts.
struct Kind { std::string is; std::map<std::string, std::string> with; };
[[nodiscard]] Kind kind(std::string_view s) {
    Kind k;
    std::size_t i = std::min(s.find(';'), s.size());
    k.is = lower(trimmed(s.substr(0, i)));
    std::map<std::string, std::string> pieces;
    while (i < s.size()) {
        const auto eq = s.find('=', ++i);
        if (eq == s.npos) break;
        std::string name = lower(trimmed(s.substr(i, eq - i))), v;
        i = std::min(s.find_first_not_of(" \t", eq + 1), s.size());
        if (i < s.size() && s[i] == '"') { for (++i; i < s.size() && s[i] != '"'; ++i) { if (s[i] == '\\' && i + 1 < s.size()) ++i; v += s[i]; } i = std::min(s.find(';', i), s.size()); }
        else { const auto e = std::min(s.find(';', i), s.size()); v = trimmed(s.substr(i, e - i)), i = e; }
        if (const auto star = name.find('*'); star != name.npos) pieces[name] = v;
        else k.with[name] = said(v);
    }
    for (std::size_t n = 0; const auto& [name, v] : pieces) {   // in order: *0* *1* ...
        if (++n > 100) break;
        const std::string whole = name.substr(0, name.find('*'));
        std::string t = v;
        if (name.ends_with('*')) {
            const auto a = t.find('\''), b = a == t.npos ? a : t.find('\'', a + 1);
            if (b != t.npos) k.with[whole + " in"] = t.substr(0, a), t.erase(0, b + 1);
            std::ranges::replace(t, '%', '=');
            t = quoted_printable(t);
        }
        k.with[whole + " all"] += t;
    }
    for (const auto* w : {"name", "filename"}) if (const auto it = k.with.find(std::string(w) + " all"); it != k.with.end()) { const std::string in = k.with[std::string(w) + " in"]; k.with[w] = readable(it->second, in); }
    return k;
}

struct Part {
    Kind             type, place;
    std::string      how, id, address;   // how it is written; its names for the others
    std::string_view in;
    std::string      subject;     // of a letter in this one
    std::vector<Part*> parts;
    [[nodiscard]] std::string open() const { return how == "base64" ? base64(in) : how == "quoted-printable" ? quoted_printable(in) : std::string(in); }
    [[nodiscard]] std::string words() const { const auto c = type.with.find("charset"); return readable(open(), c == type.with.end() ? "" : c->second); }
    [[nodiscard]] std::string name() const {
        for (const Kind* k : {&place, &type}) for (const char* w : {"filename", "name"}) if (const auto it = k->with.find(w); it != k->with.end() && !trimmed(it->second).empty()) return trimmed(it->second);
        return {};
    }
    [[nodiscard]] bool attached() const { return parts.empty() && (place.is == "attachment" || !name().empty() || !type.is.starts_with("text/")); }
};

struct Letter {
    Headers          head;
    std::deque<Part> all;      // the first is the letter itself
    std::vector<Part*> leaves;   // those with something in them, in order

    explicit Letter(std::string_view s) { head = headers(s); read(head, s, 0, "text/plain"); }
    Part* read(const Headers& h, std::string_view in, int deep, std::string_view otherwise) {
        Part& p = all.emplace_back();
        p.type = kind(h.raw("content-type")), p.place = kind(h.raw("content-disposition"));
        if (p.type.is.empty() || !p.type.is.contains('/')) p.type.is = otherwise;
        p.how = lower(trimmed(h.raw("content-transfer-encoding"))), p.in = in;
        p.id = h.raw("content-id"), p.address = h.raw("content-location");
        if (p.id.starts_with('<')) p.id = p.id.substr(1, p.id.find('>') - 1);
        if (const std::string edge = p.type.with["boundary"]; p.type.is.starts_with("multipart/") && !edge.empty() && deep < 20) {
            const std::string line = "--" + edge;
            std::size_t from = std::string_view::npos;
            for (std::size_t at = 0; (at = in.find(line, at)) != in.npos && all.size() < 2000;) {
                if (at > 0 && in[at - 1] != '\n') { at += line.size(); continue; }
                if (from != in.npos) { one(p, in.substr(from, at - from), deep); from = in.npos; }
                const auto e = in.find('\n', at);
                if (in.substr(at + line.size()).starts_with("--") || e == in.npos) break;
                at = from = e + 1;
            }
            if (from != in.npos) one(p, in.substr(from), deep);   // it ends early
        }
        if (p.parts.empty()) leaves.push_back(&p);
        if (p.type.is == "message/rfc822") { std::string_view s = in; p.subject = headers(s).at("subject"); }
        return &p;
    }
    void one(Part& p, std::string_view in, int deep) {
        if (in.ends_with('\n')) in.remove_suffix(1);
        if (in.ends_with('\r')) in.remove_suffix(1);
        const Headers h = headers(in);
        p.parts.push_back(read(h, in, deep + 1, p.type.is == "multipart/digest" ? "message/rfc822" : "text/plain"));
    }
};

/// "Mon, 1 Jan 2024 10:00:00 +0100" as "2024-01-01 10:00", so that a list of them can be read; as it is when it's something else.
[[nodiscard]] std::string moment(const std::string& s, bool zone) {
    static constexpr std::string_view kMonths = "janfebmaraprmayjunjulaugsepoctnovdec";
    char month[4] = {}, where[8] = {};
    int d = 0, y = 0, h = 0, m = 0;
    std::string_view t = s;
    if (const auto c = t.find(','); c != t.npos && c < 12) t.remove_prefix(c + 1);
    std::string z(t.substr(0, 60));
    if (std::sscanf(z.c_str(), " %2d %3[A-Za-z]%*[^0-9]%4d %2d:%2d", &d, month, &y, &h, &m) < 3) return s;
    const auto at = kMonths.find(lower(month));
    if (at == kMonths.npos || at % 3 != 0 || std::strlen(month) != 3) return s;
    if (y < 100) y += y < 70 ? 2000 : 1900;
    if (const auto p = z.find_first_of("+-"); zone && p != z.npos) std::sscanf(z.c_str() + p, "%5[-+0-9]", where);
    char out[64];
    std::snprintf(out, sizeof out, "%04d-%02d-%02d %02d:%02d%s%s", y, static_cast<int>(at / 3) + 1, d, h, m, where[0] ? " " : "", where);
    return out;
}

/// Where in a box its letters are.
[[nodiscard]] std::vector<std::string_view> letters_in(std::string_view box) {
    std::vector<std::string_view> out;
    std::size_t from = box.npos;
    const auto starts = [&](std::size_t at) {   // "From " is a word too: a header follows it here, or a time and a year are in it
        std::string_view s = box.substr(at, 4000);
        if (!s.starts_with("From ")) return false;
        const std::string_view first = line_of(s), next = line_of(s);
        const auto digit = [&](std::size_t i) { return i < first.size() && first[i] >= '0' && first[i] <= '9'; };
        const auto clock = first.find(':');
        if (clock != first.npos && digit(clock - 1) && digit(clock + 1) && digit(clock + 2) && first.size() > clock + 8 && digit(first.size() - 1)) return true;
        const auto c = next.find(':');
        return next.starts_with(">From ") || (c != next.npos && c > 0 && next.substr(0, c).find_first_of(" \t<>(\"") == next.npos);
    };
    for (std::size_t at = std::min(box.find_first_not_of("\r\n"), box.size()); at < box.size();) {
        if (starts(at)) { if (from != box.npos) out.push_back(box.substr(from, at - from)); from = at; }
        else if (from == box.npos) break;   // one letter, not a box
        at = box.find("\nFrom ", at);
        if (at == box.npos) break;
        ++at;
    }
    if (from != box.npos) out.push_back(box.substr(from));
    return out;
}

/// Plain words: their lines stay lines, > is a quote, and what is set in columns stays in them.
[[nodiscard]] std::string plain(const Lines& in, bool flowed, int deep = 0) {
    Page page;
    for (std::size_t i = 0; i < in.size();) {
        if (blank(in[i])) { ++i; continue; }
        if (in[i].starts_with('>') && deep < 20) {
            Lines quote;
            for (; i < in.size() && in[i].starts_with('>'); ++i) quote.push_back(in[i].substr(in[i].starts_with("> ") ? 2 : 1));
            page.block(under(plain(quote, flowed, deep + 1), "> "));
            continue;
        }
        const std::size_t from = i;
        std::size_t set = 0;
        while (i < in.size() && !blank(in[i]) && (!in[i].starts_with('>') || deep >= 20)) { const std::string& l = in[i++]; if (l.starts_with("  ") || l.find("   ", indent(l)) != l.npos || l.starts_with("diff ") || l.starts_with("@@ ") || l.starts_with("+--") || l.starts_with('|')) ++set; }
        if (set * 2 > i - from) { page.code(joined(moved(in, from, i))); continue; }
        Words w;
        for (std::size_t k = from; k < i; ++k) {
            if (k > from) w.add(flowed && in[k - 1].ends_with(' ') && in[k - 1] != "-- " ? "" : "\n");
            const std::string_view l = in[k];
            for (std::size_t a = 0, b = 0; b <= l.size();) {
                const std::size_t n = b < l.size() && (b == 0 || !std::isalnum(static_cast<unsigned char>(l[b - 1]))) ? web_address(l.substr(b)) : 0;
                if (n == 0 && b < l.size()) { ++b; continue; }
                w.add(l.substr(a, b - a));
                if (b == l.size()) break;
                Look to;
                to.link = l.substr(b, n);
                w.add(to.link, to);
                a = b += n;
            }
        }
        page.paragraph(w.take());
    }
    return page.take();
}

struct Shown {
    Letter&   letter;
    Pictures& pictures;
    bool      boxed, far = false;   // far: some of its pictures are on the web
    std::vector<const Part*> used;

    [[nodiscard]] std::string page_of(const Part& p) {
        const auto to = [](const std::string& href) { return web_address(href) > 0 ? href : std::string(); };
        const auto picture = [&](const std::string& src) {
            if (src.starts_with("data:")) { const auto c = src.find("base64,"); return c == src.npos ? std::string() : pictures.keep(base64(std::string_view(src).substr(c + 7))); }
            for (const Part* l : letter.leaves) if (!src.empty() && l->address == src) { used.push_back(l); return pictures.keep(l->open()); }   // a saved web page
            if (!src.starts_with("cid:")) { far = far || web_address(src) > 0; return std::string(); }
            std::string id = src.substr(4);
            std::ranges::replace(id, '%', '=');
            id = quoted_printable(id);
            for (const Part* l : letter.leaves) if (l->id == id) { used.push_back(l); return pictures.keep(l->open()); }
            return std::string();
        };
        return web_letter(p.words(), to, picture);
    }
    [[nodiscard]] std::string words_of(const Part& p) {
        const auto flowed = p.type.with.find("format");
        const bool joins = flowed != p.type.with.end() && lower(flowed->second) == "flowed";
        std::string t = p.words();
        Lines in;
        for (std::string_view s = t; !s.empty();) {
            std::string_view l = line_of(s);
            if (boxed) if (const auto q = l.find_first_not_of('>'); q != l.npos && q > 0 && l.substr(q).starts_with("From ")) l.remove_prefix(1);
            Lines one = lines(l);   // (tabs)
            std::string all = one.empty() ? std::string() : std::move(one[0]);
            if (joins) { if (all.starts_with(' ')) all.erase(0, 1); if (l.ends_with(' ') && !blank(l)) all += ' '; }
            in.push_back(std::move(all));
        }
        return plain(in, joins);
    }
    /// What there is to read in `p`.
    void show(const Part& p, Page& page) {
        if (p.parts.empty()) {
            if (p.attached()) return;
            used.push_back(&p);
            page.block(p.type.is == "text/html" ? page_of(p) : words_of(p));
            return;
        }
        if (p.type.is == "multipart/encrypted") return page.paragraph("*This letter is encrypted: it can't be read here.*");
        if (p.type.is != "multipart/alternative") { for (const Part* k : p.parts) show(*k, page); return; }
        // the same said in several ways: the last is the fullest, if it can be shown
        for (auto k = p.parts.rbegin(); k != p.parts.rend(); ++k) {
            Page one;
            show(**k, one);
            if (const std::string md = one.take(); !md.empty()) { page.block(md); for (const Part* q : p.parts) if (q->type.is.starts_with("text/") && q->name().empty()) used.push_back(q); return; }
        }
    }
};

[[nodiscard]] std::string part_name(const Part& p, std::size_t n) {
    std::string s = p.name();
    if (s.empty() && !p.subject.empty()) s = p.subject + ".eml";
    if (const auto slash = s.find_last_of("/\\"); slash != s.npos) s.erase(0, slash + 1);
    std::erase_if(s, [](char c) { return static_cast<unsigned char>(c) < 32 || c == 127; });
    while (s.starts_with('.') || s.starts_with(' ')) s.erase(0, 1);
    while (s.size() > 200) { s.pop_back(); while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back(); }
    if (!s.empty()) return s;
    const std::string sub = language(p.type.is.substr(std::min(p.type.is.find('/') + 1, p.type.is.size())));
    return "part-" + std::to_string(n + 1) + (p.type.is == "text/plain" || p.type.is.starts_with("message/delivery") ? ".txt" : p.type.is == "message/rfc822" ? ".eml" : sub.empty() || sub == "octet-stream" ? "" : "." + sub.substr(0, 12));
}

[[nodiscard]] std::string letter_shown(std::string_view s, bool boxed, Pictures& pictures) {
    Letter l(s);
    if (l.head.all.empty() && !boxed) throw Trouble("This file isn't a letter.");
    Shown shown{l, pictures, boxed, false, {}};
    Page body;
    shown.show(l.all.front(), body);
    Page page;
    const std::string subject = l.head.at("subject");
    page.heading(1, subject.empty() ? "No subject" : escaped(subject));
    Words w;
    const auto about = [&](const char* name, const std::string& v) { if (v.empty()) return; if (!w.empty()) w.add("\n"); w.add(name, Look{.bold = true}); w.add("  " + v); };
    about("From", l.head.at("from"));
    about("To", l.head.every("to"));
    about("Copy to", l.head.every("cc"));
    if (l.head.at("reply-to") != l.head.at("from")) about("Reply to", l.head.at("reply-to"));
    about("Date", moment(l.head.at("date"), true));
    page.paragraph(w.take());
    std::string files;
    for (std::size_t i = 0; i < l.leaves.size(); ++i) {
        const Part& p = *l.leaves[i];
        if (std::ranges::find(shown.used, &p) != shown.used.end() || (p.in.empty() && p.name().empty())) continue;
        const auto size = p.how == "base64" ? p.in.size() / 78 * 57 + p.in.size() % 78 * 3 / 4 : p.in.size();
        files += "- [" + escaped(part_name(p, i)) + "](eemacs:part-" + std::to_string(i) + ") <sub>" + (p.how == "base64" ? "about " : "") + said_size(size) + "</sub>\n";
    }
    if (!files.empty()) { page.paragraph("**Attached files**"); page.block(files); }
    page.block("---");
    const std::string md = body.take();
    page.block(md.empty() ? "*There are no words in this letter.*" : md);
    if (shown.far) page.paragraph("*Pictures this letter would load from the web are left out, so that its sender doesn't learn it was read.*");
    return page.take();
}

[[nodiscard]] std::string_view letter_at(std::string_view t, long n, bool& boxed) {
    const auto all = letters_in(t);
    boxed = !all.empty();
    if (all.empty()) return t;
    if (n < 0 || static_cast<std::size_t>(n) >= all.size()) throw Trouble("This letter isn't there any more.");
    return all[static_cast<std::size_t>(n)];
}

} // namespace

std::string letters(const std::string& file, long from) {
    const File f(file);
    const auto all = letters_in(text(f.all()));
    std::string out = std::to_string(all.size()) + "\n";
    if (all.empty()) { if (blank(text(f.all()).substr(0, 1000))) return out + "*There are no letters in this file.*\n"; throw Trouble("This file isn't a box of letters."); }
    Rows rows{{"Date", "From", "Subject"}};
    for (std::size_t i = static_cast<std::size_t>(std::max(from, 0L)), e = std::min(i + kPiece, all.size()); i < e; ++i) {
        std::string_view s = all[i];
        const Headers h = headers(s);
        std::string who = h.at("from"), what = h.at("subject");
        if (const auto a = who.find('<'); a != who.npos && !trimmed(who.substr(0, a)).empty()) who = trimmed(who.substr(0, a));
        std::erase(who, '"');
        rows.push_back({escaped(moment(h.at("date"), false)), escaped(who), "[" + escaped(what.empty() ? "No subject" : what) + "](eemacs:letter-" + std::to_string(i) + ")"});
    }
    Page page;
    page.table(std::move(rows));
    return out + page.take();
}

std::string letter(const std::string& file, long n, const std::string& cache) {
    const File f(file);
    if (f.all().empty()) return "*This file is empty.*\n";
    Pictures pictures(cache);
    bool boxed = false;
    const std::string_view s = letter_at(text(f.all()), n, boxed);
    return letter_shown(s, boxed, pictures);
}

std::string letter_part(const std::string& file, long n, int part, const std::string& folder) {
    const File f(file);
    bool boxed = false;
    const Letter l(letter_at(text(f.all()), n, boxed));
    if (part < 0 || static_cast<std::size_t>(part) >= l.leaves.size()) throw Trouble("This letter has no such file.");
    const Part& p = *l.leaves[static_cast<std::size_t>(part)];
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    const std::filesystem::path to = std::filesystem::path(folder) / part_name(p, static_cast<std::size_t>(part));
    if (std::filesystem::is_symlink(to, ec)) throw Trouble("The file can't be written: something else has its place.");
    const std::string in = p.open();
    std::ofstream o(to, std::ios::binary);
    if (!o.write(in.data(), static_cast<std::streamsize>(in.size())) || !o.flush()) throw Trouble("The file can't be written: is the disk full?");
    return to.string();
}

} // namespace eemacs::office
