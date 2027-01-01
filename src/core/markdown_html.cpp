// eemacs::core — markdown_tree.hpp: a tree as HTML, written as the
// specification's examples and GitHub write it.

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "markdown_tree.hpp"

#include <eemacs/core/document.hpp>
#include <eemacs/core/figure.hpp>
#include <eemacs/core/markdown.hpp>

#include <maya/widget/xibe/markdown/engine/cm_util.hpp>

namespace eemacs::core::markdown::tree {

namespace {

namespace cm = maya::md_detail::engine;

[[nodiscard]] std::string safe(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (const char c : s) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else out += c;
    }
    return out;
}
/// An address with the letters no address has written as %XX.
[[nodiscard]] std::string address(std::string_view s) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const auto c = static_cast<unsigned char>(s[i]);
        if (c == '&') out += "&amp;";
        else if (c == '\'') out += "&#x27;";
        else if (std::isalnum(c) || std::string_view("-_.+!*(),%#@?=;:/,+$~").contains(static_cast<char>(c))) out += static_cast<char>(c);
        else out += '%', out += kHex[c >> 4], out += kHex[c & 15];
    }
    return out;
}

class Writer {
public:
    Writer(const Tree& t, const HtmlOptions& o) : t_(t), o_(o) {}

    [[nodiscard]] std::string all() {
        kids(*t_.root, false);
        if (!t_.notes.empty()) {
            line();
            out_ += "<section class=\"footnotes\">\n<ol>\n";
            for (const Node* n : t_.notes) {
                const std::string id = address(cm::normalize_label(n->info));
                out_ += "<li id=\"fn-" + id + "\">\n";
                kids(*n, false);
                const std::string back = " <a href=\"#fnref-" + id + "\" class=\"back\" aria-label=\"Back\">\u21a9</a>";
                if (out_.ends_with("</p>\n")) out_.insert(out_.size() - 5, back); else out_ += back + "\n";
                out_ += "</li>\n";
            }
            out_ += "</ol>\n</section>\n";
        }
        return std::move(out_);
    }

private:
    const Tree&        t_;
    const HtmlOptions& o_;
    std::string        out_;
    Slugs              slugs_;

    void line() { if (!out_.empty() && out_.back() != '\n') out_ += '\n'; }

    void spans(const std::list<Inline>& l) {
        using K = Inline::Kind;
        const auto in = [&](const char* tag, const std::list<Inline>& kids) { out_ += std::string("<") + tag + ">"; spans(kids); out_ += std::string("</") + tag + ">"; };
        for (const auto& s : l) switch (s.kind) {
            case K::text: out_ += safe(s.text); break;
            case K::soft: out_ += '\n'; break;
            case K::hard: out_ += "<br />\n"; break;
            case K::code: out_ += "<code>" + safe(s.text) + "</code>"; break;
            case K::emph: in("em", s.kids); break;
            case K::strong: in("strong", s.kids); break;
            case K::strike: in("del", s.kids); break;
            case K::mark: in("mark", s.kids); break;
            case K::html: out_ += o_.raw ? s.text : safe(s.text); break;
            case K::math: {
                const std::string drawn = o_.math ? o_.math(s) : std::string();
                out_ += drawn.empty() ? "<code class=\"math\">" + safe(s.text) + "</code>" : drawn;
                break;
            }
            case K::note: {
                const auto id = cm::normalize_label(s.text);
                const auto at = std::ranges::find_if(t_.notes, [&](const Node* n) { return cm::normalize_label(n->info) == id; });
                out_ += "<sup><a href=\"#fn-" + address(id) + "\" id=\"fnref-" + address(id) + "\">" + std::to_string(at - t_.notes.begin() + 1) + "</a></sup>";
                break;
            }
            case K::link:
                out_ += "<a href=\"" + address(s.dest) + "\"" + (s.title.empty() ? "" : " title=\"" + safe(s.title) + "\"") + ">";
                spans(s.kids);
                out_ += "</a>";
                break;
            case K::image:
                out_ += "<img src=\"" + (o_.picture ? o_.picture(s.dest) : address(s.dest)) + "\" alt=\"" + safe(alt(s.kids)) + "\"" + (s.title.empty() ? "" : " title=\"" + safe(s.title) + "\"") + " />";
                break;
        }
    }
    [[nodiscard]] static std::string alt(const std::list<Inline>& l) {
        std::string out;
        for (const auto& s : l) out += s.kind == Inline::Kind::soft || s.kind == Inline::Kind::hard ? "\n" : s.kind == Inline::Kind::text || s.kind == Inline::Kind::code ? s.text : alt(s.kids);
        return out;
    }

