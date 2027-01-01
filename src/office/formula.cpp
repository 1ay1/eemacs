#include "formula.hpp"
#include "words.hpp"

#include <algorithm>
#include <vector>

namespace eemacs::office {

namespace {

using xml::Node;

constexpr std::string_view kFunctions[] = {"arccos", "arcsin", "arctan", "cos", "cosh", "cot", "csc", "deg", "det", "dim", "exp", "gcd", "inf", "ker", "lim", "ln",
                                           "log", "max", "min", "sec", "sin", "sinh", "sup", "tan", "tanh"};

[[nodiscard]] std::string tex(std::string_view s) {
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (c == '\\') out += "\\backslash ";
        else if (c == '{' || c == '}' || c == '%' || c == '#' || c == '&' || c == '_' || c == '$') (out += '\\') += c;
        else if (c == '^') out += "\\hat{}";
        else if (c == '~') out += "\\sim ";
        else if (s.substr(i).starts_with("\u2061") || s.substr(i).starts_with("\u2062") || s.substr(i).starts_with("\u2063")) i += 2;   // (signs nobody sees)
        else out += c;
    }
    return out;
}
/// A name set upright, or a function TeX knows.
[[nodiscard]] std::string upright(const std::string& s) {
    const std::string t = trimmed(s);
    if (std::ranges::binary_search(kFunctions, std::string_view(t))) return "\\" + t + " ";
    std::string in;
    for (const char c : s) if (c != '{' && c != '}' && c != '\\' && c != '$') in += c;
    return "\\text{" + in + "}";
}
[[nodiscard]] std::string braced(const std::string& s) { return "{" + s + "}"; }
[[nodiscard]] std::string base(const std::string& s) { return s.size() == 1 || (s.starts_with('\\') && s.ends_with(' ')) ? s : braced(s); }

[[nodiscard]] std::string fence(std::string_view s, bool left) {
    const std::string side = left ? "\\left" : "\\right";
    if (s.empty()) return side + ".";
    if (s == "{" || s == "}") return side + "\\" + std::string(s);
    if (s == "\u27E8" || s == "\u2329") return side + "\\langle ";
    if (s == "\u27E9" || s == "\u232A") return side + "\\rangle ";
    if (s == "\u2016" || s == "\u2225") return side + "\\|";
    if (s == "\u230A") return side + "\\lfloor ";
    if (s == "\u230B") return side + "\\rfloor ";
    if (s == "\u2308") return side + "\\lceil ";
    if (s == "\u2309") return side + "\\rceil ";
    if (s == "(" || s == ")" || s == "[" || s == "]" || s == "|" || s == "/") return side + std::string(s);
    return side + "." + tex(s);
}
[[nodiscard]] std::string large(std::string_view s) {
    if (s == "\u2211") return "\\sum";
    if (s == "\u220F") return "\\prod";
    if (s == "\u2210") return "\\coprod";
    if (s == "\u222C") return "\\iint";
    if (s == "\u222D") return "\\iiint";
    if (s == "\u222E") return "\\oint";
    if (s == "\u22C3") return "\\bigcup";
    if (s == "\u22C2") return "\\bigcap";
    if (s == "\u22C1") return "\\bigvee";
    if (s == "\u22C0") return "\\bigwedge";
    if (s.empty() || s == "\u222B") return "\\int";
    return tex(s);
}
[[nodiscard]] std::string accent(std::string_view s, const std::string& e) {
    const char* const with = s == "\u0305" || s == "\u00AF" || s == "\u203E" || s == "_" || s == "\u0304" ? "\\overline" : s == "\u20D7" || s == "\u2192" || s == "\u20D1" ? "\\vec"
                             : s == "\u0303" || s == "~" || s == "\u02DC" ? "\\tilde" : s == "\u0307" || s == "\u02D9" ? "\\dot" : s == "\u0308" || s == "\u00A8" ? "\\ddot"
                             : s == "\u030C" || s == "\u02C7" ? "\\check" : s == "\u0306" ? "\\breve" : s == "\u23DE" ? "\\overbrace" : s == "\u23DF" ? "\\underbrace" : "\\hat";
    return with + braced(e);
}

/// A switch of Word's: there without a value is on.
[[nodiscard]] bool on(const Node& n, std::string_view path) {
    const Node* k = n.child(path);
    if (!k) return false;
    const std::string v = k->at("val");
    return v.empty() || v == "1" || v == "on" || v == "true";
}

[[nodiscard]] std::string word(const Node& n);
[[nodiscard]] std::string words(const Node& n) { std::string out; for (const Node& k : n) out += word(k); return out; }
[[nodiscard]] std::string in(const Node& n, std::string_view name) { const Node* k = n.child(name); return k ? words(*k) : std::string(); }

std::string word(const Node& n) {
    if (n.name.empty()) return {};
    const auto is = xml::local(n.name);
    if (is == "r") {
        std::string t;
        for (const Node& k : n) if (k.is("t")) t += k.all_text();
        if (on(n, "rPr/nor")) return upright(t);
        if (std::ranges::binary_search(kFunctions, std::string_view(trimmed(t))) || (n.value("rPr/sty") == "p" && t.size() > 1 && std::ranges::all_of(t, [](unsigned char c) { return std::isalpha(c) || c == ' '; }))) return upright(t);
        return tex(t);
    }
    if (is == "f") {
        const std::string kind = n.value("fPr/type"), a = in(n, "num"), b = in(n, "den");
        if (kind == "lin" || kind == "skw") return braced(a) + "/" + braced(b);
        return kind == "noBar" ? "\\binom" + braced(a) + braced(b) : "\\frac" + braced(a) + braced(b);
    }
    if (is == "sSup") return base(in(n, "e")) + "^" + braced(in(n, "sup"));
    if (is == "sSub") return base(in(n, "e")) + "_" + braced(in(n, "sub"));
    if (is == "sSubSup") return base(in(n, "e")) + "_" + braced(in(n, "sub")) + "^" + braced(in(n, "sup"));
    if (is == "sPre") return "{}_" + braced(in(n, "sub")) + "^" + braced(in(n, "sup")) + base(in(n, "e"));
    if (is == "rad") { const std::string d = in(n, "deg"); return "\\sqrt" + (d.empty() || on(n, "radPr/degHide") ? "" : "[" + d + "]") + braced(in(n, "e")); }
    if (is == "nary") {
        std::string out = large(n.value("naryPr/chr"));
        if (n.value("naryPr/limLoc") == "undOvr" && out.contains("int")) out += "\\limits";
        if (const auto s = in(n, "sub"); !s.empty() && !on(n, "naryPr/subHide")) out += "_" + braced(s);
        if (const auto s = in(n, "sup"); !s.empty() && !on(n, "naryPr/supHide")) out += "^" + braced(s);
        return out + " " + in(n, "e");
    }
    if (is == "d") {
        const Node* const l = n.child("dPr/begChr"); const Node* const r = n.child("dPr/endChr");
        const std::string between = n.child("dPr/sepChr") ? tex(n.value("dPr/sepChr")) : "|";
        std::string mid;
        bool first = true;
        for (const Node& k : n) if (k.is("e")) { if (!first) mid += between; first = false; mid += words(k); }
        return fence(l ? l->at("val") : "(", true) + " " + mid + " " + fence(r ? r->at("val") : ")", false);
    }
    if (is == "m" || is == "eqArr") {
        std::string out = is == "m" ? "\\begin{matrix}" : "\\begin{aligned}";
        bool first = true;
        for (const Node& row : n) {
            if (!row.is("mr") && !row.is("e")) continue;
            if (!first) out += " \\\\ ";
            first = false;
            if (row.is("e")) { out += words(row); continue; }
            bool lead = true;
            for (const Node& c : row) if (c.is("e")) { if (!lead) out += " & "; lead = false; out += words(c); }
        }
        return out + (is == "m" ? "\\end{matrix}" : "\\end{aligned}");
    }
    if (is == "func") return in(n, "fName") + " " + in(n, "e");
    if (is == "limLow") { const auto e = trimmed(in(n, "e")); return (e.starts_with('\\') && !e.contains('{') ? e : "\\underset" + braced(in(n, "lim")) + braced(e)) + (e.starts_with('\\') && !e.contains('{') ? "_" + braced(in(n, "lim")) : ""); }
    if (is == "limUpp") return "\\overset" + braced(in(n, "lim")) + braced(in(n, "e"));
    if (is == "acc") return accent(n.child("accPr/chr") ? n.value("accPr/chr") : "\u0302", in(n, "e"));
    if (is == "bar") return (n.value("barPr/pos") == "top" ? "\\overline" : "\\underline") + braced(in(n, "e"));
    if (is == "groupChr") return (n.value("groupChrPr/pos") == "top" ? "\\overbrace" : "\\underbrace") + braced(in(n, "e"));
    if (is == "borderBox") return "\\boxed" + braced(in(n, "e"));
    if (is == "phant") return on(n, "phantPr/show") ? in(n, "e") : "\\phantom" + braced(in(n, "e"));
    if (is.ends_with("Pr")) return {};
    return words(n);
}

[[nodiscard]] std::vector<const Node*> elements(const Node& n) {
    std::vector<const Node*> out;
    for (const Node& k : n) if (!k.name.empty()) out.push_back(&k);
    return out;
}
[[nodiscard]] std::string web(const Node& n);
[[nodiscard]] std::string webs(const Node& n) { std::string out; for (const Node& k : n) out += web(k); return out; }

std::string web(const Node& n) {
    if (n.name.empty()) return {};
    const auto is = xml::local(n.name);
    const auto k = elements(n);
    const auto kid = [&](std::size_t i) { return i < k.size() ? web(*k[i]) : std::string(); };
    if (is == "mi" || is == "mn" || is == "mo" || is == "ms") {
        const std::string t = trimmed(n.all_text());
        if (is == "mi" && t.size() > 1 && std::ranges::all_of(t, [](unsigned char c) { return std::isalpha(c); })) return upright(t);
        if (is == "mo") if (const auto l = large(t); l.starts_with('\\') && l != tex(t)) return t.empty() ? "" : l + " ";
        return tex(t);
    }
    if (is == "mtext") return upright(n.all_text());
    if (is == "mspace") return "\\,";
    if (is == "mfrac") return (n.at("linethickness") == "0" ? "\\binom" : "\\frac") + braced(kid(0)) + braced(kid(1));
    if (is == "msup") return base(kid(0)) + "^" + braced(kid(1));
    if (is == "msub") return base(kid(0)) + "_" + braced(kid(1));
    if (is == "msubsup") return base(kid(0)) + "_" + braced(kid(1)) + "^" + braced(kid(2));
    if (is == "msqrt") return "\\sqrt" + braced(webs(n));
    if (is == "mroot") return "\\sqrt[" + kid(1) + "]" + braced(kid(0));
    if (is == "munder" || is == "mover" || is == "munderover") {
        const std::string e = kid(0);
        const bool op = e.starts_with('\\') && !e.contains('{');   // a sum, a limit: its bounds
        if (is == "munderover") return op ? e + "_" + braced(kid(1)) + "^" + braced(kid(2)) : "\\overset" + braced(kid(2)) + braced("\\underset" + braced(kid(1)) + braced(e));
        if (op) return e + (is == "munder" ? "_" : "^") + braced(kid(1));
        const std::string what = k.size() > 1 ? trimmed(k[1]->all_text()) : "";
        if (is == "mover" && k.size() > 1 && k[1]->is("mo")) return accent(what, e);
        return (is == "munder" ? "\\underset" : "\\overset") + braced(kid(1)) + braced(e);
    }
    if (is == "mfenced") {
        std::string mid;
        for (std::size_t i = 0; i < k.size(); ++i) mid += (i ? "," : "") + web(*k[i]);
        return fence(n.has("open") ? n.at("open") : "(", true) + " " + mid + " " + fence(n.has("close") ? n.at("close") : ")", false);
    }
    if (is == "mtable") {
        std::string out = "\\begin{matrix}";
        for (std::size_t r = 0; r < k.size(); ++r) {
            if (r) out += " \\\\ ";
            const auto cells = elements(*k[r]);
            for (std::size_t c = 0; c < cells.size(); ++c) out += (c ? " & " : "") + webs(*cells[c]);
        }
        return out + "\\end{matrix}";
    }
    if (is == "mphantom") return "\\phantom" + braced(webs(n));
    if (is == "semantics") return kid(0);
    if (is == "annotation" || is == "annotation-xml") return {};
    return webs(n);
}

} // namespace

std::string omml(const Node& n) { return trimmed(words(n)); }
std::string mathml(const Node& n) { return trimmed(webs(n)); }

} // namespace eemacs::office
