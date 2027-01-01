#include "words.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <utility>

namespace eemacs::office {

namespace {

[[nodiscard]] bool letter(char c) { return std::isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80; }
[[nodiscard]] bool blank(char c) { return c == ' ' || c == '\n' || c == '\t'; }

/// Code between as many ` as it takes.
[[nodiscard]] std::string ticked(std::string_view s) {
    std::size_t most = 0, run = 0;
    for (const char c : s) run = c == '`' ? run + 1 : 0, most = std::max(most, run);
    const std::string t(most + 1, '`');
    const bool pad = s.starts_with('`') || s.ends_with('`');
    std::string in(s);
    std::ranges::replace(in, '\n', ' ');
    return t + (pad ? " " : "") + in + (pad ? " " : "") + t;
}

/// The start of a paragraph that Markdown would take for a list, a heading, a quote.
[[nodiscard]] std::string guarded(std::string s) {
    s.erase(0, s.find_first_not_of(" \t\n"));
    if (s.empty()) return s;
    if (s[0] == '-' || s[0] == '+' || s[0] == '#' || s[0] == '>') return "\\" + s;
    std::size_t d = 0;
    while (d < s.size() && s[d] >= '0' && s[d] <= '9') ++d;
    if (d > 0 && d < s.size() && (s[d] == '.' || s[d] == ')')) s.insert(d, "\\");
    return s;
}

} // namespace

std::string escaped(std::string_view s) {
    std::string out;
    out.reserve(s.size() + s.size() / 16);
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i], next = i + 1 < s.size() ? s[i + 1] : '\0';
        if (c == '\\' || c == '`' || c == '*' || c == '[' || c == ']' || c == '<' || c == '|' || c == '~' || c == '$') (out += '\\') += c;
        else if (c == '_' && !(i > 0 && letter(s[i - 1]) && letter(next))) out += "\\_";
        else if (c == '=' && (next == '=' || (i > 0 && s[i - 1] == '='))) out += "\\=";
        else if (c == '&' && (letter(next) || next == '#')) out += "\\&";
        else if (c == ':' && letter(next)) {   // :smile: is a picture elsewhere
            std::size_t e = i + 1;
            while (e < s.size() && (std::isalnum(static_cast<unsigned char>(s[e])) || s[e] == '_' || s[e] == '-' || s[e] == '+')) ++e;
            out += e < s.size() && s[e] == ':' ? "\\:" : ":";
        } else if (c == '\t') out += "\u2003";
        else if (c == '\r' || (static_cast<unsigned char>(c) < 32 && c != '\n')) continue;
        else out += c;
    }
    return out;
}

std::string address(std::string_view s) {
    const std::string t = trimmed(s), low = lower(t.substr(0, 12));
    if (low.starts_with("javascript:") || low.starts_with("vbscript:") || low.starts_with("eemacs:") || low.starts_with("data:")) return {};
    std::string out;
    for (const char c : t) {
        if (static_cast<unsigned char>(c) <= 32 || c == '<' || c == '>' || c == '"' || c == '\\' || c == '|') { char h[8]; std::snprintf(h, sizeof h, "%%%02X", static_cast<unsigned char>(c)); out += h; }
        else out += c;
    }
    return out.contains('(') || out.contains(')') ? "<" + out + ">" : out;
}

std::string trimmed(std::string_view s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    return a == s.npos ? std::string() : std::string(s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1));
}
std::string lower(std::string_view s) {
    std::string out(s);
    std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}
