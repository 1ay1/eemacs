#include "xml.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <utility>
#include <vector>

#include <dlfcn.h>

namespace eemacs::office::xml {

namespace {

[[nodiscard]] bool space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
[[nodiscard]] bool same(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](char x, char y) { return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y)); });
}

constexpr std::pair<std::string_view, char32_t> kNames[] = {
    {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", 0xA0}, {"mdash", 0x2014}, {"ndash", 0x2013}, {"hellip", 0x2026},
    {"ldquo", 0x201C}, {"rdquo", 0x201D}, {"lsquo", 0x2018}, {"rsquo", 0x2019}, {"laquo", 0xAB}, {"raquo", 0xBB}, {"copy", 0xA9}, {"reg", 0xAE},
    {"trade", 0x2122}, {"deg", 0xB0}, {"middot", 0xB7}, {"bull", 0x2022}, {"sect", 0xA7}, {"para", 0xB6}, {"euro", 0x20AC}, {"pound", 0xA3},
    {"yen", 0xA5}, {"cent", 0xA2}, {"times", 0xD7}, {"divide", 0xF7}, {"plusmn", 0xB1}, {"frac12", 0xBD}, {"frac14", 0xBC}, {"frac34", 0xBE},
    {"eacute", 0xE9}, {"egrave", 0xE8}, {"ecirc", 0xEA}, {"euml", 0xEB}, {"aacute", 0xE1}, {"agrave", 0xE0}, {"acirc", 0xE2}, {"atilde", 0xE3},
    {"auml", 0xE4}, {"aring", 0xE5}, {"aelig", 0xE6}, {"ccedil", 0xE7}, {"iacute", 0xED}, {"igrave", 0xEC}, {"icirc", 0xEE}, {"iuml", 0xEF},
    {"ntilde", 0xF1}, {"oacute", 0xF3}, {"ograve", 0xF2}, {"ocirc", 0xF4}, {"otilde", 0xF5}, {"ouml", 0xF6}, {"oslash", 0xF8}, {"uacute", 0xFA},
    {"ugrave", 0xF9}, {"ucirc", 0xFB}, {"uuml", 0xFC}, {"yacute", 0xFD}, {"szlig", 0xDF}, {"Eacute", 0xC9}, {"Agrave", 0xC0}, {"Aacute", 0xC1},
    {"Auml", 0xC4}, {"Aring", 0xC5}, {"AElig", 0xC6}, {"Ccedil", 0xC7}, {"Ouml", 0xD6}, {"Oslash", 0xD8}, {"Uuml", 0xDC}, {"larr", 0x2190},
    {"uarr", 0x2191}, {"rarr", 0x2192}, {"darr", 0x2193}, {"harr", 0x2194}, {"rArr", 0x21D2}, {"minus", 0x2212}, {"ne", 0x2260}, {"le", 0x2264},
    {"ge", 0x2265}, {"infin", 0x221E}, {"sum", 0x2211}, {"radic", 0x221A}, {"alpha", 0x3B1}, {"beta", 0x3B2}, {"gamma", 0x3B3}, {"delta", 0x3B4},
    {"epsilon", 0x3B5}, {"lambda", 0x3BB}, {"mu", 0x3BC}, {"pi", 0x3C0}, {"sigma", 0x3C3}, {"omega", 0x3C9}, {"Omega", 0x3A9}, {"Delta", 0x394},
    {"zwnj", 0x200C}, {"zwj", 0x200D}, {"shy", 0xAD}, {"ensp", 0x2002}, {"emsp", 0x2003}, {"thinsp", 0x2009}, {"dagger", 0x2020}, {"Dagger", 0x2021},
    {"permil", 0x2030}, {"prime", 0x2032}, {"iexcl", 0xA1}, {"iquest", 0xBF}, {"ordf", 0xAA}, {"ordm", 0xBA}, {"sup1", 0xB9}, {"sup2", 0xB2},
    {"sup3", 0xB3}, {"not", 0xAC}, {"micro", 0xB5}, {"oelig", 0x153}, {"OElig", 0x152}, {"sbquo", 0x201A}, {"bdquo", 0x201E}, {"lsaquo", 0x2039}, {"rsaquo", 0x203A}};

constexpr std::string_view kVoid[] = {"area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "param", "source", "track", "wbr"};
/// Does a <name> in HTML end an open <open> that nobody closed?
[[nodiscard]] bool ends(std::string_view name, std::string_view open) {
    const auto one = [&](std::initializer_list<std::string_view> l) { return std::ranges::find(l, name) != l.end(); };
    if (open == "p") return one({"p", "div", "ul", "ol", "dl", "table", "h1", "h2", "h3", "h4", "h5", "h6", "blockquote", "pre", "hr", "section", "li", "tr", "td", "th"});
    if (open == "li") return name == "li";
    if (open == "td" || open == "th") return one({"td", "th", "tr", "tbody", "tfoot"});
    if (open == "tr") return one({"tr", "tbody", "tfoot"});
    if (open == "dt" || open == "dd") return one({"dt", "dd"});
    if (open == "option") return name == "option";
    return false;
}

} // namespace

void put(std::string& out, char32_t c) {
    if (c > 0x10FFFF || (c >= 0xD800 && c < 0xE000)) c = 0xFFFD;
    if (c < 0x80) out += static_cast<char>(c);
    else if (c < 0x800) out += {static_cast<char>(0xC0 | c >> 6), static_cast<char>(0x80 | (c & 63))};
    else if (c < 0x10000) out += {static_cast<char>(0xE0 | c >> 12), static_cast<char>(0x80 | (c >> 6 & 63)), static_cast<char>(0x80 | (c & 63))};
    else out += {static_cast<char>(0xF0 | c >> 18), static_cast<char>(0x80 | (c >> 12 & 63)), static_cast<char>(0x80 | (c >> 6 & 63)), static_cast<char>(0x80 | (c & 63))};
}

std::string decode(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size();) {
        const std::size_t amp = std::min(raw.find('&', i), raw.size());
        out += raw.substr(i, amp - i);
        if ((i = amp) == raw.size()) break;
        const std::size_t semi = raw.substr(0, std::min(raw.size(), i + 12)).find(';', i);
        const std::string_view n = semi == raw.npos ? std::string_view() : raw.substr(i + 1, semi - i - 1);
        if (n.size() > 1 && n[0] == '#') {
            const bool hex = n[1] == 'x' || n[1] == 'X';
            char32_t c = 0;
            for (const char d : n.substr(hex ? 2 : 1)) c = std::min<char32_t>(c * (hex ? 16 : 10) + static_cast<char32_t>(d <= '9' ? d - '0' : (d | 32) - 'a' + 10), 0x110000);
            if (c != 0) put(out, c);
            i = semi + 1;
        } else if (const auto it = std::ranges::find(kNames, n, &std::pair<std::string_view, char32_t>::first); !n.empty() && it != std::end(kNames)) {
            put(out, it->second);
            i = semi + 1;
        } else out += raw[i++];
    }
    return out;
}

