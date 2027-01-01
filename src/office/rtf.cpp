// RTF (.rtf): groups in braces, and words after a backslash that change how
// what follows them in their group looks.

#include "kinds.hpp"
#include "xml.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <map>
#include <optional>
#include <utility>

namespace eemacs::office {

namespace {

enum class Into : unsigned char { page, nothing, fonts, styles, label, address, picture };

struct Group {
    Look look;
    Into into = Into::page;
    int  font = -1, skip = 1;   // skip: how many characters stand in for one \u
    bool hidden = false, note = false;
};
struct Font { int charset = 0; bool even = false; };   // even: each letter as wide as the next

class Reader {
  public:
    Reader(std::string_view s, Pictures& pictures) : s_(s), pictures_(pictures) {}

    [[nodiscard]] std::string read() {
        while (at_ < s_.size()) {
            const char c = s_[at_++];
            if (c == '{') {
                flush();
                if (groups_.size() > 10'000) throw Trouble("This RTF file is damaged.");
                groups_.push_back(groups_.back());
                groups_.back().note = false;
                started_ = true;
            } else if (c == '}') {
                flush();
                if (groups_.size() > 1) close();
            } else if (c == '\\') control();
            else if (c != '\r' && c != '\n') plain(c);
        }
        flush();
        while (groups_.size() > 1) close();
        paragraph();
        end_table();
        end_listing();
        std::string out = page_.take();
        if (!notes_.empty()) out += notes_;
        return out;
    }

  private:
    [[nodiscard]] Group& now() { return groups_.back(); }

    void plain(char c) {
        started_ = false;
        if (skipping_ > 0) { --skipping_; return; }
        bytes_ += c;
    }
    /// What was read since the last change of looks, put where it goes.
    void flush() {
        skipping_ = 0;
        if (bytes_.empty()) return;
        const std::string b = std::exchange(bytes_, {});
        switch (now().into) {
        case Into::picture: hex(b); break;
        case Into::page: case Into::label: case Into::address: say(xml::from_charset(b, charset())); break;
        default: break;
        }
    }
    void say(std::string_view t) {
        if (now().into == Into::label) label_ += t;
        else if (now().into == Into::address) address_ += t;
        else if (now().into == Into::page && !now().hidden) {
            Look l = now().look;
            const auto f = fonts_.find(now().font);
            l.code = f != fonts_.end() && f->second.even && now().font != usual_;
            words_.add(t, l);
        }
    }
    void say(std::uint32_t c) {
        if (c >= 0xD800 && c < 0xDC00) { high_ = c; return; }
        if (c >= 0xDC00 && c < 0xE000) {
            if (!high_) return;
            c = 0x10000 + ((high_ - 0xD800) << 10) + (c - 0xDC00);
        }
        high_ = 0;
        std::string t;
        const auto put = [&](std::uint32_t v) { t += static_cast<char>(v); };
        if (c < 0x20) return;
        if (c < 0x80) put(c);
        else if (c < 0x800) put(0xC0 | c >> 6), put(0x80 | (c & 63));
        else if (c < 0x10000) put(0xE0 | c >> 12), put(0x80 | (c >> 6 & 63)), put(0x80 | (c & 63));
        else put(0xF0 | c >> 18), put(0x80 | (c >> 12 & 63)), put(0x80 | (c >> 6 & 63)), put(0x80 | (c & 63));
        say(std::string_view(t));
    }
    [[nodiscard]] std::string charset() const {
        const auto f = fonts_.find(groups_.back().font);
        static const std::map<int, int> pages{{128, 932}, {129, 949}, {134, 936}, {136, 950}, {161, 1253}, {162, 1254}, {163, 1258}, {177, 1255}, {178, 1256}, {186, 1257}, {204, 1251}, {222, 874}, {238, 1250}};
        const auto p = f == fonts_.end() ? pages.end() : pages.find(f->second.charset);
        return "windows-" + std::to_string(p == pages.end() ? page_of_codes_ : p->second);
    }
    [[nodiscard]] static int digit(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
    void hex(std::string_view b) {
        for (const char c : b)
            if (const int d = digit(c); d < 0) continue;
            else if (half_ < 0) half_ = d;
            else picture_ += static_cast<char>(std::exchange(half_, -1) << 4 | d);
    }

    void close() {
        const Group was = now();
        groups_.pop_back();
        if (was.note) {
            const std::string n = std::to_string(++note_), t = words_.take();
            notes_ += "\n[^" + n + "]: " + (t.empty() ? "\u00a0" : t) + "\n";
            words_ = std::move(outside_);
            words_.raw("[^" + n + "]");
        }
        if (was.into == now().into) return;
        if (was.into == Into::address) {
            // HYPERLINK "where"; \l before it is a place in this file
            const auto a = address_.find("HYPERLINK"), q = a == address_.npos ? a : address_.find('"', a), e = q == address_.npos ? q : address_.find('"', q + 1);
            if (e != address_.npos && e - q < 4096 && !std::string_view(address_).substr(a, q - a).contains("\\l")) now().look.link = address_.substr(q + 1, e - q - 1);
            address_.clear();
        } else if (was.into == Into::picture) {
            const std::string file = picture_.empty() || now().hidden ? std::string() : pictures_.keep(picture_);
            if (!file.empty()) words_.raw(picture_tag(file, "", wide_ / 15.0, high_side_ / 15.0), now().look.link);
            else if (!picture_.empty() && now().into == Into::page) words_.add("[A picture of a kind that can't be shown here]");
            picture_.clear();
        }
    }

    void control() {
        if (at_ >= s_.size()) return;
        const char c = s_[at_];
        if (c == '\'') {
            const int a = at_ + 1 < s_.size() ? digit(s_[at_ + 1]) : -1, b = at_ + 2 < s_.size() ? digit(s_[at_ + 2]) : -1;
            at_ = std::min(at_ + 3, s_.size());
            if (a >= 0 && b >= 0) plain(static_cast<char>(a << 4 | b));
            return;
        }
        if (c == '\\' || c == '{' || c == '}') { ++at_; plain(c); return; }
        const bool first = std::exchange(started_, false);
        if (!((c | 32) >= 'a' && (c | 32) <= 'z')) {
            ++at_;
            flush();
            if (c == '~') say(std::uint32_t{0xA0});
            else if (c == '_') say(std::uint32_t{0x2011});
            else if (c == '\n' || c == '\r') word("par", std::nullopt, false);
            else if (c == '*') { spare_ = true; started_ = first; return; }
            return;
        }
        const std::size_t from = at_;
        while (at_ < s_.size() && (s_[at_] | 32) >= 'a' && (s_[at_] | 32) <= 'z') ++at_;
        const std::string_view name = s_.substr(from, at_ - from);
        std::optional<int> n;
        if (const auto num = at_; at_ < s_.size() && (s_[at_] == '-' || (s_[at_] >= '0' && s_[at_] <= '9'))) {
            ++at_;
            while (at_ < s_.size() && s_[at_] >= '0' && s_[at_] <= '9') ++at_;
            int v = 0;
            std::from_chars(s_.data() + num, s_.data() + at_, v);
            n = v;
        }
        if (at_ < s_.size() && s_[at_] == ' ') ++at_;
        flush();
        if (std::exchange(spare_, false) && first && name != "shppict" && name != "fldinst") { now().into = Into::nothing; return; }
        word(name, n, first);
    }

    void word(std::string_view w, std::optional<int> n, bool first) {
        Group& g = now();
        const int v = n.value_or(0);
        const bool on = !n || v != 0;
        if (w == "bin") {   // that many bytes as they are
            const auto many = std::min<std::size_t>(static_cast<std::size_t>(std::max(v, 0)), s_.size() - at_);
            if (g.into == Into::picture) picture_ += s_.substr(at_, many);
            at_ += many;
            return;
        }
        if (g.into == Into::nothing) return;
        if (g.into == Into::fonts) {
            if (w == "f") font_ = v;
            else if (w == "fcharset") fonts_[font_].charset = v;
            else if (w == "fmodern") fonts_[font_].even = true;
            return;
        }
        if (g.into == Into::styles) {
            if (first) style_ = 0;
            if (w == "s") style_ = v;
            else if (w == "outlinelevel") styles_[style_] = v + 1;
            return;
        }
        if (g.into == Into::picture) {
            if (w == "picwgoal") wide_ = v;
            else if (w == "pichgoal") high_side_ = v;
            return;
        }
        if (w == "u") { say(static_cast<std::uint32_t>(v < 0 ? v + 65536 : v)); skipping_ = g.skip; return; }
        if (w == "uc") { g.skip = std::clamp(v, 0, 100); return; }
        if (w == "ansicpg") { page_of_codes_ = v; return; }
        if (w == "deff") { usual_ = g.font = v; return; }
        if (w == "f") { g.font = v; return; }
        if (w == "fonttbl") { g.into = Into::fonts; return; }
        if (w == "stylesheet") { g.into = Into::styles; return; }
        if (w == "colortbl" || w == "info" || w == "nonshppict" || w == "comment" || w.starts_with("header") || w.starts_with("footer")) {
            // \headery and \footery only say how far from the edge they are
            if (first) g.into = Into::nothing;
            return;
        }
        if (w == "listtext" || w == "pntext") { label_.clear(); g.into = Into::label; return; }
        if (w == "fldinst") { address_.clear(); g.into = Into::address; return; }
        if (w == "pict") { picture_.clear(); half_ = -1; wide_ = high_side_ = 0; g.into = Into::picture; return; }
        if (w == "footnote") {
            for (const Group& up : groups_) if (up.note) return;
            outside_ = std::exchange(words_, {});
            g.note = true, g.look = {};
            return;
        }
        if (g.into != Into::page) return;
        if (w == "b") g.look.bold = on;
        else if (w == "i") g.look.italic = on;
        else if (w == "strike") g.look.strike = on;
        else if (w == "ul") g.look.under = on && g.look.link.empty();
        else if (w == "ulnone") g.look.under = false;
        else if (w == "super") g.look.lift = on ? 1 : 0;
        else if (w == "sub") g.look.lift = on ? -1 : 0;
        else if (w == "nosupersub") g.look.lift = 0;
        else if (w == "v" || w == "deleted") g.hidden = on;
        else if (w == "plain") { const std::string link = g.look.link; g.look = {}; g.look.link = link; g.hidden = false; g.font = usual_; }
        else if (w == "pard") { side_ = 'l'; level_ = heading_ = 0; in_table_ = false; label_.clear(); }
        else if (w == "qc") side_ = 'c';
        else if (w == "qr") side_ = 'r';
        else if (w == "ql" || w == "qj") side_ = 'l';
        else if (w == "ilvl") level_ = std::clamp(v, 0, 8);
        else if (w == "s") { const auto s = styles_.find(v); heading_ = s == styles_.end() ? 0 : s->second; }
        else if (w == "outlinelevel") heading_ = v + 1;
        else if (w == "intbl") in_table_ = true;
        else if (w == "cell") { row_.push_back(words_.take()); label_.clear(); }
        else if (w == "row") { if (!row_.empty()) rows_.push_back(std::exchange(row_, {})); in_table_ = false; }
        else if (w == "par" || w == "sect") paragraph();
        else if (w == "line" || w == "nestcell") say(std::string_view("\n"));
        else if (w == "tab") say(std::string_view("\t"));
        else if (w == "emdash") say(std::uint32_t{0x2014});
        else if (w == "endash") say(std::uint32_t{0x2013});
        else if (w == "lquote") say(std::uint32_t{0x2018});
        else if (w == "rquote") say(std::uint32_t{0x2019});
        else if (w == "ldblquote") say(std::uint32_t{0x201C});
        else if (w == "rdblquote") say(std::uint32_t{0x201D});
        else if (w == "bullet") say(std::uint32_t{0x2022});
    }

    void paragraph() {
        for (const Group& g : groups_) if (g.note) { words_.add("\n"); return; }
        if (in_table_) { words_.add("\n"); return; }
        end_table();
        std::string label = trimmed(label_);
        label_.clear();
        if (label.empty() && heading_ == 0 && words_.all_code() && !words_.empty()) { listing_ += words_.plain() + "\n"; static_cast<void>(words_.take()); return; }
        end_listing();
        const bool empty = words_.empty();
        std::string t = words_.take();
        if (empty && t.empty()) return;
        if (heading_ > 0 && heading_ < 10) page_.heading(std::min(heading_, 6), (label.empty() ? "" : escaped(label) + " ") + t);
        else if (!label.empty()) {
            // a bullet is a sign of some font; numbers and letters say something
            const bool says = std::ranges::any_of(label, [](unsigned char c) { return c < 128 && std::isalnum(c); }) && label.size() > 1;
            page_.item(level_, says ? label : std::string(), t);
        } else page_.paragraph(t, side_);
    }
    void end_table() {
        if (!row_.empty()) rows_.push_back(std::exchange(row_, {}));
        if (!rows_.empty()) { end_listing(); page_.table(std::exchange(rows_, {})); }
    }
    void end_listing() { if (!listing_.empty()) page_.code(std::exchange(listing_, {})); }

    std::string_view         s_;
    Pictures&                pictures_;
    std::size_t              at_ = 0;
    std::vector<Group>       groups_{1};
    bool                     started_ = false, spare_ = false;   // a group's first word; one after \*, that may be passed over
    std::string              bytes_, label_, address_, picture_, listing_, notes_;
    int                      skipping_ = 0, half_ = -1, wide_ = 0, high_side_ = 0, note_ = 0;
    std::uint32_t            high_ = 0;   // the first half of a letter in two
    int                      page_of_codes_ = 1252, usual_ = -1, font_ = 0, style_ = 0;
    std::map<int, Font>      fonts_;
    std::map<int, int>       styles_;   // the headings among them
    Page                     page_;
    Words                    words_, outside_;   // outside_: the paragraph a note is in
    std::vector<std::string> row_;
    Rows                     rows_;
    char                     side_ = 'l';
    int                      level_ = 0, heading_ = 0;
    bool                     in_table_ = false;
};

} // namespace

std::string rtf(std::string_view bytes, Pictures& pictures) { return Reader(bytes, pictures).read(); }

} // namespace eemacs::office
