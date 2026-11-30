#include <eemacs/core/layout.hpp>

#include <charconv>
#include <cstdio>

#include "sexp.hpp"

namespace eemacs::core {

namespace {

[[nodiscard]] std::string quote_string(std::string_view s) {
    std::string out = "\"";
    for (const char ch : s) {
        if (ch == '"' || ch == '\\') out += '\\';
        out += ch;
    }
    return out + '"';
}

[[nodiscard]] std::string unescape(std::string_view s) {
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) ++i;
        out += s[i];
    }
    return out;
}

[[nodiscard]] std::string number(float v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%g", static_cast<double>(v));
    return buf;
}

[[nodiscard]] std::optional<float> parse_number(std::string_view s) {
    float v = 0;
    const auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || p != s.data() + s.size() || !(v > 0)) return std::nullopt;
    return v;
}

[[nodiscard]] std::optional<int> parse_int(std::string_view s) {
    int v = 0;
    const auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || p != s.data() + s.size() || v < 0) return std::nullopt;
    return v;
}

void write(const LayoutNode& n, std::string& out) {
    if (n.kind == LayoutNode::Kind::window) {
        out += "(window " + quote_string(n.buffer) + (n.selected ? " t" : "");
        if (n.line || n.col) out += " :point (" + std::to_string(n.line) + " " + std::to_string(n.col) + ")";
        if (n.top) out += " :top " + std::to_string(n.top);
        if (n.tabs) {
            if (n.tabs->empty()) out += " :tabs nil";
            else {
                out += " :tabs (";
                for (std::size_t i = 0; i < n.tabs->size(); ++i) out += (i ? " " : "") + quote_string((*n.tabs)[i]);
                out += ')';
            }
        }
        out += ')';
        return;
    }
    out += n.kind == LayoutNode::Kind::row ? "(row (" : "(column (";
    for (std::size_t i = 0; i < n.children.size(); ++i) {
        if (i) out += ' ';
        out += number(i < n.weights.size() ? n.weights[i] : 1.0f);
    }
    out += ')';
    for (const auto& c : n.children) {
        out += ' ';
        write(c, out);
    }
    out += ')';
}

[[nodiscard]] std::optional<LayoutNode> read(const sexp::Datum& d) {
    const std::string_view h = d.head();
    if (h == "window") {
        if (d.kids.size() < 2 || d.kids[1].kind != sexp::Datum::Kind::string) return std::nullopt;
        LayoutNode w = LayoutNode::window(unescape(d.kids[1].text));
        for (std::size_t i = 2; i < d.kids.size(); ++i) {
            const auto& k = d.kids[i];
            if (k.is_atom("t")) { w.selected = true; continue; }
            if (k.is_atom(":point") && i + 1 < d.kids.size()) {
                const auto& p = d.kids[++i];
                if (p.kind != sexp::Datum::Kind::list || p.kids.size() != 2) return std::nullopt;
                const auto l = parse_int(p.kids[0].text), c = parse_int(p.kids[1].text);
                if (!l || !c) return std::nullopt;
                w.line = *l;
                w.col = *c;
                continue;
            }
            if (k.is_atom(":tabs") && i + 1 < d.kids.size()) {
                const auto& t = d.kids[++i];
                std::vector<std::string> names;
                if (!t.is_atom("nil")) {
                    if (t.kind != sexp::Datum::Kind::list) return std::nullopt;
                    for (const auto& e : t.kids) {
                        if (e.kind != sexp::Datum::Kind::string) return std::nullopt;
                        names.push_back(unescape(e.text));
                    }
                }
                w.tabs = std::move(names);
                continue;
            }
            if (k.is_atom(":top") && i + 1 < d.kids.size()) {
                const auto t = parse_int(d.kids[++i].text);
                if (!t) return std::nullopt;
                w.top = *t;
                continue;
            }
            // unknown keywords from a newer eemacs: skip the key and its value
            if (k.kind == sexp::Datum::Kind::atom && k.text.starts_with(':') && i + 1 < d.kids.size()) ++i;
        }
        return w;
    }
    if (h != "row" && h != "column") return std::nullopt;
    if (d.kids.size() < 3 || d.kids[1].kind != sexp::Datum::Kind::list) return std::nullopt;
    LayoutNode n{h == "row" ? LayoutNode::Kind::row : LayoutNode::Kind::column, {}, false, {}, {}, 0, 0, 0, std::nullopt};
    for (const auto& w : d.kids[1].kids) {
        if (w.kind != sexp::Datum::Kind::atom) return std::nullopt;
        const auto v = parse_number(w.text);
        if (!v) return std::nullopt;
        n.weights.push_back(*v);
    }
    for (std::size_t i = 2; i < d.kids.size(); ++i) {
        auto c = read(d.kids[i]);
        if (!c) return std::nullopt;
        n.children.push_back(std::move(*c));
    }
    n.weights.resize(n.children.size(), 1.0f);
    return n;
}

} // namespace

int LayoutNode::windows() const noexcept {
    if (kind == Kind::window) return 1;
    int n = 0;
    for (const auto& c : children) n += c.windows();
    return n;
}

std::string layout_to_lisp(const LayoutNode& n) {
    std::string out;
    write(n, out);
    return out;
}

std::optional<LayoutNode> layout_from_lisp(std::string_view lisp) {
    sexp::Reader r(lisp);
    const auto all = r.read_all();
    if (all.size() != 1) return std::nullopt;
    const sexp::Datum* d = &all[0];
    if (const auto* q = d->quoted()) d = q;
    return read(*d);
}

std::string_view layouts_symbol(Frontend f) noexcept {
    return f == Frontend::gui ? "eemacs-gui-tab-layouts" : "eemacs-tui-tab-layouts";
}

void save_layouts(Config& c, std::span<const std::optional<LayoutNode>> layouts, Frontend f) {
    std::string out = "'(";
    for (std::size_t i = 0; i < layouts.size(); ++i) {
        if (i) out += ' ';
        out += layouts[i] ? layout_to_lisp(*layouts[i]) : std::string("nil");
    }
    c.set(layouts_symbol(f), out + ")");
}

std::vector<std::optional<LayoutNode>> restore_layouts(const Config& c, Frontend f) {
    std::vector<std::optional<LayoutNode>> out;
    const auto v = c.get(layouts_symbol(f));
    if (!v) return out;
    sexp::Reader r(*v);
    const auto all = r.read_all();
    if (all.size() != 1) return out;
    const sexp::Datum* list = &all[0];
    if (const auto* q = list->quoted()) list = q;
    if (list->kind != sexp::Datum::Kind::list) return out;
    for (const auto& d : list->kids) out.push_back(d.is_atom("nil") ? std::nullopt : read(d));
    return out;
}

} // namespace eemacs::core
