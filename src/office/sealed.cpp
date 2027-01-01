// eemacs::office — certificates and keys (.pem .crt .cer .der .csr .p7b), and .torrent files.

#include "kinds.hpp"
#include "markup.hpp"
#include "xml.hpp"

#include <array>
#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <utility>

namespace eemacs::office {

namespace {

// ── Certificates: DER, a kind, a length and what is in it ────────────────

struct Der {
    std::uint32_t tag = 0;
    Bytes         in, all;   // what it holds; with its head
    explicit operator bool() const { return tag != 0; }
};
/// The one `b` starts with; `b` goes behind it.
[[nodiscard]] Der take(Bytes& b) {
    if (b.size() < 2) { b = {}; return {}; }
    std::size_t head = 2, n = b[1];
    if (n >= 0x80) {
        const std::size_t k = n & 0x7F;
        n = 0;
        if (k == 0 || k > 4 || b.size() < 2 + k) { b = {}; return {}; }
        for (std::size_t i = 0; i < k; ++i) n = n << 8 | b[2 + i];
        head += k;
    }
    if (n > b.size() - head) { b = {}; return {}; }
    const Der d{b[0], b.subspan(head, n), b.first(head + n)};
    b = b.subspan(head + n);
    return d;
}
[[nodiscard]] std::vector<Der> within(Bytes b) { std::vector<Der> out; while (out.size() < 10000) { const Der d = take(b); if (!d) break; out.push_back(d); } return out; }

[[nodiscard]] std::string oid(Bytes b) {
    std::string out;
    std::uint64_t v = 0;
    for (const auto c : b.first(std::min<std::size_t>(b.size(), 60))) {
        v = v << 7 | (c & 0x7F);
        if (c & 0x80) continue;
        if (out.empty()) { const auto a = std::min<std::uint64_t>(v / 40, 2); out = std::to_string(a) + "." + std::to_string(v - a * 40); }
        else out += "." + std::to_string(v);
        v = 0;
    }
    return out;
}
[[nodiscard]] std::string words(const Der& d) {
    if (d.tag == 0x1E) return xml::from_charset(text(d.in), "UTF-16BE");
    if (d.tag == 0x14) return xml::from_charset(text(d.in), "ISO-8859-1");
    std::string s(text(d.in));
    std::erase_if(s, [](char c) { return static_cast<unsigned char>(c) < 32; });
    return s;
}
[[nodiscard]] std::string hex(Bytes b, const char* between = ":") { std::string out; char h[4]; for (const auto c : b.first(std::min<std::size_t>(b.size(), 64))) { std::snprintf(h, sizeof h, "%02X", c); out += (out.empty() ? "" : between) + std::string(h); } return out; }

using Days = std::chrono::sys_days;
struct Moment { std::string said; Days day{}; bool there = false; };
[[nodiscard]] Moment moment(const Der& d) {
    std::string s(text(d.in));
    if (d.tag == 0x17 && s.size() >= 2) s = (s[0] < '5' ? "20" : "19") + s;
    if (s.size() < 12 || !std::ranges::all_of(s.substr(0, 12), [](char c) { return c >= '0' && c <= '9'; })) return {};
    const auto n = [&](std::size_t a, std::size_t k) { return std::atoi(s.substr(a, k).c_str()); };
    const std::chrono::year_month_day day{std::chrono::year(n(0, 4)), std::chrono::month(static_cast<unsigned>(n(4, 2))), std::chrono::day(static_cast<unsigned>(n(6, 2)))};
    if (!day.ok()) return {};
    return {day_said(n(0, 4), n(4, 2), n(6, 2)) + ", " + s.substr(8, 2) + ":" + s.substr(10, 2) + " UTC", Days(day), true};
}

/// Who: the name to call it by, and all of it.
struct Who { std::string name, all; };
[[nodiscard]] Who who(const Der& d) {
    static const std::map<std::string, std::string> kSays{{"2.5.4.3", ""}, {"2.5.4.10", ""}, {"2.5.4.11", ""}, {"2.5.4.7", ""}, {"2.5.4.8", ""}, {"2.5.4.6", ""}, {"1.2.840.113549.1.9.1", ""}};
    Who w;
    std::string firm;
    for (const Der& set : within(d.in)) for (const Der& one : within(set.in)) {
        const auto kv = within(one.in);
        if (kv.size() < 2) continue;
        const std::string is = oid(kv[0].in), v = words(kv[1]);
        if (is == "2.5.4.3") w.name = v;
        if (is == "2.5.4.10" || (firm.empty() && is == "2.5.4.11")) firm = v;
        if (kSays.contains(is) && !v.empty() && v != w.name) w.all += (w.all.empty() ? "" : ", ") + v;
    }
    if (w.name.empty()) w.name = firm;
    return w;
}
[[nodiscard]] std::string key(const Der& info) {   // SubjectPublicKeyInfo
    const auto p = within(info.in);
    if (p.size() < 2) return {};
    const auto a = within(p[0].in);
    const std::string is = a.empty() ? "" : oid(a[0].in), curve = a.size() > 1 && a[1].tag == 6 ? oid(a[1].in) : "";
    if (is == "1.2.840.113549.1.1.1" && p[1].in.size() > 1) {
        Bytes b = p[1].in.subspan(1);
        const auto n = within(take(b).in);
        if (n.empty()) return "RSA";
        Bytes m = n[0].in;
        while (!m.empty() && m[0] == 0) m = m.subspan(1);
        return "RSA, " + std::to_string(m.empty() ? 0 : m.size() * 8 - static_cast<std::size_t>(std::countl_zero(m[0]))) + " bits";
    }
    static const std::map<std::string, std::string> kNames{{"1.2.840.10045.3.1.7", "P-256"}, {"1.3.132.0.34", "P-384"}, {"1.3.132.0.35", "P-521"}, {"1.3.132.0.10", "secp256k1"}, {"1.3.101.112", "Ed25519"}, {"1.3.101.113", "Ed448"}, {"1.2.840.10040.4.1", "DSA"}};
    const auto it = kNames.find(is == "1.2.840.10045.2.1" ? curve : is);
    return it != kNames.end() ? it->second : is == "1.2.840.10045.2.1" ? "elliptic curve" : is;
}

[[nodiscard]] std::string sha256(Bytes b) {
    static constexpr std::array<std::uint32_t, 64> k{
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    std::array<std::uint32_t, 8> h{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::vector<std::uint8_t> m(b.begin(), b.end());
    m.push_back(0x80);
    while (m.size() % 64 != 56) m.push_back(0);
    for (int i = 7; i >= 0; --i) m.push_back(static_cast<std::uint8_t>(std::uint64_t{b.size()} * 8 >> (8 * i)));
    for (std::size_t at = 0; at < m.size(); at += 64) {
        std::array<std::uint32_t, 64> w{};
        for (std::size_t i = 0; i < 16; ++i) w[i] = be32(m, at + 4 * i);
        for (std::size_t i = 16; i < 64; ++i) w[i] = w[i - 16] + (std::rotr(w[i - 15], 7) ^ std::rotr(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (std::rotr(w[i - 2], 17) ^ std::rotr(w[i - 2], 19) ^ w[i - 2] >> 10);
        auto v = h;
        for (std::size_t i = 0; i < 64; ++i) {
            const std::uint32_t a = v[7] + (std::rotr(v[4], 6) ^ std::rotr(v[4], 11) ^ std::rotr(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + k[i] + w[i];
            const std::uint32_t c = (std::rotr(v[0], 2) ^ std::rotr(v[0], 13) ^ std::rotr(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            v = {a + c, v[0], v[1], v[2], v[3] + a, v[4], v[5], v[6]};
        }
        for (std::size_t i = 0; i < 8; ++i) h[i] += v[i];
    }
    std::array<std::uint8_t, 32> out{};
    for (std::size_t i = 0; i < 32; ++i) out[i] = static_cast<std::uint8_t>(h[i / 4] >> (24 - 8 * (i % 4)));
    return hex(out);
}

/// The names it is for, and whether it may vouch for others.
void extensions(const Der& list, std::string& names, bool& vouches) {
    for (const Der& e : within(list.in)) {
        const auto p = within(e.in);
        if (p.size() < 2) continue;
        const std::string is = oid(p[0].in);
        Bytes b = p.back().in;
        if (is == "2.5.29.19") { const auto in = within(take(b).in); vouches = !in.empty() && in[0].tag == 1 && !in[0].in.empty() && in[0].in[0] != 0; }
        if (is != "2.5.29.17") continue;
        for (const Der& n : within(take(b).in)) {
            if (names.size() > 20000) break;
            std::string v = n.tag == 0x87 && n.in.size() == 4 ? std::to_string(n.in[0]) + "." + std::to_string(n.in[1]) + "." + std::to_string(n.in[2]) + "." + std::to_string(n.in[3]) : n.tag == 0x87 ? lower(hex(n.in)) : n.tag == 0x81 || n.tag == 0x82 || n.tag == 0x86 ? words(n) : "";
            if (!v.empty()) names += (names.empty() ? "" : ", ") + v;
        }
    }
}

struct Lined {
    Words w;
    void line(const char* name, const std::string& v, bool code = false) { if (v.empty()) return; if (!w.empty()) w.add("\n"); w.add(name, Look{.bold = true}); w.add("  "); w.add(v, Look{.code = code}); }
};

/// A certificate or, `asks`, the request for one.
[[nodiscard]] bool certificate(Bytes b, bool asks, Page& page, int level) {
    const Der all = take(b);
    const auto outer = within(all.in);
    if (all.tag != 0x30 || outer.size() < 3 || outer[0].tag != 0x30) return false;
    const auto p = within(outer[0].in);
    std::size_t i = 0;
    std::string names;
    bool vouches = false;
    Lined a;
    if (asks) {
        if (p.size() < 3 || p[0].tag != 2) return false;
        const Who w = who(p[1]);
        page.heading(level, escaped(w.name.empty() ? "No name" : w.name));
        page.paragraph("*A request for a certificate*");
        a.line("Who", w.all);
        a.line("Key", key(p[2]));
    } else {
        if (i < p.size() && p[i].tag == 0xA0) ++i;
        if (p.size() < i + 6 || p[i].tag != 2) return false;
        const Der &serial = p[i], &from = p[i + 2], &span = p[i + 3], &to = p[i + 4];
        for (std::size_t k = i + 6; k < p.size(); ++k) if (p[k].tag == 0xA3) { Bytes e = p[k].in; extensions(take(e), names, vouches); }
        const Who w = who(to), by = who(from);
        page.heading(level, escaped(!w.name.empty() ? w.name : names.empty() ? "No name" : names.substr(0, names.find(','))));
        const auto times = within(span.in);
        const Moment a0 = times.empty() ? Moment{} : moment(times[0]), a1 = times.size() < 2 ? Moment{} : moment(times[1]);
        const auto today = std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now());
        if (a1.there && a1.day < today) page.block(boxed("warning", "This certificate ended on " + escaped(a1.said) + ". Programs no longer trust it."));
        else if (a0.there && a0.day > today) page.block(boxed("warning", "This certificate isn't valid before " + escaped(a0.said) + "."));
        a.line("Who", w.all);
        a.line("For", names);
        a.line("Given by", text(from.all) == text(to.all) ? "itself" : by.name + (by.all.empty() ? "" : " (" + by.all + ")"));
        a.line("From", a0.said);
        if (a1.there) { const long left = (a1.day - today).count(); a.line("Until", a1.said + (left >= 0 ? " (" + std::to_string(left) + (left == 1 ? " day left)" : " days left)") : "")); }
        if (vouches) a.line("May vouch for", "other certificates");
        a.line("Key", key(p[i + 5]));
        a.line("Number", hex(serial.in), true);
        a.line("SHA-256", sha256(all.all), true);
    }
    page.paragraph(a.w.take());
    return true;
}
/// PKCS #7, a bag of certificates.
[[nodiscard]] std::vector<Bytes> bag(Bytes b) {
    std::vector<Bytes> out;
    const auto top = within(take(b).in);
    if (top.size() < 2 || top[0].tag != 6 || oid(top[0].in) != "1.2.840.113549.1.7.2") return out;
    Bytes in = top[1].in;
    for (const Der& d : within(take(in).in)) if (d.tag == 0xA0) for (const Der& c : within(d.in)) if (c.tag == 0x30) out.push_back(c.all);
    return out;
}

// ── Torrents: bencoding ──────────────────────────────────────────────────

struct Ben {
    std::string_view s;
    std::int64_t     n = 0;
    std::vector<Ben> list;
    std::vector<std::string_view> names;   // of what is in the list, when it is a dictionary
    [[nodiscard]] const Ben* at(std::string_view k) const { for (std::size_t i = 0; i < names.size(); ++i) if (names[i] == k) return &list[i]; return nullptr; }
    [[nodiscard]] std::string words(std::string_view k) const { const Ben* v = at(k); return v ? xml::utf8(std::string(v->s), false) : std::string(); }
    [[nodiscard]] std::int64_t number(std::string_view k) const { const Ben* v = at(k); return v ? v->n : 0; }
};
[[nodiscard]] std::int64_t number(std::string_view s) { return std::strtoll(std::string(s.substr(0, 20)).c_str(), nullptr, 10); }
[[nodiscard]] std::optional<Ben> ben(std::string_view& s, int deep, int& left) {
    if (s.empty() || deep > 50 || --left < 0) return std::nullopt;
    Ben b;
    if (s[0] == 'i') { const auto e = s.find('e'); if (e == s.npos) return std::nullopt; b.n = number(s.substr(1, e - 1)); s.remove_prefix(e + 1); return b; }
    if (s[0] == 'l' || s[0] == 'd') {
        const bool dict = s[0] == 'd';
        s.remove_prefix(1);
        while (!s.empty() && s[0] != 'e') {
            auto k = ben(s, deep + 1, left);
            if (!k) return std::nullopt;
            if (!dict) { b.list.push_back(std::move(*k)); continue; }
            auto v = ben(s, deep + 1, left);
            if (!v) return std::nullopt;
            b.names.push_back(k->s), b.list.push_back(std::move(*v));
        }
        if (s.empty()) return std::nullopt;
        s.remove_prefix(1);
        return b;
    }
    const auto c = s.find(':');
    if (s[0] < '0' || s[0] > '9' || c == s.npos || c > 12) return std::nullopt;
    const auto n = number(s.substr(0, c));
    if (n < 0 || static_cast<std::uint64_t>(n) > s.size() - c - 1) return std::nullopt;
    b.s = s.substr(c + 1, static_cast<std::size_t>(n));
    s.remove_prefix(c + 1 + static_cast<std::size_t>(n));
    return b;
}
/// "file tree" of the newer kind: folders in folders.
void tree(const Ben& d, const std::string& at, int deep, std::vector<std::pair<std::string, std::int64_t>>& files) {
    for (std::size_t i = 0; i < d.names.size(); ++i) {
        const std::string_view name = d.names[i];
        const Ben& v = d.list[i];
        if (const Ben* leaf = v.at("")) files.emplace_back(at + std::string(name), leaf->number("length"));
        else if (deep < 50) tree(v, at + std::string(name) + "/", deep + 1, files);
    }
}

} // namespace

std::string certificates(Bytes b) {
    Page page;
    const std::string_view t = text(b);
    struct One { std::string label; std::string bytes; bool locked = false; };
    std::vector<One> all;
    if (!t.contains("-----BEGIN ")) all.push_back({"", std::string(t)});
    else for (std::size_t at = 0; (at = t.find("-----BEGIN ", at)) != t.npos && all.size() < 5000;) {
        const auto a = at + 11, e = t.find("-----", a), end = e == t.npos ? e : t.find("-----END", e);
        if (e == t.npos || e - a > 60) { at = a; continue; }
        std::string_view in = t.substr(e + 5, end == t.npos ? end : end - e - 5);
        const bool locked = in.contains("ENCRYPTED");
        if (const auto gap = std::min(in.find("\n\n"), in.find("\n\r\n")); gap != in.npos && in.substr(0, gap).contains(':')) in.remove_prefix(gap);
        all.push_back({std::string(t.substr(a, e - a)), base64(in), locked});
        at = end == t.npos ? t.size() : end + 8;
    }
    const auto many = std::ranges::count_if(all, [](const One& o) { return o.label.ends_with("CERTIFICATE"); });
    const int level = all.size() > 1 ? 2 : 1;
    if (many > 1) page.heading(1, std::to_string(many) + " certificates");
    for (const One& o : all) {
        const Bytes d = bytes(o.bytes);
        const bool secret = o.label.ends_with("PRIVATE KEY");
        if (secret) {
            page.heading(level, "A private key");
            page.paragraph(o.locked || o.label.starts_with("ENCRYPTED") ? "It is locked with a password." : "Whoever has this file can pass for its owner: keep it to yourself.");
        } else if (certificate(d, o.label.contains("REQUEST"), page, level) || (o.label.empty() && certificate(d, true, page, level))) continue;
        else if (const auto in = bag(d); !in.empty()) { for (const Bytes c : in) static_cast<void>(certificate(c, false, page, in.size() > 1 ? 2 : level)); }
        else if (o.label.ends_with("PUBLIC KEY")) { Bytes k = d; page.heading(level, "A public key"); if (const std::string is = key(take(k)); !is.empty()) page.paragraph("**Key**  " + escaped(is)); }
        else if (!o.label.empty()) { page.heading(level, "“" + escaped(lower(o.label)) + "”"); page.paragraph("*There is nothing in it that can be shown here.*"); }
        else throw Trouble("This file isn't a certificate, or it is damaged.");
    }
    return page.take();
}

std::string torrent(Bytes b) {
    std::string_view s = text(b);
    int left = 2'000'000;
    const auto all = ben(s, 0, left);
    const Ben* const info = all ? all->at("info") : nullptr;
    if (!info) throw Trouble("This file isn't a torrent, or it is damaged.");
    std::vector<std::pair<std::string, std::int64_t>> files;
    const std::string name = info->at("name.utf-8") ? info->words("name.utf-8") : info->words("name");
    if (const Ben* f = info->at("files")) for (const Ben& one : f->list) {
        std::string path;
        const Ben* p = one.at("path.utf-8") ? one.at("path.utf-8") : one.at("path");
        if (p) for (const Ben& part : p->list) path += (path.empty() ? "" : "/") + xml::utf8(std::string(part.s), false);
        if (!one.words("attr").contains('p')) files.emplace_back(path, one.number("length"));   // (p: filling between them)
    } else if (const Ben* f2 = info->at("file tree")) tree(*f2, "", 0, files);
    else files.emplace_back(name, info->number("length"));
    std::uint64_t size = 0;
    for (const auto& f : files) size += static_cast<std::uint64_t>(std::max<std::int64_t>(f.second, 0));

    Page page;
    page.heading(1, name.empty() ? "Torrent" : escaped(name));
    Lined a;
    a.line("Size", said_size(size) + " in " + std::to_string(files.size()) + (files.size() == 1 ? " file" : " files"));
    if (const auto when = all->number("creation date"); when > 0 && when < 253402300800) { const std::chrono::year_month_day d{std::chrono::floor<std::chrono::days>(std::chrono::sys_seconds(std::chrono::seconds(when)))}; a.line("Made", day_said(static_cast<int>(d.year()), static_cast<int>(static_cast<unsigned>(d.month())), static_cast<int>(static_cast<unsigned>(d.day())))); }
    a.line("Made with", all->words("created by"));
    a.line("Comment", all->words("comment"));
    if (info->number("private") == 1) a.line("Private", "it only asks its own trackers for others who have it");
    page.paragraph(a.w.take());
    page.heading(2, "Files");
    Rows rows{{"Name", "Size"}};
    for (std::size_t i = 0; i < std::min<std::size_t>(files.size(), 5000); ++i) { Words w; w.add(files[i].first); rows.push_back({w.take(), said_size(static_cast<std::uint64_t>(std::max<std::int64_t>(files[i].second, 0)))}); }
    page.table(std::move(rows), "lr");
    if (files.size() > 5000) page.paragraph("*And " + std::to_string(files.size() - 5000) + " more.*");
    std::vector<std::string> trackers;
    const auto add = [&](std::string t) { if (!t.empty() && trackers.size() < 500 && std::ranges::find(trackers, t) == trackers.end()) trackers.push_back(std::move(t)); };
    add(all->words("announce"));
    if (const Ben* l = all->at("announce-list")) for (const Ben& tier : l->list) for (const Ben& one : tier.list) add(xml::utf8(std::string(one.s), false));
    if (!trackers.empty()) page.heading(2, "Trackers");
    for (const auto& t : trackers) page.item(0, "", escaped(t));
    return page.take();
}

} // namespace eemacs::office