std::string_view local(std::string_view name) {
    const auto c = name.find(':');
    return c == name.npos ? name : name.substr(c + 1);
}

std::string attribute(std::string_view a, std::string_view name, bool* there) {
    std::string_view found;
    bool any = false;
    for (std::size_t i = 0; i < a.size();) {
        while (i < a.size() && (space(a[i]) || a[i] == '/')) ++i;
        const std::size_t from = i;
        while (i < a.size() && !space(a[i]) && a[i] != '=') ++i;
        const std::string_view key = a.substr(from, i - from);
        while (i < a.size() && space(a[i])) ++i;
        std::string_view v;
        if (i < a.size() && a[i] == '=') {
            ++i;
            while (i < a.size() && space(a[i])) ++i;
            if (i < a.size() && (a[i] == '"' || a[i] == '\'')) {
                const std::size_t e = std::min(a.find(a[i], i + 1), a.size());
                v = a.substr(i + 1, e - i - 1);
                i = e + 1;
            } else {
                const std::size_t v0 = i;
                while (i < a.size() && !space(a[i])) ++i;
                v = a.substr(v0, i - v0);
            }
        } else if (key.empty()) { ++i; continue; }
        if (key == name) { found = v; any = true; break; }
        if (!any && local(key) == name) found = v, any = true;
    }
    if (there) *there = any;
    return decode(found);
}