    void kids(const Node& n, bool tight) { for (const auto& k : n.kids) block(*k, tight); }

    void block(const Node& n, bool tight) {
        using K = Node::Kind;
        switch (n.kind) {
            case K::document: kids(n, false); break;
            case K::note: break;   // (at the end)
            case K::quote:
                line();
                if (n.info.empty()) out_ += "<blockquote>\n";
                else {
                    std::string says = n.info;
                    says[0] = static_cast<char>(says[0] - 'a' + 'A');
                    out_ += "<blockquote class=\"alert " + n.info + "\">\n<p class=\"title\">" + says + "</p>\n";
                }
                kids(n, false);
                line();
                out_ += "</blockquote>\n";
                break;
            case K::list: {
                line();
                const bool tasks = std::ranges::any_of(n.kids, [](const auto& k) { return k->task != 0; });
                out_ += n.ordered ? "<ol" : "<ul";
                if (n.ordered && n.start != 1) out_ += " start=\"" + std::to_string(n.start) + "\"";
                out_ += tasks ? " class=\"tasks\">\n" : ">\n";
                for (const auto& k : n.kids) {
                    out_ += "<li>";
                    if (k->task) out_ += std::string("<input type=\"checkbox\"") + (k->task == 'x' ? " checked=\"\"" : "") + " disabled=\"\" /> ";
                    for (const auto& b : k->kids) block(*b, n.tight);
                    out_ += "</li>\n";
                }
                out_ += n.ordered ? "</ol>\n" : "</ul>\n";
                break;
            }
            case K::item: kids(n, tight); break;
            case K::paragraph:
                if (tight) { spans(n.spans); break; }
                line();
                out_ += "<p>";
                spans(n.spans);
                out_ += "</p>\n";
                break;
            case K::heading: {
                line();
                const std::string h = "h" + std::to_string(n.level);
                out_ += "<" + h + (o_.ids ? " id=\"" + safe(slugs_.next(plain(n.spans))) + "\"" : "") + ">";
                spans(n.spans);
                out_ += "</" + h + ">\n";
                break;
            }
            case K::code: case K::math: {
                line();
                if (const std::string drawn = o_.block ? o_.block(n) : std::string(); !drawn.empty()) { out_ += drawn + "\n"; break; }
                const std::string info = cm::decode_entities(n.info);
                std::string lang;
                for (std::size_t i = 0; i < info.size() && info[i] != ' '; ++i) {
                    if (info[i] == '\\' && i + 1 < info.size() && std::ispunct(static_cast<unsigned char>(info[i + 1]))) ++i;
                    lang += info[i];
                }
                if (n.kind == K::math) lang = "math";
                out_ += lang.empty() ? "<pre><code>" : "<pre><code class=\"language-" + safe(lang) + "\">";
                out_ += safe(n.text) + "</code></pre>\n";
                break;
            }
            case K::html: line(); out_ += o_.raw ? n.text : "<pre>" + safe(n.text) + "</pre>\n"; if (out_.ends_with('\n')) out_.pop_back(); out_ += '\n'; break;
            case K::rule: line(); out_ += "<hr />\n"; break;
            case K::table: {
                line();
                out_ += "<table>\n<thead>\n";
                for (std::size_t r = 0; r < n.rows.size(); ++r) {
                    if (r == 1) out_ += "<tbody>\n";
                    out_ += "<tr>\n";
                    for (std::size_t k = 0; k < n.rows[r].size(); ++k) {
                        const char* t = r == 0 ? "th" : "td";
                        const char a = k < n.align.size() ? n.align[k] : '-';
                        out_ += std::string("<") + t + (a == 'c' ? " align=\"center\"" : a == 'r' ? " align=\"right\"" : a == 'l' ? " align=\"left\"" : "") + ">";
                        spans(n.rows[r][k]);
                        out_ += std::string("</") + t + ">\n";
                    }
                    out_ += "</tr>\n";
                    if (r == 0) out_ += "</thead>\n";
                }
                out_ += n.rows.size() > 1 ? "</tbody>\n</table>\n" : "</table>\n";
                break;
            }
        }
    }
};

} // namespace