std::string base64(std::string_view s) {
    std::string out;
    std::uint32_t v = 0;
    int bits = 0;
    for (const char c : s) {
        const int d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (d < 0) continue;
        v = v << 6 | static_cast<std::uint32_t>(d);
        if ((bits += 6) >= 8) out += static_cast<char>(v >> (bits -= 8) & 255);
    }
    return out;
}
std::string quoted_printable(std::string_view s) {
    const auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '=') { out += s[i]; continue; }
        if (i + 2 < s.size() && digit(s[i + 1]) >= 0 && digit(s[i + 2]) >= 0) { out += static_cast<char>(digit(s[i + 1]) * 16 + digit(s[i + 2])); i += 2; continue; }
        const auto e = std::min(s.find_first_not_of(" \t\r", i + 1), s.size());   // a line that goes on
        if (e == s.size() || s[e] == '\n') i = e; else out += '=';
    }
    return out;
}
std::string day_said(int y, int m, int d) {
    static constexpr const char* kMonths[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    if (m < 1 || m > 12) return y > 0 ? std::to_string(y) : std::string();
    return (d > 0 ? std::to_string(d) + " " : "") + kMonths[m - 1] + (y > 0 ? " " + std::to_string(y) : "");
}
std::string said_size(std::uint64_t n) {
    if (n < 1000) return std::to_string(n) + (n == 1 ? " byte" : " bytes");
    double v = static_cast<double>(n);
    const char* unit = "";
    for (const char* u : {"kB", "MB", "GB", "TB"}) { if (v < 1000) break; v /= 1000; unit = u; }
    char out[32];
    std::snprintf(out, sizeof out, v < 10 ? "%.1f %s" : "%.0f %s", v, unit);
    return out;
}

void Words::add(std::string_view plain, const Look& look) {
    if (plain.empty()) return;
    if (!pieces_.empty() && !pieces_.back().raw && pieces_.back().look == look) pieces_.back().text += plain;
    else pieces_.push_back({std::string(plain), look, false});
}
void Words::raw(std::string md, const std::string& link) {
    Look l;
    l.link = link;
    pieces_.push_back({std::move(md), std::move(l), true});
}
bool Words::empty() const {
    return std::ranges::all_of(pieces_, [](const Piece& p) { return !p.raw && p.text.find_first_not_of(" \t\r\n") == p.text.npos; });
}
bool Words::all_code() const {
    bool any = false;
    for (const Piece& p : pieces_) {
        if (p.raw || (!p.look.code && p.text.find_first_not_of(" \t\n") != p.text.npos)) return false;
        any = any || p.look.code;
    }
    return any;
}
std::string Words::plain() const {
    std::string out;
    for (const Piece& p : pieces_) if (!p.raw) out += p.text;
    return out;
}

std::string Words::take() {
    std::string out;
    const auto edge = [&](std::size_t i, bool front) {   // the character of a piece that stands next to its neighbour
        if (i >= pieces_.size()) return ' ';
        const Piece& p = pieces_[i];
        return p.raw || p.text.empty() ? 'x' : front ? p.text.front() : p.text.back();
    };
    for (std::size_t i = 0; i < pieces_.size(); ++i) {
        const Piece& p = pieces_[i];
        const std::string to = p.look.link.empty() ? std::string() : address(p.look.link);
        const bool first = !to.empty() && (i == 0 || pieces_[i - 1].look.link != p.look.link);
        const bool last = !to.empty() && (i + 1 == pieces_.size() || pieces_[i + 1].look.link != p.look.link);
        if (first) out += '[';
        if (p.raw) out += p.text;
        else {
            // spaces stay outside: ** has to touch a word
            constexpr std::string_view kStays = "\u00A0";   // the space no line ends at
            std::string_view s = p.text;
            std::size_t a = 0, b = s.size();
            while (a < b && (blank(s[a]) || s.substr(a, b - a).starts_with(kStays))) a += blank(s[a]) ? 1 : 2;
            while (b > a && (blank(s[b - 1]) || s.substr(a, b - a).ends_with(kStays))) b -= blank(s[b - 1]) ? 1 : 2;
            const auto spaces = [&](std::string_view w) { for (const char c : w) { if (c == '\n') out += "<br>"; else if (c == '\t') out += "\u2003"; else out += c; } };
            spaces(s.substr(0, a));
            if (a < b) {
                const Look& l = p.look;
                std::string in;
                if (l.code) in = ticked(s.substr(a, b - a));
                else {
                    for (const char c : escaped(s.substr(a, b - a))) { if (c == '\n') in += "<br>"; else in += c; }
                }
                const bool free = !l.code && letter(s[a]) && letter(s[b - 1]) && (a > 0 || !letter(edge(i - 1, false))) && (b < s.size() || !letter(edge(i + 1, true))) && to.empty();
                const auto with = [&](bool on, std::string_view sign, std::string_view tag) {
                    if (!on) return;
                    if (free && !sign.empty()) in = std::string(sign) + in + std::string(sign);
                    else in = "<" + std::string(tag) + ">" + in + "</" + std::string(tag) + ">";
                };
                const bool tags = l.lift != 0 || l.under || l.mark;
                with(l.lift > 0, "", "sup");
                with(l.lift < 0, "", "sub");
                with(l.under, "", "u");
                with(l.mark, "", "mark");
                with(l.strike, tags ? "" : "~~", "s");
                with(l.italic, tags || l.strike ? "" : "*", "i");
                with(l.bold, tags || l.strike ? "" : "**", "b");
                out += in;
            }
            if (a < s.size()) spaces(s.substr(b));
        }
        if (last) out += "](" + to + ")";
    }
    pieces_.clear();
    while (out.ends_with("<br>")) out.resize(out.size() - 4);
    return out;
}

std::string under(std::string_view text, std::string_view prefix) {
    std::string out;
    while (!text.empty()) {
        const auto e = std::min(text.find('\n'), text.size());
        if (e > 0 || prefix.starts_with('>')) out += prefix;
        out += text.substr(0, e);
        out += '\n';
        text.remove_prefix(std::min(e + 1, text.size()));
    }
    return out;
}

std::string in_cell(std::string_view md) {
    std::string out;
    for (std::size_t i = 0; i < md.size(); ++i) {
        if (md[i] == '\n') {
            while (i + 1 < md.size() && (md[i + 1] == '\n' || md[i + 1] == ' ')) ++i;
            if (!out.empty() && i + 1 < md.size()) out += "<br>";
        } else if (md[i] == '\\' && i + 1 < md.size()) (out += md[i]) += md[i + 1], ++i;
        else if (md[i] == '|') out += "\\|";
        else out += md[i];
    }
    return out;
}

void Page::line(std::string_view words) {
    if (words.empty()) return;
    if (!out_.empty()) out_ += "<br>";
    out_ += words;
}
void Page::apart() {
    if (rule_ && !out_.empty()) out_ += "\n---\n";
    rule_ = false;
    if (!out_.empty()) out_ += '\n';
}
void Page::block(std::string_view md) {
    if (md.empty()) return;
    if (cell_) return line(in_cell(md));
    apart();
    list_.clear();
    out_ += md;
    if (!md.ends_with('\n')) out_ += '\n';
}
void Page::heading(int level, std::string words) {
    for (std::size_t at; (at = words.find("<br>")) != words.npos;) words.replace(at, 4, " ");
    if (words = trimmed(words); words.empty()) return;
    if (cell_) return line("<b>" + words + "</b>");
    if (words.ends_with('#')) words.insert(words.size() - 1, "\\");
    block(std::string(static_cast<std::size_t>(std::clamp(level, 1, 6)), '#') + " " + words);
}
void Page::paragraph(std::string words, char side, int quote) {
    if (cell_) return line(trimmed(words));
    words = guarded(std::move(words));
    if (words.empty()) return;
    if (quote > 0) { std::string p; for (int i = 0; i < quote; ++i) p += "> "; block(p + words); }
    else if (side == 'c' || side == 'r') block(std::string("<div align=\"") + (side == 'c' ? "center" : "right") + "\">\n\n" + words + "\n\n</div>");
    else block(words);
}
void Page::item(int level, std::string_view label, std::string words) {
    if (cell_) { std::string in; for (int i = 0; i < std::min(level, 8); ++i) in += "\u2003"; return line(in + (label.empty() ? "\u2022" : escaped(label)) + " " + trimmed(words)); }
    words = guarded(std::move(words));
    long n = 0;
    std::size_t d = 0;
    while (d < label.size() && d < 9 && label[d] >= '0' && label[d] <= '9') n = n * 10 + (label[d++] - '0');
    const bool number = d > 0 && (d == label.size() || (d + 1 == label.size() && (label[d] == '.' || label[d] == ')')));
    if (!label.empty() && !number) {   // (a), IV, 1.2: Markdown has no such lists
        std::string in, out;
        for (int i = 0; i <= std::min(level, 8); ++i) in += "<dl><dd>", out += "</dd></dl>";
        block(in + "\n\n" + guarded(escaped(label) + "\u2002" + words) + "\n\n" + out);
        return;
    }
    if (rule_) apart();
    const auto l = static_cast<std::size_t>(std::clamp<int>(level, 0, static_cast<int>(list_.size())));
    const bool fresh = l == list_.size();
    if (list_.empty() && !out_.empty()) out_ += '\n';
    const Level was = fresh ? Level{} : list_[l];
    list_.resize(l);
    Level now{l == 0 ? 0 : list_.back().column, n, '-'};
    if (number) {
        now.mark = !fresh && (was.mark == '.' || was.mark == ')') ? was.mark : '.';
        if (!fresh && was.mark == now.mark && was.n + 1 != n) now.mark = now.mark == '.' ? ')' : '.';   // another list, not more of this one
        if (fresh && l > 0 && n != 1) out_ += '\n';
    }
    const std::string mark = number ? std::to_string(n) + now.mark : "-";
    out_ += std::string(static_cast<std::size_t>(now.column), ' ') + mark + " " + (words.empty() ? "\u00a0" : words) + "\n";
    now.column += static_cast<int>(mark.size()) + 1;
    list_.push_back(now);
}
void Page::more(std::string words) {
    if (list_.empty() || cell_) return paragraph(std::move(words));
    out_ += "\n" + std::string(static_cast<std::size_t>(list_.back().column), ' ') + guarded(std::move(words)) + "\n";
}
void Page::rule() { rule_ = !out_.empty() && !cell_; list_.clear(); }
void Page::code(std::string_view text, std::string_view lang) {
    if (cell_) { Words w; Look l; l.code = true; w.add(text, l); return line(w.take()); }
    std::size_t most = 2, run = 0;
    for (const char c : text) run = c == '`' ? run + 1 : 0, most = std::max(most, run);
    const std::string fence(most + 1, '`');
    block(fence + std::string(lang) + "\n" + std::string(text) + (text.ends_with('\n') ? "" : "\n") + fence);
}
void Page::table(Rows rows, std::string_view align) {
    while (!rows.empty() && std::ranges::all_of(rows.back(), [](const auto& c) { return c.empty(); })) rows.pop_back();
    std::size_t wide = 0;
    for (const auto& r : rows) for (std::size_t c = 0; c < r.size(); ++c) if (!r[c].empty()) wide = std::max(wide, c + 1);
    wide = std::min<std::size_t>(wide, 256);
    if (rows.empty() || wide == 0) return;
    if (cell_) {   // a table in a table: a line for each row
        for (const auto& r : rows) { std::string l; for (const auto& c : r) if (!c.empty()) l += (l.empty() ? "" : " \u00b7 ") + c; line(l); }
        return;
    }
    std::string out;
    for (std::size_t r = 0; r < rows.size(); ++r) {
        out += '|';
        for (std::size_t c = 0; c < wide; ++c) out += " " + (c < rows[r].size() ? in_cell(rows[r][c]) : std::string()) + " |";
        out += '\n';
        if (r > 0) continue;
        out += '|';
        for (std::size_t c = 0; c < wide; ++c) out += c < align.size() && align[c] == 'r' ? " ---: |" : c < align.size() && align[c] == 'c' ? " :---: |" : " --- |";
        out += '\n';
    }
    block(out);
}
std::string picture_tag(const std::string& file, std::string_view alt, double w, double h) {
    const auto quoted = [](std::string_view s) {
        std::string out;
        for (const char c : s) { if (c == '"') out += "&quot;"; else if (c == '&') out += "&amp;"; else if (c == '<') out += "&lt;"; else if (c == '\n' || c == '|') out += ' '; else out += c; }
        return out;
    };
    std::string out = "<img src=\"" + quoted(file) + "\" alt=\"" + quoted(alt) + "\"";
    if (w >= 1) out += " width=\"" + std::to_string(static_cast<int>(std::min(w, 4000.0))) + "\"";
    if (h >= 1) out += " height=\"" + std::to_string(static_cast<int>(std::min(h, 4000.0))) + "\"";
    return out + ">";
}
void Page::picture(const std::string& file, std::string_view alt, double w, double h) { if (cell_) line(picture_tag(file, alt, w, h)); else block("<p>" + picture_tag(file, alt, w, h) + "</p>"); }
void Page::fold(std::string_view summary, std::string_view md) {
    if (cell_) return block(md);
    block("<details><summary>" + std::string(summary) + "</summary>\n\n" + std::string(md) + (md.ends_with('\n') ? "\n" : "\n\n") + "</details>");
}
std::string Page::take() {
    list_.clear();
    rule_ = false;
    return std::exchange(out_, {});
}

std::string Pictures::keep(std::string_view b) {
    const auto head = b.substr(0, 1024);
    const char* type = b.starts_with("\x89PNG") ? "png" : b.starts_with("\xFF\xD8") ? "jpg" : b.starts_with("GIF8") ? "gif" : b.starts_with("BM") ? "bmp"
                     : b.starts_with("RIFF") && b.substr(0, 12).ends_with("WEBP") ? "webp" : b.starts_with("II*") || b.starts_with(std::string_view("MM\0*", 4)) ? "tiff"
                     : head.contains("ftypavif") ? "avif" : head.contains("<svg") ? "svg" : nullptr;
    if (!type || b.size() > left_ || count_ >= 20000 || folder_.empty()) return {};
    std::uint64_t h = 1469598103934665603u;
    for (const char c : b) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211u;
    char name[64];
    std::snprintf(name, sizeof name, "doc-%016llx.%s", static_cast<unsigned long long>(h), type);
    const std::filesystem::path to = std::filesystem::path(folder_) / name;
    std::error_code ec;
    if (std::filesystem::file_size(to, ec) != b.size() || ec) {
        std::ofstream f(to, std::ios::binary);
        if (!f.write(b.data(), static_cast<std::streamsize>(b.size()))) return {};
    }
    left_ -= b.size();
    ++count_;
    return to.string();
}

} // namespace eemacs::office