Reader::Kind Reader::next() {
    if (std::exchange(closing_, false)) return Kind::close;
    while (i_ < s_.size()) {
        if (s_[i_] != '<') {
            const std::size_t e = std::min(s_.find('<', i_), s_.size());
            text = s_.substr(i_, e - i_);
            verbatim = false;
            i_ = e;
            return Kind::text;
        }
        const std::string_view r = s_.substr(i_);
        const auto past = [&](std::string_view what, std::size_t from) { const auto e = s_.find(what, i_ + from); return e == s_.npos ? s_.size() : e + what.size(); };
        if (r.starts_with("<!--")) { i_ = past("-->", 4); continue; }
        if (r.starts_with("<![CDATA[")) {
            const std::size_t e = past("]]>", 9);
            text = s_.substr(i_ + 9, e - i_ - 9);
            if (text.ends_with("]]>")) text.remove_suffix(3);
            verbatim = true;
            i_ = e;
            return Kind::text;
        }
        if (r.starts_with("<?")) { i_ = past("?>", 2); continue; }
        if (r.starts_with("<!")) {   // a DOCTYPE, with what it defines
            std::size_t j = i_ + 2;
            for (int in = 0; j < s_.size() && (in > 0 || s_[j] != '>'); ++j) in += s_[j] == '[' ? 1 : s_[j] == ']' ? -1 : 0;
            i_ = std::min(j + 1, s_.size());
            continue;
        }
        std::size_t j = i_ + 1;
        for (char q = 0; j < s_.size() && (q != 0 || s_[j] != '>'); ++j) {
            if (q != 0) { if (s_[j] == q) q = 0; }
            else if ((s_[j] == '"' || s_[j] == '\'') && s_[j - 1] != '<') q = s_[j];
        }
        std::string_view in = s_.substr(i_ + 1, j - i_ - 1);
        i_ = std::min(j + 1, s_.size());
        const bool close = in.starts_with('/'), alone = !close && in.ends_with('/');
        if (close) in.remove_prefix(1);
        if (alone) in.remove_suffix(1);
        std::size_t n = 0;
        while (n < in.size() && !space(in[n])) ++n;
        name = in.substr(0, n);
        attrs = in.substr(n);
        if (name.empty()) continue;
        if (close) return Kind::close;
        closing_ = alone;
        return Kind::open;
    }
    return Kind::end;
}

const Node* Node::child(std::string_view path) const {
    const auto slash = path.find('/');
    const auto n = path.substr(0, slash);
    for (const Node* k = first; k; k = k->next)
        if (k->is(n)) return slash == path.npos ? k : k->child(path.substr(slash + 1));
    return nullptr;
}
std::string Node::value(std::string_view path, std::string_view a) const { const Node* n = child(path); return n ? n->at(a) : std::string(); }
std::string Node::all_text() const {
    if (name.empty() && !first) return own_text();
    std::string out;
    for (const Node& k : *this) out += k.all_text();
    return out;
}
const Node* Node::deep(std::string_view n) const {
    for (const Node& k : *this) {
        if (k.is(n)) return &k;
        if (const Node* d = k.deep(n)) return d;
    }
    return nullptr;
}

Tree::Tree(std::string text, bool html) : text_(utf8(std::move(text))) {
    nodes_.emplace_back();
    struct Open { Node* node; Node* last; };
    std::vector<Open> open{{&nodes_.front(), nullptr}};
    const auto add = [&](Node n) {
        nodes_.push_back(n);
        Open& o = open.back();
        (o.last ? o.last->next : o.node->first) = &nodes_.back();
        o.last = &nodes_.back();
    };
    if (html) {   // names in small letters
        for (std::size_t i = 0; i + 1 < text_.size(); ++i)
            if (text_[i] == '<')
                for (std::size_t j = i + 1; j < text_.size() && (std::isalnum(static_cast<unsigned char>(text_[j])) || text_[j] == '/' || text_[j] == ':'); ++j)
                    text_[j] = static_cast<char>(std::tolower(static_cast<unsigned char>(text_[j])));
    }
    Reader r(text_);
    int deeper = 0;
    for (auto k = r.next(); k != Reader::Kind::end && nodes_.size() < kMostNodes; k = r.next()) {
        if (k == Reader::Kind::text) {
            if (deeper == 0 && !r.text.empty()) { Node n; n.raw = r.text; n.verbatim = r.verbatim; add(n); }
        } else if (k == Reader::Kind::open) {
            if (deeper > 0 || open.size() > static_cast<std::size_t>(kDeepest)) { if (!html || !std::ranges::binary_search(kVoid, r.name)) ++deeper; continue; }
            if (html) while (open.size() > 1 && ends(r.name, open.back().node->name)) open.pop_back();
            Node n;
            n.name = r.name;
            n.attrs = r.attrs;
            add(n);
            if (html && std::ranges::binary_search(kVoid, r.name)) continue;
            open.push_back({&nodes_.back(), nullptr});
            if (html && (r.name == "script" || r.name == "style")) {
                const std::size_t e = text_.find("</" + std::string(r.name), r.place());
                r.skip(e == std::string::npos ? text_.size() : e);
            }
        } else if (deeper > 0) --deeper;
        else {
            std::size_t i = open.size();
            while (--i > 0 && open[i].node->name != r.name) {}
            if (i > 0) open.resize(i);   // (what was left open in it ends with it)
        }
    }
}

