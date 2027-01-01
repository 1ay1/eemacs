#include "markup.hpp"

#include <algorithm>
#include <cctype>
#include <map>

namespace eemacs::office {

Lines lines(std::string_view text) {
    Lines out;
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    while (!text.empty()) {
        const auto e = std::min(text.find('\n'), text.size());
        std::string l;
        std::size_t column = 0;
        for (const char c : text.substr(0, e)) {
            if (c == '\t') { const std::size_t n = 8 - column % 8; l.append(n, ' '); column += n; }
            else if (c != '\r' && c != '\0') { l += c; column += (static_cast<unsigned char>(c) & 0xC0) != 0x80; }
        }
        l.erase(l.find_last_not_of(' ') + 1);
        out.push_back(std::move(l));
        text.remove_prefix(std::min(e + 1, text.size()));
    }
    return out;
}
bool blank(std::string_view l) { return l.find_first_not_of(' ') == l.npos; }
std::size_t indent(std::string_view l) { return std::min(l.find_first_not_of(' '), l.size()); }
Lines moved(const Lines& in, std::size_t from, std::size_t to, std::size_t keep) {
    to = std::min(to, in.size());
    while (from < to && blank(in[from])) ++from;
    while (to > from && blank(in[to - 1])) --to;
    std::size_t least = std::string::npos;
    for (std::size_t i = from; i < to; ++i) if (!blank(in[i])) least = std::min(least, indent(in[i]));
    Lines out;
    for (std::size_t i = from; i < to; ++i) out.push_back(blank(in[i]) ? std::string() : std::string(keep, ' ') + in[i].substr(least));
    return out;
}
std::string joined(const Lines& in, std::string_view with) {
    std::string out;
    for (std::size_t i = 0; i < in.size(); ++i) { if (i > 0) out += with; out += in[i]; }
    return out;
}

std::string hung(std::string_view mark, std::string_view md) {
    std::string all(md.empty() ? "\u00a0\n" : md);
    // a list right under an item's words belongs close to them
    if (const auto at = std::min(all.find("\n\n- "), all.find("\n\n1. ")); at != all.npos && !all.substr(0, at).contains('\n')) all.erase(at, 1);
    std::string out = under(all, std::string(mark.size(), ' '));
    if (all.front() == '\n') return std::string(mark) + out;
    return out.replace(0, mark.size(), mark);
}
std::string set_in(std::string_view md) { return "<dl><dd>\n\n" + std::string(md) + (md.ends_with('\n') ? "\n" : "\n\n") + "</dd></dl>"; }
std::string boxed(std::string_view kind, std::string_view md) {
    std::string k(kind);
    std::ranges::transform(k, k.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return "> [!" + k + "]\n" + under(md, "> ");
}
std::string slug(std::string_view words) {
    std::string out;
    for (const char c : lower(trimmed(words))) {
        if (c == ' ' || c == '\n') out += '-';
        else if (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || static_cast<unsigned char>(c) >= 0x80) out += c;
    }
    return out;
}
std::string anchor(std::string_view id) {
    std::string out(id);
    std::ranges::replace_if(out, [](char c) { return c == '"' || c == '<' || c == '>' || c == '&' || c == ' ' || c == '\n'; }, '-');
    return out.empty() ? out : "<a id=\"" + out + "\"></a>";
}
std::string math(std::string_view tex, bool block) {
    std::string t = trimmed(tex);
    std::erase(t, '$');
    if (t.empty()) return t;
    if (block) return "$$\n" + t + "\n$$";
    std::ranges::replace(t, '\n', ' ');
    return "$" + t + "$";
}
bool pictured(std::string_view file) {
    const std::string l = lower(file);
    return std::ranges::any_of(std::initializer_list<std::string_view>{".png", ".jpg", ".jpeg", ".gif", ".svg", ".webp", ".bmp", ".avif", ".tif", ".tiff"}, [&](std::string_view e) { return l.ends_with(e); });
}
std::size_t web_address(std::string_view s) {
    std::size_t n = 0;
    for (const std::string_view k : {"https://", "http://", "ftp://", "mailto:"}) if (s.starts_with(k)) n = k.size();
    if (n == 0) return 0;
    const std::size_t head = n;
    int open = 0;
    while (n < s.size() && static_cast<unsigned char>(s[n]) > 32 && !std::string_view("<>\"[]{}|\\^`").contains(s[n])) {
        if (s[n] == '(') ++open;
        if (s[n] == ')' && open-- == 0) break;
        ++n;
    }
    while (n > head && std::string_view(".,;:!?'*_").contains(s[n - 1])) --n;   // the sentence's, not the address's
    return n > head ? n : 0;
}
std::string language(std::string_view name) {
    std::string out;
    for (const char c : name.substr(0, 40)) { if (std::isalnum(static_cast<unsigned char>(c)) || std::string_view("+-#_.").contains(c)) out += c; else break; }
    return out;
}

std::string_view sign(std::string_view name) {
    static constexpr std::string_view kSigns =
        "alpha α beta β gamma γ delta δ epsilon ε varepsilon ε zeta ζ eta η theta θ vartheta ϑ iota ι kappa κ lambda λ mu μ nu ν xi ξ omicron ο pi π rho ρ sigma σ varsigma ς sigmaf ς tau τ upsilon υ phi φ varphi φ chi χ psi ψ omega ω "
        "Alpha Α Beta Β Gamma Γ Delta Δ Epsilon Ε Zeta Ζ Eta Η Theta Θ Iota Ι Kappa Κ Lambda Λ Mu Μ Nu Ν Xi Ξ Omicron Ο Pi Π Rho Ρ Sigma Σ Tau Τ Upsilon Υ Phi Φ Chi Χ Psi Ψ Omega Ω "
        "rarr → to → rightarrow → larr ← leftarrow ← gets ← uarr ↑ uparrow ↑ darr ↓ downarrow ↓ harr ↔ leftrightarrow ↔ rArr ⇒ Rightarrow ⇒ lArr ⇐ Leftarrow ⇐ hArr ⇔ Leftrightarrow ⇔ mapsto ↦ "
        "times × div ÷ pm ± plusmn ± mp ∓ cdot ⋅ middot · bull • bullet • deg ° copy © copyright © reg ® trade ™ texttrademark ™ textregistered ® textcopyright © euro € EUR € texteuro € pound £ pounds £ yen ¥ cent ¢ sect § S § para ¶ P ¶ "
        "ge ≥ geq ≥ le ≤ leq ≤ ne ≠ neq ≠ approx ≈ asymp ≈ equiv ≡ sim ∼ propto ∝ prop ∝ infin ∞ infty ∞ sum ∑ prod ∏ int ∫ part ∂ partial ∂ nabla ∇ radic √ surd √ forall ∀ exist ∃ exists ∃ isin ∈ in ∈ notin ∉ empty ∅ emptyset ∅ cap ∩ cup ∪ sub ⊂ subset ⊂ sup ⊃ supset ⊃ and ∧ or ∨ not ¬ neg ¬ there4 ∴ therefore ∴ "
        "laquo « raquo » lsquo ‘ rsquo ’ ldquo “ rdquo ” sbquo ‚ bdquo „ ndash – mdash — textendash – textemdash — hellip … dots … ldots … textellipsis … dagger † dag † Dagger ‡ ddag ‡ check ✓ checkmark ✓ star ⋆ hearts ♥ spades ♠ clubs ♣ diams ♦ smiley ☺ "
        "amp & lt < gt > quot \" vert | vbar | slash / under _ tilde ~ textasciitilde ~ textbackslash \\ backslash \\ textbar | textless < textgreater > hash # num # percnt % dollar $ ast ∗ lbrace { rbrace } "
        "aacute á eacute é iacute í oacute ó uacute ú agrave à egrave è acirc â ecirc ê ocirc ô auml ä euml ë iuml ï ouml ö uuml ü Auml Ä Ouml Ö Uuml Ü szlig ß ss ß aring å Aring Å aa å AA Å aelig æ AElig Æ ae æ AE Æ oe œ OE Œ oslash ø Oslash Ø o ø O Ø l ł L Ł ccedil ç ntilde ñ i ı frac12 ½ frac14 ¼ frac34 ¾ sup2 ² sup3 ³ ";
    static const auto all = [] {
        std::map<std::string_view, std::string_view> m{{"nbsp", "\u00a0"}, {"quad", "\u2003"}, {"qquad", "\u2003\u2003"}, {"shy", "\u00ad"}, {"zwnj", "\u200c"}};
        for (std::string_view s = kSigns; !s.empty();) {
            const auto a = s.find(' '), b = s.find(' ', a + 1);
            m.emplace(s.substr(0, a), s.substr(a + 1, b - a - 1));
            s.remove_prefix(b + 1);
        }
        return m;
    }();
    const auto it = all.find(name);
    return it == all.end() ? std::string_view() : it->second;
}

} // namespace eemacs::office