std::string html(const Tree& t, const HtmlOptions& o) { return Writer(t, o).all(); }

std::string escaped(std::string_view s) { return safe(s); }
std::string address_of(std::string_view s) { return address(s); }

} // namespace eemacs::core::markdown::tree

namespace eemacs::core::markdown {

namespace {

/// The page's look: GitHub's proportions, light or dark as the reader's system
/// is, and plain black on white on paper.
constexpr std::string_view kStyle = R"(
:root{color-scheme:light dark;--ink:#1f2328;--dim:#59636e;--ground:#fff;--soft:#f6f8fa;--line:#d1d9e0;--link:#0969da;
--keyword:#cf222e;--type:#953800;--function:#8250df;--number:#0550ae;--string:#0a3069;--comment:#59636e;--constant:#0550ae;--builtin:#0550ae;
--note:#0969da;--tip:#1a7f37;--important:#8250df;--warning:#9a6700;--caution:#cf222e}
@media (prefers-color-scheme:dark){:root{--ink:#e6edf3;--dim:#9198a1;--ground:#0d1117;--soft:#151b23;--line:#3d444d;--link:#4493f8;
--keyword:#ff7b72;--type:#ffa657;--function:#d2a8ff;--number:#79c0ff;--string:#a5d6ff;--comment:#9198a1;--constant:#79c0ff;--builtin:#79c0ff;
--note:#4493f8;--tip:#3fb950;--important:#ab7df8;--warning:#d29922;--caution:#f85149}}
*{box-sizing:border-box}
body{margin:0;background:var(--ground);color:var(--ink);font:16px/1.6 system-ui,-apple-system,"Segoe UI",Inter,"Noto Sans",Helvetica,Arial,sans-serif}
main{max-width:860px;margin:0 auto;padding:40px 32px 80px}
h1,h2,h3,h4,h5,h6{line-height:1.3;margin:1.6em 0 .6em;font-weight:650}h1{font-size:2em;margin-top:0}h2{font-size:1.5em}h3{font-size:1.25em}h4,h5,h6{font-size:1em}h6{color:var(--dim)}
h1,h2{padding-bottom:.3em;border-bottom:1px solid var(--line)}
p,ul,ol,pre,table,blockquote,details,figure{margin:0 0 1em}li>p{margin:.4em 0}ul,ol{padding-left:2em}li+li{margin-top:.25em}
a{color:var(--link);text-decoration:underline;text-underline-offset:.2em}img,svg{max-width:100%;height:auto}img{vertical-align:middle}
hr{height:3px;border:0;background:var(--line);margin:1.8em 0}
code,kbd,pre{font-family:ui-monospace,"JetBrains Mono",SFMono-Regular,Menlo,Consolas,monospace;font-size:.88em}
code{background:color-mix(in srgb,var(--dim) 16%,transparent);padding:.2em .4em;border-radius:5px}
pre{background:var(--soft);border:1px solid var(--line);border-radius:8px;padding:14px 16px;overflow:auto;line-height:1.5}pre code{background:none;padding:0;font-size:1em}
kbd{border:1px solid var(--line);border-bottom-width:2px;border-radius:5px;padding:.1em .4em;background:var(--soft)}
table{border-collapse:collapse;display:block;width:max-content;max-width:100%;overflow:auto}th,td{border:1px solid var(--line);padding:.4em .9em}th{background:var(--soft)}td code,th code{white-space:nowrap}
summary{cursor:pointer}
blockquote{border-left:.25em solid var(--line);padding:0 1em;color:var(--dim)}blockquote>:last-child{margin-bottom:0}
.alert{color:inherit;border-color:var(--tone)}.alert .title{color:var(--tone);font-weight:600;margin-bottom:.4em}
.note{--tone:var(--note)}.tip{--tone:var(--tip)}.important{--tone:var(--important)}.warning{--tone:var(--warning)}.caution{--tone:var(--caution)}
.tasks{list-style:none;padding-left:1.4em}.tasks>li>input{margin:0 .5em 0 -1.4em;vertical-align:middle}
mark{background:color-mix(in srgb,var(--warning) 35%,transparent);color:inherit;border-radius:3px;padding:0 .15em}
.formula{display:block;text-align:center;margin:1em 0;overflow-x:auto}.diagram{text-align:center}.footnotes{border-top:1px solid var(--line);margin-top:2.5em;padding-top:1em;font-size:.9em;color:var(--dim)}
.keyword,.preproc{color:var(--keyword)}.type{color:var(--type)}.function{color:var(--function)}.number{color:var(--number)}.string{color:var(--string)}.comment{color:var(--comment);font-style:italic}.constant,.property{color:var(--constant)}.builtin{color:var(--builtin)}
@media print{:root{color-scheme:light;--ink:#000;--ground:#fff;--soft:#f6f8fa;--line:#ccc;--dim:#444;--link:#0550ae}main{max-width:none;padding:0}pre,table,img,svg{break-inside:avoid}h1,h2,h3{break-after:avoid}pre{white-space:pre-wrap}}
)";

[[nodiscard]] std::string_view kind_of(Syntax s) {
    switch (s) {
        case Syntax::keyword: return "keyword";
        case Syntax::type: return "type";
        case Syntax::function: return "function";
        case Syntax::number: return "number";
        case Syntax::string: return "string";
        case Syntax::comment: return "comment";
        case Syntax::constant: return "constant";
        case Syntax::property: return "property";
        case Syntax::builtin: return "builtin";
        case Syntax::preproc: return "preproc";
        default: return {};
    }
}
[[nodiscard]] std::string coloured(std::string_view text, std::string_view lang) {
    const auto d = Document::from(text, lang_named(lang));
    std::string out;
    for (int i = 0; i < d.line_count(); ++i) {
        const std::string_view s = d.line(i);
        if (i + 1 == d.line_count() && s.empty()) break;
        std::size_t at = 0;
        for (const auto& sp : d.syntax(i)) {
            const std::size_t a = std::max<std::size_t>(sp.beg, at), e = std::min<std::size_t>(sp.end, s.size());
            const auto kind = kind_of(sp.syntax);
            if (e <= a || kind.empty()) continue;
            out += tree::escaped(s.substr(at, a - at)) + "<span class=\"" + std::string(kind) + "\">" + tree::escaped(s.substr(a, e - a)) + "</span>";
            at = e;
        }
        out += tree::escaped(s.substr(std::min(at, s.size()))) + "\n";
    }
    return out;
}

} // namespace

std::string picture_data(const std::string& dir, std::string_view name) {
    name = name.substr(0, name.find_first_of("?#"));
    std::string file;
    for (std::size_t i = 0; i < name.size(); ++i) {
        const auto digit = [&](std::size_t k) { const char c = name[k]; return c >= '0' && c <= '9' ? c - '0' : std::tolower(static_cast<unsigned char>(c)) - 'a' + 10; };
        if (name[i] == '%' && i + 2 < name.size() && std::isxdigit(static_cast<unsigned char>(name[i + 1])) && std::isxdigit(static_cast<unsigned char>(name[i + 2]))) {
            file += static_cast<char>(digit(i + 1) * 16 + digit(i + 2));
            i += 2;
        } else file += name[i];
    }
    const auto at = std::filesystem::path(dir) / file;
    std::string ext = at.extension().string();
    std::ranges::transform(ext, ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const std::string_view type = ext == ".png" ? "image/png" : ext == ".jpg" || ext == ".jpeg" ? "image/jpeg" : ext == ".gif" ? "image/gif" : ext == ".svg" ? "image/svg+xml"
                                  : ext == ".webp" ? "image/webp" : ext == ".avif" ? "image/avif" : "";
    std::error_code ec;
    if (type.empty() || !std::filesystem::is_regular_file(at, ec) || std::filesystem::file_size(at, ec) > 20'000'000 || ec) return {};
    std::ifstream in(at, std::ios::binary);
    const std::string s((std::istreambuf_iterator<char>(in)), {});
    static constexpr char k64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out = "data:" + std::string(type) + ";base64,";
    out.reserve(out.size() + s.size() * 4 / 3 + 4);
    for (std::size_t i = 0; i < s.size(); i += 3) {
        const auto b = [&](std::size_t k) { return i + k < s.size() ? static_cast<unsigned>(static_cast<unsigned char>(s[i + k])) : 0u; };
        const unsigned v = b(0) << 16 | b(1) << 8 | b(2);
        out += k64[v >> 18];
        out += k64[v >> 12 & 63];
        out += i + 1 < s.size() ? k64[v >> 6 & 63] : '=';
        out += i + 2 < s.size() ? k64[v & 63] : '=';
    }
    return out;
}

std::string page(std::string_view text, const PageOptions& o) {
    const auto t = tree::read(text);
    tree::HtmlOptions h;
    h.ids = true;
    h.picture = [&](std::string_view file) {
        const std::string data = o.picture && !file.contains("://") ? o.picture(file) : std::string();
        return data.empty() ? tree::address_of(file) : data;
    };
    const auto formula = [](std::string_view tex, bool display) {
        const Figure f = math_figure(tex, display, display ? 18.5f : 17, "currentColor");
        if (!f.ok()) return std::string();
        if (display) return "<span class=\"formula\">" + f.svg + "</span>";
        return "<span style=\"display:inline-block;height:" + std::to_string(f.h) + "px;vertical-align:" + std::to_string(f.baseline - f.h) + "px\">" + f.svg + "</span>";
    };
    h.math = [&](const tree::Inline& s) { return formula(s.text, s.display); };
    h.block = [&](const tree::Node& n) {
        const std::string lang = n.info.substr(0, n.info.find_first_of(" {,"));
        if (n.kind == tree::Node::Kind::math || lang == "math") return formula(n.text, true);
        if (lang == "mermaid")
            if (const Figure f = diagram_figure(n.text, {}); f.ok()) return "<figure class=\"diagram\">" + f.svg + "</figure>";
        return "<pre><code>" + coloured(n.text, lang) + "</code></pre>";
    };
    std::string title = o.title;
    for (const auto& k : t.root->kids)
        if (k->kind == tree::Node::Kind::heading && k->level == 1) { title = tree::plain(k->spans); break; }
    return "<!doctype html>\n<html>\n<head>\n<meta charset=\"utf-8\">\n<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n<title>" + tree::escaped(title) +
           "</title>\n<style>" + std::string(kStyle) + "</style>\n</head>\n<body>\n<main>\n" + tree::html(t, h) + "</main>\n</body>\n</html>\n";
}

} // namespace eemacs::core::markdown