std::string from_charset(std::string_view s, const std::string& charset) {
    std::string low = charset;
    std::ranges::transform(low, low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (low == "utf-8" || low == "utf8" || low == "us-ascii" || low.empty()) return std::string(s);
    // the C library's own converter; a system without one reads it as Latin
    using Open = void* (*)(const char*, const char*);
    using Conv = std::size_t (*)(void*, char**, std::size_t*, char**, std::size_t*);
    using Close = int (*)(void*);
    static void* const lib = [] { for (const char* n : {"libiconv.2.dylib", "libiconv.so.2"}) if (void* l = ::dlopen(n, RTLD_NOW | RTLD_LOCAL)) return l; return ::dlopen(nullptr, RTLD_NOW); }();
    const auto sym = [](const char* a, const char* b) { void* p = ::dlsym(lib, a); return p ? p : ::dlsym(lib, b); };
    static const auto open = reinterpret_cast<Open>(sym("iconv_open", "libiconv_open"));
    static const auto conv = reinterpret_cast<Conv>(sym("iconv", "libiconv"));
    static const auto close = reinterpret_cast<Close>(sym("iconv_close", "libiconv_close"));
    std::string out;
    if (void* const c = open && conv && close ? open("UTF-8", charset.c_str()) : reinterpret_cast<void*>(-1); c != reinterpret_cast<void*>(-1)) {
        std::string in(s);
        char* from = in.data();
        std::size_t left = in.size();
        std::array<char, 8192> room{};
        while (left > 0) {
            char* to = room.data();
            std::size_t free = room.size();
            const std::size_t was = left;
            conv(c, &from, &left, &to, &free);
            out.append(room.data(), room.size() - free);
            if (left == was || (left > 0 && free > 16)) { if (left == 0) break; put(out, 0xFFFD); ++from; --left; }
        }
        close(c);
        return out;
    }
    for (const char ch : s) put(out, static_cast<unsigned char>(ch));
    return out;
}

std::string utf8(std::string s, bool xml) {
    if (s.starts_with("\xEF\xBB\xBF")) { s.erase(0, 3); return s; }
    const bool le = s.starts_with("\xFF\xFE"), be = s.starts_with("\xFE\xFF");
    if (le || be || (xml && s.size() > 4 && s[0] == '<' && s[1] == '\0')) {
        std::string out;
        for (std::size_t i = le || be ? 2 : 0; i + 1 < s.size(); i += 2) {
            const auto unit = [&](std::size_t j) { return j + 1 < s.size() ? static_cast<char32_t>(static_cast<unsigned char>(s[be ? j : j + 1]) << 8 | static_cast<unsigned char>(s[be ? j + 1 : j])) : 0; };
            char32_t c = unit(i);
            if (c >= 0xD800 && c < 0xDC00) if (const char32_t d = unit(i + 2); d >= 0xDC00 && d < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00), i += 2;
            put(out, c);
        }
        return out;
    }
    if (!xml) return s;
    const std::string_view head = std::string_view(s).substr(0, 200);
    if (head.starts_with("<?xml"))
        if (const std::string charset = attribute(head.substr(5, std::min(head.find("?>"), head.size()) - 5), "encoding"); !charset.empty() && !same(charset, "utf-8")) return from_charset(s, charset);
    return s;
}

} // namespace eemacs::office::xml
