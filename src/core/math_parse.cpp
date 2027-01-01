#include "math_detail.hpp"

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

namespace eemacs::core::math {

namespace {

constexpr int kRed = 0xd1242f;   // what is not known, as it is written
constexpr float kMu = 1000.0f / 18;

struct Tok {
    char32_t c = 0;      // 0: the end; 1: a command, `name` without its backslash
    std::string name;
    [[nodiscard]] bool is(std::string_view command) const noexcept { return c == 1 && name == command; }
};
struct Macro { int args = 0; std::optional<std::vector<Tok>> first; std::vector<Tok> body; };

enum class Op : std::uint8_t {
    space, skip, swallow, ignore, frac, sqrt, left, big, accent, line, brace, set, arrow, face, old_face, bold, text, fn, operatorname, limits,
    begin, tag, color, textcolor, colorbox, fcolorbox, framed, phantom, smash, lap, negate, atom, choice, style, size, define, def, let, declare, raise,
    rule, sign, small, dots, math, href, prescript, infix, mathsign, textaccent,
};
struct Command { Op op; int n = 0; char32_t code = 0, code2 = 0; float x = 0; Face face{}; };

[[nodiscard]] const Command* command(std::string_view name) {
    static const auto all = [] {
        std::unordered_map<std::string_view, Command> m;
        const auto put = [&](std::initializer_list<std::string_view> names, const Command& c) { for (const auto n : names) m.emplace(n, c); };
        const auto gap = [&](std::initializer_list<std::string_view> names, float x) { put(names, {.op = Op::space, .x = x}); };
        gap({",", "thinspace"}, 3 * kMu), gap({":", ">", "medspace"}, 4 * kMu), gap({";", "thickspace"}, 5 * kMu), gap({"!", "negthinspace"}, -3 * kMu);
        gap({"negmedspace"}, -4 * kMu), gap({"negthickspace"}, -5 * kMu), gap({"enspace", "enskip"}, 500), gap({"quad"}, 1000), gap({"qquad"}, 2000);
        gap({" ", "space", "nobreakspace"}, 250);
        put({"hspace", "hskip", "kern", "mkern", "mskip", "mspace"}, {Op::skip});
        put({"label", "htmlClass", "htmlId", "htmlStyle", "htmlData", "hypertarget", "vspace"}, {Op::swallow});
        put({"relax", "nobreak", "allowbreak", "displaylimits", "nonumber", "notag", "hfill", "hfil", "noindent", "centering", "protect", "DOTSB", "DOTSI", "DOTSX",
             "/", "-", "hline", "hdashline", "normalfont", "null", "limitsfalse", "mathsurround"}, {Op::ignore});
        put({"frac"}, {Op::frac, -1}), put({"dfrac"}, {Op::frac, 0}), put({"tfrac"}, {Op::frac, 1}), put({"cfrac"}, {Op::frac, 4}), put({"genfrac"}, {Op::frac, 5});
        put({"binom"}, {Op::frac, -1, U'(', U')'}), put({"dbinom"}, {Op::frac, 0, U'(', U')'}), put({"tbinom"}, {Op::frac, 1, U'(', U')'});
        put({"over"}, {Op::infix, 1}), put({"atop"}, {Op::infix, 0}), put({"choose"}, {Op::infix, 0, U'(', U')'}), put({"above"}, {Op::infix, 2});
        put({"brace"}, {Op::infix, 0, U'{', U'}'}), put({"brack"}, {Op::infix, 0, U'[', U']'});
        put({"sqrt", "root"}, {Op::sqrt}), put({"left"}, {Op::left});
        const std::pair<std::string_view, float> sizes[] = {{"big", 1200}, {"Big", 1800}, {"bigg", 2400}, {"Bigg", 3000}};
        static constexpr std::string_view kBig[] = {"big", "bigl", "bigr", "bigm", "Big", "Bigl", "Bigr", "Bigm", "bigg", "biggl", "biggr", "biggm", "Bigg", "Biggl", "Biggr", "Biggm"};
        static constexpr Atom kSides[] = {Atom::ord, Atom::open, Atom::close, Atom::rel};
        for (std::size_t i = 0; i < std::size(kBig); ++i) put({kBig[i]}, {.op = Op::big, .n = static_cast<int>(kSides[i % 4]), .x = sizes[i / 4].second});
        const std::pair<std::string_view, char32_t> marks[] = {
            {"hat", 0x302}, {"bar", 0x304}, {"vec", 0x20D7}, {"dot", 0x307}, {"ddot", 0x308}, {"dddot", 0x20DB}, {"ddddot", 0x20DC}, {"tilde", 0x303}, {"acute", 0x301},
            {"grave", 0x300}, {"breve", 0x306}, {"check", 0x30C}, {"mathring", 0x30A}};
        for (const auto& [n, c] : marks) put({n}, {Op::accent, 0, c});
        put({"widehat"}, {Op::accent, 1, 0x302}), put({"widetilde"}, {Op::accent, 1, 0x303}), put({"widecheck"}, {Op::accent, 1, 0x30C});
        const std::pair<std::string_view, char32_t> texts[] = {{"'", 0x301}, {"`", 0x300}, {"^", 0x302}, {"\"", 0x308}, {"~", 0x303}, {"=", 0x304}, {".", 0x307},
            {"u", 0x306}, {"v", 0x30C}, {"H", 0x30B}, {"c", 0x327}, {"k", 0x328}, {"r", 0x30A}};
        for (const auto& [n, c] : texts) put({n}, {Op::textaccent, 0, c});
        put({"overline"}, {Op::line, 0}), put({"underline", "underbar"}, {Op::line, 1});
        // n: 1 under it, 2 a brace (what is written over it is centred there)
        put({"overbrace"}, {Op::brace, 2, 0x23DE}), put({"underbrace"}, {Op::brace, 3, 0x23DF}), put({"overbracket"}, {Op::brace, 2, 0x23B4});
        put({"underbracket"}, {Op::brace, 3, 0x23B5}), put({"overparen", "overgroup", "overarc", "wideparen"}, {Op::brace, 2, 0x23DC}), put({"underparen", "undergroup"}, {Op::brace, 3, 0x23DD});
        put({"overrightarrow", "Overrightarrow", "overrightharpoon"}, {Op::brace, 0, 0x20D7}), put({"overleftarrow", "overleftharpoon"}, {Op::brace, 0, 0x20D6});
        put({"overleftrightarrow"}, {Op::brace, 0, 0x20E1}), put({"underrightarrow"}, {Op::brace, 1, 0x20EF}), put({"underleftarrow"}, {Op::brace, 1, 0x20EE});
        put({"underleftrightarrow"}, {Op::brace, 1, 0x2194}), put({"utilde"}, {Op::brace, 1, 0x330});
        put({"overset"}, {Op::set, 0}), put({"underset"}, {Op::set, 1}), put({"stackrel", "stackbin"}, {Op::set, 2}), put({"overunderset"}, {Op::set, 3});
        const std::pair<std::string_view, char32_t> arrows[] = {
            {"xrightarrow", 0x2192}, {"xleftarrow", 0x2190}, {"xleftrightarrow", 0x2194}, {"xRightarrow", 0x21D2}, {"xLeftarrow", 0x21D0}, {"xLeftrightarrow", 0x21D4},
            {"xmapsto", 0x21A6}, {"xhookrightarrow", 0x21AA}, {"xhookleftarrow", 0x21A9}, {"xrightharpoonup", 0x21C0}, {"xrightharpoondown", 0x21C1},
            {"xleftharpoonup", 0x21BC}, {"xleftharpoondown", 0x21BD}, {"xlongequal", U'='}, {"xrightleftharpoons", 0x21CC}, {"xleftrightharpoons", 0x21CB},
            {"xtwoheadrightarrow", 0x21A0}, {"xtwoheadleftarrow", 0x219E}, {"xtofrom", 0x21C4}, {"xrightleftarrows", 0x21C4}, {"xrightequilibrium", 0x21CC}, {"xleftequilibrium", 0x21CB}};
        for (const auto& [n, c] : arrows) put({n}, {Op::arrow, 0, c});
        const auto face = [&](std::initializer_list<std::string_view> names, Op op, Face f) { put(names, {.op = op, .face = f}); };
        const Face rm{.given = true}, bf{.given = true, .bold = true}, it{.given = true, .italic = true}, sf{Family::sans, true}, tt{Family::mono, true}, cal{Family::calligraphic, true},
            scr{Family::script, true}, frak{Family::fraktur, true}, bb{Family::blackboard, true};
        face({"mathrm", "mathup", "mathnormalup", "symrm", "symup"}, Op::face, rm), face({"mathbf", "symbf"}, Op::face, bf), face({"mathit", "symit"}, Op::face, it);
        face({"mathsf", "symsf"}, Op::face, sf), face({"mathtt", "symtt"}, Op::face, tt), face({"mathcal", "symcal"}, Op::face, cal), face({"mathscr", "symscr"}, Op::face, scr);
        face({"mathfrak", "frak", "symfrak"}, Op::face, frak), face({"mathbb", "Bbb", "symbb"}, Op::face, bb), face({"mathnormal"}, Op::face, {});
        face({"mathbfit", "symbfit"}, Op::face, {.given = true, .bold = true, .italic = true}), face({"mathbfcal", "mathbfscr"}, Op::face, {Family::script, true, true});
        face({"mathsfit"}, Op::face, {Family::sans, true, false, true}), face({"mathbfsf"}, Op::face, {Family::sans, true, true}), face({"mathbffrak"}, Op::face, {Family::fraktur, true, true});
        face({"rm"}, Op::old_face, rm), face({"bf", "bfseries"}, Op::old_face, bf), face({"it", "itshape"}, Op::old_face, it), face({"sf"}, Op::old_face, sf);
        face({"tt", "ttfamily"}, Op::old_face, tt), face({"cal"}, Op::old_face, cal);
        put({"boldsymbol", "bm", "bold", "pmb"}, {Op::bold});
        // n: what is asked for: 0 plain, 1 as it is and bold, 2 and slanted
        face({"text", "mbox", "hbox", "textmd", "textsc"}, Op::text, {}), put({"textrm", "textnormal", "textup"}, {.op = Op::text, .n = 3, .face = rm});
        put({"textbf"}, {.op = Op::text, .n = 1}), put({"textit", "emph", "textsl"}, {.op = Op::text, .n = 2}), put({"textsf"}, {.op = Op::text, .n = 3, .face = sf});
        put({"texttt", "url"}, {.op = Op::text, .n = 3, .face = tt});
        put({"arccos", "arcsin", "arctan", "arctg", "arcctg", "arg", "ch", "cos", "cosec", "cosh", "cot", "cotg", "coth", "csc", "ctg", "cth", "deg", "dim", "exp", "hom", "ker",
             "lg", "ln", "log", "sec", "sin", "sinh", "sh", "tan", "tanh", "tg", "th", "arcsec", "arccsc", "arccot", "sgn"}, {Op::fn, 0});
        put({"det", "gcd", "inf", "lim", "max", "min", "Pr", "sup"}, {Op::fn, 1}), put({"operatorname", "operatornamewithlimits"}, {Op::operatorname});
        put({"limits"}, {Op::limits, 2}), put({"nolimits"}, {Op::limits, 0}), put({"begin"}, {Op::begin}), put({"tag"}, {Op::tag});
        put({"color"}, {Op::color}), put({"textcolor"}, {Op::textcolor}), put({"colorbox"}, {Op::colorbox}), put({"fcolorbox"}, {Op::fcolorbox});
        put({"boxed", "bbox"}, {Op::framed, kBox}), put({"fbox", "framebox"}, {Op::framed, kBox, 1}), put({"cancel"}, {Op::framed, kCancel}), put({"bcancel"}, {Op::framed, kBackCancel});
        put({"xcancel"}, {Op::framed, kCancel | kBackCancel}), put({"sout"}, {Op::framed, kStrike, 1});
        put({"phantom"}, {Op::phantom, 1}), put({"hphantom"}, {Op::phantom, 1 | 4 | 8}), put({"vphantom"}, {Op::phantom, 1 | 2}), put({"smash"}, {Op::smash});
        put({"mathllap", "llap"}, {Op::lap, -1}), put({"mathclap", "clap"}, {Op::lap, 0}), put({"mathrlap", "rlap"}, {Op::lap, 1}), put({"not"}, {Op::negate});
        const std::pair<std::string_view, Atom> atoms[] = {{"mathop", Atom::op}, {"mathbin", Atom::bin}, {"mathrel", Atom::rel}, {"mathord", Atom::ord}, {"mathopen", Atom::open},
            {"mathclose", Atom::close}, {"mathpunct", Atom::punct}, {"mathinner", Atom::inner}, {"vcenter", Atom::ord}};
        for (const auto& [n, a] : atoms) put({n}, {Op::atom, static_cast<int>(a)});
        put({"mathchoice"}, {Op::choice}), put({"displaystyle"}, {Op::style, 0}), put({"textstyle"}, {Op::style, 1}), put({"scriptstyle"}, {Op::style, 2}), put({"scriptscriptstyle"}, {Op::style, 3});
        const std::pair<std::string_view, float> texts_size[] = {{"tiny", .5f}, {"sixptsize", .6f}, {"scriptsize", .7f}, {"footnotesize", .8f}, {"small", .9f}, {"normalsize", 1}, {"large", 1.2f},
            {"Large", 1.44f}, {"LARGE", 1.728f}, {"huge", 2.074f}, {"Huge", 2.488f}};
        for (const auto& [n, x] : texts_size) put({n}, {.op = Op::size, .x = x});
        put({"newcommand", "renewcommand", "providecommand"}, {Op::define}), put({"def", "gdef", "edef", "xdef"}, {Op::def}), put({"let", "futurelet"}, {Op::let});
        put({"DeclareMathOperator"}, {Op::declare}), put({"raisebox"}, {Op::raise}), put({"rule"}, {Op::rule});
        for (const auto& [n, c] : {std::pair<std::string_view, char32_t>{"$", U'$'}, {"%", U'%'}, {"#", U'#'}, {"&", U'&'}, {"_", U'_'}}) put({n}, {Op::sign, static_cast<int>(Atom::ord), c});
        put({"{"}, {Op::sign, static_cast<int>(Atom::open), U'{'}), put({"}"}, {Op::sign, static_cast<int>(Atom::close), U'}'}), put({"|"}, {Op::sign, static_cast<int>(Atom::ord), 0x2016});
        put({"varnothing"}, {Op::small, static_cast<int>(Atom::ord), 0x2205}), put({"smallsetminus"}, {Op::small, static_cast<int>(Atom::bin), 0x2216});
        put({"dots"}, {Op::dots, 0}), put({"cdots", "dotsb", "dotsm", "dotsi"}, {Op::sign, static_cast<int>(Atom::inner), 0x22EF});
        put({"ldots", "dotsc", "dotso", "dotsx", "mathellipsis"}, {Op::sign, static_cast<int>(Atom::inner), 0x2026});
        put({"("}, {Op::math}), put({"href"}, {Op::href}), put({"prescript"}, {Op::prescript}), put({"ensuremath"}, {Op::mathsign});
        return m;
    }();
    const auto it = all.find(name);
    return it == all.end() ? nullptr : &it->second;
}

[[nodiscard]] bool integral(char32_t c) noexcept { return (c >= 0x222B && c <= 0x2233) || (c >= 0x2A0B && c <= 0x2A1C); }

void utf8(std::string& out, char32_t c) {
    const auto put = [&](char32_t b) { out += static_cast<char>(static_cast<unsigned char>(b)); };
    if (c < 0x80) put(c);
    else if (c < 0x800) put(0xC0 | c >> 6), put(0x80 | (c & 63));
    else if (c < 0x10000) put(0xE0 | c >> 12), put(0x80 | (c >> 6 & 63)), put(0x80 | (c & 63));
    else put(0xF0 | c >> 18), put(0x80 | (c >> 12 & 63)), put(0x80 | (c >> 6 & 63)), put(0x80 | (c & 63));
}

class Parser {
public:
    Parser(std::string_view tex, float px) : s_(tex.substr(0, kMaxSource)), px_(std::max(px, 1.0f)) {
        if (tex.size() > kMaxSource) say("the formula is too long");
    }

    [[nodiscard]] Parsed all() {
        Parsed p;
        Table t;
        rows(t, {}, true);
        if (t.rows.size() == 1 && t.rows[0].cells.size() == 1 && !t.rows[0].lines) p.root.kids = std::move(t.rows[0].cells[0].kids);
        else {
            t.level = -1, t.jot = 300;
            columns(t, "rl");
            Node n = make(Kind::table);
            n.table = std::make_unique<Table>(std::move(t));
            p.root.kids.push_back(std::move(n));
        }
        p.tag = std::move(tag_);
        p.error = std::move(error_);
        return p;
    }

private:
    std::string_view s_;
    float px_;
    std::size_t at_ = 0;
    std::vector<Tok> pending_;        // to be read before the text, the last one first
    std::map<std::string, Macro, std::less<>> macros_;
    int  expanded_ = 0, depth_ = 0;
    bool dead_ = false;               // too much of something: nothing more is read
    Face face_;
    bool text_ = false;
    int  colour_ = -1;
    std::vector<Node> tag_;
    std::vector<std::string> said_;
    std::string error_;

    struct Saved {   // a group's end undoes what it changed
        Parser& p;
        Face face = p.face_;
        bool text = p.text_;
        int colour = p.colour_;
        explicit Saved(Parser& of) : p(of) { ++p.depth_; }
        Saved(const Saved&) = delete;
        Saved& operator=(const Saved&) = delete;
        ~Saved() { p.face_ = face, p.text_ = text, p.colour_ = colour, --p.depth_; }
    };

    void say(std::string what) {
        if (said_.size() >= 4 || std::ranges::find(said_, what) != said_.end()) return;
        if (!error_.empty()) error_ += "; ";
        error_ += what;
        said_.push_back(std::move(what));
    }
    void die(std::string what) { say(std::move(what)), dead_ = true, pending_.clear(); }

    // ── the text's signs and commands ───────────────────────────────────────

    [[nodiscard]] static char32_t code_at(std::string_view s, std::size_t& i) noexcept {
        const auto b = static_cast<unsigned char>(s[i++]);
        if (b < 0x80) return b;
        const int more = b >= 0xF0 && b < 0xF8 ? 3 : b >= 0xE0 && b < 0xF0 ? 2 : b >= 0xC0 && b < 0xE0 ? 1 : 0;
        if (!more) return 0xFFFD;
        char32_t c = b & (0x3Fu >> more);
        for (int k = 0; k < more; ++k) {
            if (i >= s.size() || (static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) return 0xFFFD;
            c = c << 6 | (static_cast<unsigned char>(s[i++]) & 0x3Fu);
        }
        return c < 0x80 || c > 0x10FFFF || (c >= 0xD800 && c < 0xE000) ? 0xFFFD : c;
    }
    [[nodiscard]] static bool letter(char c) noexcept { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '@'; }

    [[nodiscard]] static Tok lex(std::string_view s, std::size_t& i) {
        const auto blank = [&] { while (i < s.size() && static_cast<unsigned char>(s[i]) <= ' ') ++i; };
        while (i < s.size() && s[i] == '%') {
            while (i < s.size() && s[i] != '\n') ++i;
            blank();
        }
        if (i >= s.size()) return {};
        if (static_cast<unsigned char>(s[i]) <= ' ') { blank(); return {U' ', {}}; }
        if (s[i] != '\\') {
            const char32_t c = code_at(s, i);
            return {c == 0xA0 || (c >= 0x2000 && c <= 0x200A) || c == 0x3000 || c == 0x7F ? U' ' : c, {}};
        }
        if (++i >= s.size()) return {1, "\\ "};
        const std::size_t from = i;
        if (letter(s[i])) {
            while (i < s.size() && letter(s[i])) ++i;
            Tok t{1, std::string(s.substr(from, i - from))};
            blank();
            return t;
        }
        if (static_cast<unsigned char>(s[i]) <= ' ') { blank(); return {1, " "}; }
        (void)code_at(s, i);
        return {1, std::string(s.substr(from, i - from))};
    }

    [[nodiscard]] Tok raw() {
        if (dead_) return {};
        if (pending_.empty()) return lex(s_, at_);
        Tok t = std::move(pending_.back());
        pending_.pop_back();
        return t;
    }
    void put(Tok t) { if (!dead_ && t.c) pending_.push_back(std::move(t)); }

    /// What a macro is given: a group without its braces, or one sign.
    [[nodiscard]] std::vector<Tok> given(bool bracket = false) {
        std::vector<Tok> out;
        Tok t = raw();
        while (t.c == ' ') t = raw();
        if (!bracket && t.c != '{') { if (t.c) out.push_back(std::move(t)); return out; }
        for (int deep = 0;;) {
            t = raw();
            if (!t.c || (!deep && t.c == (bracket ? U']' : U'}'))) return out;
            if (t.c == '{') ++deep;
            if (t.c == '}') --deep;
            out.push_back(std::move(t));
        }
    }

    void expand(const Macro& m) {
        std::vector<std::vector<Tok>> args;
        for (int i = 0; i < m.args; ++i) {
            if (i == 0 && m.first) {
                if (next_raw('[')) put({U'[', {}}), args.push_back(given(true));
                else args.push_back(*m.first);
            } else args.push_back(given());
        }
        std::vector<Tok> out;
        for (std::size_t i = 0; i < m.body.size(); ++i) {
            const Tok& t = m.body[i];
            if (t.c == '#' && i + 1 < m.body.size() && m.body[i + 1].c >= '1' && m.body[i + 1].c <= '9') {
                const std::size_t k = m.body[++i].c - U'1';
                if (k < args.size()) out.insert(out.end(), args[k].begin(), args[k].end());
            } else out.push_back(t);
            if (out.size() > kMaxExpanded) break;
        }
        expanded_ += static_cast<int>(out.size()) + 1;
        if (expanded_ > kMaxExpanded) return die("a macro never ends");
        pending_.insert(pending_.end(), std::make_move_iterator(out.rbegin()), std::make_move_iterator(out.rend()));
    }

    /// The next sign or command, macros opened up.
    [[nodiscard]] Tok take() {
        for (;;) {
            Tok t = raw();
            if (t.c != 1) return t;
            if (const auto it = macros_.find(t.name); it != macros_.end()) {
                const Macro m = it->second;
                expand(m);
            } else if (const Short* s = shorthand(t.name)) {
                Macro m{.args = s->args};
                for (std::size_t i = 0; i < s->body.size();) m.body.push_back(lex(s->body, i));
                expand(m);
            } else return t;
        }
    }
    [[nodiscard]] Tok solid() {
        Tok t = take();
        while (t.c == ' ') t = take();
        return t;
    }
    [[nodiscard]] bool next(char32_t c) {
        Tok t = solid();
        if (t.c == c) return true;
        put(std::move(t));
        return false;
    }
    [[nodiscard]] bool next_raw(char32_t c) {
        Tok t = raw();
        if (t.c == c) return true;
        put(std::move(t));
        return false;
    }

    static void spell(std::string& out, const Tok& t) {
        if (t.c == 1) out += '\\', out += t.name;
        else if (t.c) utf8(out, t.c);
    }
    [[nodiscard]] std::string words(bool bracket = false) {
        std::string out;
        for (const Tok& t : given(bracket))
            if (out.size() < 400) spell(out, t);
        return out;
    }

    // ── lengths ─────────────────────────────────────────────────────────────

    [[nodiscard]] float unit(std::string_view u) const noexcept {
        if (u == "em") return 1000;
        if (u == "ex") return 473;
        if (u == "mu") return kMu;
        if (u == "pt") return 100;
        if (u == "bp") return 100.375f;
        if (u == "px") return 1000 / px_;
        if (u == "cm") return 2845.3f;
        if (u == "mm") return 284.53f;
        if (u == "in") return 7227;
        if (u == "pc") return 1200;
        return 0;
    }
    /// "-1.5 em"; {} when it isn't one.
    [[nodiscard]] std::optional<float> length(std::string_view s) const {
        float v = 0, sign = 1, small = 0;
        bool any = false;
        std::size_t i = 0;
        for (; i < s.size(); ++i) {
            const char c = s[i];
            if (c == '-') sign = -sign;
            else if (c == '.' && small == 0) small = 1;
            else if (c >= '0' && c <= '9') {
                any = true;
                if (small > 0) v += static_cast<float>(c - '0') * (small /= 10);
                else v = std::min(v * 10 + static_cast<float>(c - '0'), 1e6f);
            } else if (c != ' ' && c != '+') break;
        }
        const float u = unit(s.substr(i, 2));
        if (!any || (u == 0 && v != 0)) return std::nullopt;
        return std::clamp(sign * v * u, -kMaxLength, kMaxLength);
    }
    /// A length in braces, or bare after its command (\kern3mu).
    [[nodiscard]] float dimension() {
        Tok t = solid();
        std::string s;
        if (t.c == '{') put(std::move(t)), s = words();
        else {
            for (; s.size() < 40 && ((t.c >= '0' && t.c <= '9') || t.c == '.' || t.c == '-' || t.c == '+' || t.c == ' '); t = take()) spell(s, t);
            for (int k = 0; k < 2 && t.c >= 'a' && t.c <= 'z'; ++k) {
                spell(s, t);
                t = take();
            }
            if (t.c != ' ') put(std::move(t));   // the space after it ends it
        }
        const auto v = length(s);
        if (!v) say(s.empty() ? "a length is missing" : "not a length: " + s.substr(0, 40));
        return v.value_or(0);
    }

    // ── nodes ───────────────────────────────────────────────────────────────

    [[nodiscard]] Node make(Kind k, Atom a = Atom::ord) const {
        Node n;
        n.kind = k, n.atom = a, n.colour = colour_;
        return n;
    }
    [[nodiscard]] Node list(std::vector<Node> kids, Atom a = Atom::ord) const {
        Node n = make(text_ ? Kind::text : Kind::list, a);
        n.kids = std::move(kids);
        return n;
    }
    [[nodiscard]] Node space(float x) const {
        Node n = make(Kind::space, Atom::none);
        n.x = x;
        return n;
    }

    [[nodiscard]] Node sign(char32_t code, Atom atom) {
        if (!text_) code = code == '-' ? 0x2212 : code == '*' ? 0x2217 : code == 0xB7 ? 0x22C5 : code;
        const Face face = text_ && !face_.given ? Face{.given = true, .bold = face_.bold, .italic = face_.italic} : face_;
        const char32_t drawn = styled(code, face);
        Node n = make(Kind::symbol, atom);
        n.code = code;
        n.glyph = glyph_of(drawn);
        if (n.glyph < 0) n.glyph = glyph_of(code);
        else if (face.family == Family::script) n.glyph = roundhand(n.glyph);
        n.bold = face.bold && drawn == code;
        if (!text_ && face_.given) n.bold = false;   // \mathbf is of letters
        if (atom == Atom::op && !text_) {
            n.big = code != 0x222B || !smallint_;
            n.limits = integral(code) ? Limits::beside : Limits::display;
        }
        if (n.glyph >= 0) return n;
        if (const Pair p = composed(code); p.letter && depth_ < kMaxDepth) {
            const Saved deeper(*this);
            n.kind = Kind::accent, n.code = p.accent;
            n.kids.push_back(sign(p.letter, Atom::ord));
            return n;
        }
        n.kind = Kind::missing;
        std::string s = "no glyph for ";
        utf8(s, code);
        say(std::move(s));
        return n;
    }
    bool smallint_ = false;

    /// The command as it is written.
    [[nodiscard]] Node source(const Tok& t) {
        const Saved all(*this);
        colour_ = kRed, text_ = true, face_ = {.given = true};
        std::string s;
        spell(s, t);
        std::vector<Node> kids;
        for (std::size_t i = 0; i < s.size() && kids.size() < 60;) kids.push_back(sign(code_at(s, i), Atom::ord));
        say("unknown command " + s.substr(0, 60));
        return list(std::move(kids));
    }

    [[nodiscard]] static bool stops(const Tok& t) noexcept {
        return !t.c || t.c == '}' || t.c == '&' || t.c == '$' ||
               (t.c == 1 && (t.name == "\\" || t.name == "cr" || t.name == "newline" || t.name == "right" || t.name == "middle" || t.name == "end" || t.name == ")" || t.name == "]"));
    }

    /// Everything to the end of the group, cell or fence: what ends it is left to be read.
    [[nodiscard]] std::vector<Node> row(bool bracket = false) {
        std::vector<Node> out;
        const Saved all(*this);
        if (depth_ > kMaxDepth) { die("too deeply nested"); return out; }
        for (;;) {
            Tok t = take();
            if (t.c == ' ' && !text_) continue;
            if (t.c == '$' && text_) { out.push_back(inner_math('$')); continue; }
            if (stops(t) || (bracket && t.c == ']')) { put(std::move(t)); return out; }
            if (!text_ && (t.c == '^' || t.c == '_' || t.c == '\'' || t.c == 0x2032)) { script(out, t); continue; }
            const Command* c = t.c == 1 ? command(t.name) : nullptr;
            if (c && c->op == Op::infix) {
                Node f = make(Kind::fraction);
                f.code = c->code, f.code2 = c->code2, f.n = -1;
                f.x = c->n == 1 ? -1 : c->n == 2 ? dimension() : 0;
                f.kids.push_back(list(std::move(out)));
                f.kids.push_back(list(row(bracket)));
                out.clear();
                out.push_back(std::move(f));
                return out;
            }
            item(out, t);
        }
    }

    [[nodiscard]] Node inner_math(char32_t end) {
        const Saved all(*this);
        text_ = false, face_ = {};
        Node n = list(row());
        Tok t = take();
        if (t.c != end && !(end == '(' && t.is(")"))) { put(std::move(t)); say("a $ is not closed"); }
        return n;
    }

    /// A group whose { has been read.
    [[nodiscard]] Node group() {
        std::vector<Node> kids = row();
        for (;;) {
            Tok t = take();
            if (t.c == '}') break;
            if (!t.c || t.is("end") || t.is("right") || t.is("middle")) { put(std::move(t)); say("a { is not closed"); break; }
            if (!t.is("\\") && !t.is("newline")) { std::string s = "misplaced "; spell(s, t); say(std::move(s)); }
            for (Node& n : row()) kids.push_back(std::move(n));
        }
        return list(std::move(kids));
    }

    /// What a command is given: a group, or the one thing that follows.
    [[nodiscard]] Node arg() {
        Tok t = solid();
        if (t.c == '{') return group();
        std::vector<Node> one;
        if (stops(t)) { put(std::move(t)); say("something is missing after a command"); return list({}); }
        const Saved deeper(*this);
        if (depth_ > kMaxDepth) die("too deeply nested");
        else if (t.c == '^' || t.c == '_' || t.c == '\'') script(one, t);
        else item(one, t);
        return list(std::move(one));
    }
    [[nodiscard]] Node words_arg() {
        const Saved all(*this);
        text_ = true;
        return arg();
    }
    [[nodiscard]] Node optional() {   // the [ has been read
        Node n = list(row(true));
        if (!next(']')) say("a [ is not closed");
        return n;
    }

    /// `n` in a row: what holds one thing only is that thing, with its own class.
    static void add(std::vector<Node>& out, Node n) {
        if ((n.kind == Kind::list || n.kind == Kind::text) && n.kids.size() == 1 && n.kids[0].kind != Kind::style && n.kids[0].kind != Kind::size) {
            Node kid = std::move(n.kids[0]);
            out.push_back(std::move(kid));
        } else out.push_back(std::move(n));
    }

    void script(std::vector<Node>& out, const Tok& t) {
        const bool below = t.c == '_';
        Node what;
        if (t.c == '\'' || t.c == 0x2032) {
            int n = 1;
            for (Tok u = solid();; u = solid()) {
                if (u.c != '\'' && u.c != 0x2032) { put(std::move(u)); break; }
                ++n;
            }
            what = list({});
            for (; n > 0; n -= 4) what.kids.push_back(sign(n >= 4 ? 0x2057 : n == 3 ? 0x2034 : n == 2 ? 0x2033 : 0x2032, Atom::ord));
            if (next('^')) what.kids.push_back(arg());
        } else what = arg();
        const bool fits = !out.empty() && out.back().kind != Kind::space && out.back().kind != Kind::style && out.back().kind != Kind::size;
        if (!fits) out.push_back(list({}));
        Node* s = &out.back();
        if (s->kind == Kind::scripts && (below ? s->has_sub : s->has_sup)) {
            say(below ? "two subscripts" : "two superscripts");
            out.push_back(list({}));
            s = &out.back();
        }
        if (s->kind != Kind::scripts) {
            Node n = make(Kind::scripts, s->atom);
            n.kids.reserve(3);
            n.kids.push_back(std::move(*s));
            n.kids.emplace_back(), n.kids.emplace_back();
            *s = std::move(n);
        }
        s->kids[below ? 1 : 2] = std::move(what);
        (below ? s->has_sub : s->has_sup) = true;
    }

    // ── delimiters ──────────────────────────────────────────────────────────

    [[nodiscard]] char32_t delimiter() {
        Tok t = solid();
        char32_t c = 0;
        if (t.c == 1) {
            if (t.name == "{" || t.name == "}") c = static_cast<unsigned char>(t.name[0]);
            else if (t.name == "|") c = 0x2016;
            else if (t.name == "lt") c = 0x27E8;
            else if (t.name == "gt") c = 0x27E9;
            else if (const Symbol* s = symbol(t.name)) c = s->code == 0x2225 ? 0x2016 : s->code;
        } else c = t.c == '<' ? 0x27E8 : t.c == '>' ? 0x27E9 : t.c;
        if (t.c == '.') return 0;
        static constexpr std::u32string_view kThem = U"()[]{}|/\\\u2016\u2223\u2225\u2191\u2193\u2195\u21D1\u21D3\u21D5\u2308\u2309\u230A\u230B\u231C\u231D\u231E\u231F"
                                                     U"\u23B0\u23B1\u27E6\u27E7\u27E8\u27E9\u27EA\u27EB\u27EE\u27EF\u2983\u2984";
        const bool good = c && kThem.contains(c);
        if (good) return c;
        std::string s = "not a delimiter: ";
        spell(s, t);
        say(t.c ? std::move(s) : "a delimiter is missing");
        put(std::move(t));
        return 0;
    }

    [[nodiscard]] Node fenced() {
        const Saved all(*this);
        Node n = make(Kind::fenced, Atom::inner);
        n.code = delimiter();
        text_ = false;
        for (;;) {
            n.kids.push_back(list(row()));
            Tok t = take();
            if (t.is("right")) { n.code2 = delimiter(); return n; }
            if (t.is("middle")) {
                Node f = make(Kind::fence);
                f.code = delimiter();
                n.kids.push_back(std::move(f));
            } else if (!t.c || t.is("end") || t.c == '}' || t.c == '&' || t.is("\\") || t.is("cr")) {
                put(std::move(t)), say("\\left without \\right");
                return n;
            }
        }
    }

    // ── tables ──────────────────────────────────────────────────────────────

    static void columns(Table& t, std::string_view pattern, float between = 1000, float pairs = 2000) {
        std::size_t n = 1;
        for (const Row& r : t.rows) n = std::max(n, r.cells.size());
        const bool aligned = pattern == "rl";
        while (t.columns.size() < n) {
            const std::size_t i = t.columns.size();
            t.columns.push_back({.align = pattern[i % pattern.size()], .before = i == 0 ? 0 : !aligned ? between : i % 2 ? 0 : pairs});
        }
        t.columns.push_back({});   // what is after the last
    }

    /// {l|cc@{}r} ...: false when there is too much of it.
    bool spec(std::vector<Column>& out, std::string_view s, int deep = 0) {
        Column c;
        bool no_gap = false;
        const auto braced = [&](std::size_t& i) {
            std::string_view in;
            if (i + 1 < s.size() && s[i + 1] == '{') {
                int d = 0;
                const std::size_t from = i + 2;
                for (++i; i < s.size(); ++i)
                    if (s[i] == '{') ++d;
                    else if (s[i] == '}' && --d == 0) break;
                in = s.substr(std::min(from, s.size()), i > from ? i - from : 0);
            }
            return in;
        };
        for (std::size_t i = 0; i < s.size() && out.size() < 200; ++i) {
            switch (s[i]) {
                case 'l': case 'c': case 'r': case 'p': case 'm': case 'b': case 'X':
                    c.align = s[i] == 'c' || s[i] == 'r' ? s[i] : 'l';
                    if (s[i] == 'p' || s[i] == 'm' || s[i] == 'b') (void)braced(i);
                    c.before = no_gap ? 0 : out.empty() ? 500 : 1000;
                    out.push_back(c), c = {}, no_gap = false;
                    break;
                case '|': ++c.lines; break;
                case ':': ++c.lines, c.dashed = true; break;
                case '@': (void)braced(i), no_gap = true; break;
                case '!': case '>': case '<': (void)braced(i); break;
                case '*': {
                    int n = 0;
                    for (const char d : braced(i)) n = d >= '0' && d <= '9' ? std::min(n * 10 + d - '0', 100) : n;
                    const auto what = braced(i);
                    for (; n > 0 && deep < 3 && out.size() < 200; --n) (void)spec(out, what, deep + 1), out.pop_back();
                    break;
                }
                default: break;
            }
        }
        c.before = no_gap ? 0 : 500;
        out.push_back(c);
        return true;
    }

    void lines(Row& r) {
        for (;;) {
            Tok t = solid();
            if (t.is("hline")) ++r.lines;
            else if (t.is("hdashline")) ++r.lines, r.dashed = true;
            else { put(std::move(t)); return; }
        }
    }

    /// The rows to the \end{name}, or (name empty) to the end of the text.
    void rows(Table& t, std::string_view name, bool numbered) {
        const bool top = name.empty();
        std::vector<Node> cell;
        const auto close = [&] { t.rows.back().cells.push_back(list(std::move(cell))), cell.clear(); };
        const auto finish = [&] { close(); if (numbered && !top) t.rows.back().tag = std::move(tag_), tag_.clear(); };
        t.rows.emplace_back();
        lines(t.rows.back());
        for (;;) {
            for (Node& n : row()) cell.push_back(std::move(n));
            Tok k = take();
            if (!k.c) { if (!top) say("\\begin{" + std::string(name) + "} without \\end"); break; }
            if (k.c == '&') { close(); continue; }
            if (k.is("\\") || k.is("cr") || k.is("newline")) {
                finish();
                if (next_raw('*')) {}
                if (next_raw('[')) {
                    put({U'[', {}}), (void)raw();
                    const std::string s = words_to_bracket();
                    if (const auto v = length(s)) t.rows.back().gap = *v;
                    else say("not a length: " + s.substr(0, 40));
                }
                t.rows.emplace_back();
                lines(t.rows.back());
                continue;
            }
            if (k.is("end")) {
                const std::string n = words();
                if (!top) { if (n != name) say("\\begin{" + std::string(name) + "} ended by \\end{" + n.substr(0, 40) + "}"); break; }
                say("\\end{" + n.substr(0, 40) + "} without \\begin");
                continue;
            }
            if (top || k.c == '$') {
                if (k.is("right") || k.is("middle")) (void)delimiter();
                if (k.c != '$' && !k.is(")") && !k.is("]")) { std::string s = "misplaced "; spell(s, k); say(std::move(s)); }
                continue;
            }
            put(std::move(k)), say("\\begin{" + std::string(name) + "} without \\end");
            break;
        }
        finish();
        Row& last = t.rows.back();
        if (t.rows.size() > 1 && last.cells.size() == 1 && last.cells[0].kids.empty()) {
            if (last.lines) last.cells.clear();   // the \hline under it all
            else if (last.tag.empty()) t.rows.pop_back();
        }
    }
    [[nodiscard]] std::string words_to_bracket() {
        std::string out;
        for (Tok t = raw(); t.c && t.c != ']'; t = raw())
            if (out.size() < 100) spell(out, t);
        return out;
    }

    [[nodiscard]] Node environment() {
        const std::string whole = words();
        std::string name = whole;
        if (name.ends_with('*')) name.pop_back();
        const Saved all(*this);
        Node n = make(Kind::table, Atom::ord);
        n.table = std::make_unique<Table>();
        if (depth_ > kMaxDepth) { die("too deeply nested"); n.table->rows.emplace_back(), n.table->columns.resize(1); return n; }
        text_ = false, face_ = {};
        Table& t = *n.table;
        const auto body = [&](bool numbered = false) { rows(t, whole, numbered); };
        const auto heads = [&] {   // an = that begins a right-hand cell is as far from it as from a left-hand side
            for (Row& r : t.rows)
                for (std::size_t i = 1; i < r.cells.size(); i += 2) r.cells[i].kids.insert(r.cells[i].kids.begin(), Node{});
        };
        const std::pair<std::string_view, std::pair<char32_t, char32_t>> matrices[] = {{"matrix", {0, 0}}, {"pmatrix", {U'(', U')'}}, {"bmatrix", {U'[', U']'}},
            {"Bmatrix", {U'{', U'}'}}, {"vmatrix", {U'|', U'|'}}, {"Vmatrix", {0x2016, 0x2016}}};
        for (const auto& [m, around] : matrices)
            if (name == m) {
                std::string_view align = "c";
                if (whole.ends_with('*') && next('[')) { const auto a = words_to_bracket(); align = a.contains('r') ? "r" : a.contains('l') ? "l" : "c"; }
                t.left = around.first, t.right = around.second;
                body(), columns(t, align);
                return n;
            }
        if (name == "array" || name == "darray" || name == "tabular" || name == "subarray") {
            if (next('[')) (void)words_to_bracket();
            const std::string s = words();
            if (name == "subarray") t.level = 2, t.stretch = 0.62f, body(), columns(t, s.starts_with('l') ? "l" : "c");
            else {
                t.level = name == "darray" ? 0 : 1;
                spec(t.columns, s);
                body();
                std::size_t need = 0;
                for (const Row& r : t.rows) need = std::max(need, r.cells.size());
                if (need + 1 > t.columns.size()) {
                    const Column end = t.columns.back();
                    if (!s.empty()) say("more cells than columns");
                    t.columns.back() = {.before = 1000};
                    while (t.columns.size() < need) t.columns.push_back({.before = 1000});
                    t.columns.push_back(end);
                }
            }
        } else if (name == "smallmatrix") t.level = 2, t.stretch = 0.72f, body(), columns(t, "c", 500);
        else if (name == "cases" || name == "dcases" || name == "rcases" || name == "drcases") {
            (name.contains('r') ? t.right : t.left) = name.contains('r') ? U'}' : U'{';
            t.level = name[0] == 'd' ? 0 : 1, t.stretch = 1.2f;
            body(), columns(t, "l");
        } else if (name == "gather" || name == "gathered" || name == "equation" || name == "multline" || name == "displaymath" || name == "math") {
            t.level = 0, t.jot = 300, body(name != "gathered"), columns(t, "c");
        } else if (name == "eqnarray") t.level = 0, t.jot = 300, body(true), columns(t, "rcl", 280);
        else {
            const bool at = name == "alignat" || name == "alignedat";
            if (at) (void)words();
            else if (next('[')) (void)words_to_bracket();
            if (!at && name != "align" && name != "aligned" && name != "split" && name != "flalign") say("unknown environment " + whole.substr(0, 40));
            t.level = 0, t.jot = 300, body(name == "align" || name == "alignat" || name == "flalign"), columns(t, "rl", 0, at ? 0.0f : 2000.0f), heads();
        }
        return n;
    }

    // ── commands ────────────────────────────────────────────────────────────

    [[nodiscard]] int colour() {
        std::string model;
        if (next('[')) model = words_to_bracket();
        const std::string name = words();
        const int c = colour_of(name, model);
        if (c < 0) say("not a colour: " + name.substr(0, 40));
        return c;
    }

    void define(Op op) {
        Tok t = raw();
        while (t.c == ' ' || t.c == '*') t = raw();
        if (t.c == '{') { t = raw(); while (t.c == ' ') t = raw(); while (!next_raw('}')) if (!raw().c) break; }
        if (t.c != 1) { put(std::move(t)), say("a macro has no name"); return; }
        const std::string name = t.name;
        Macro m;
        if (op == Op::let) {
            Tok u = raw();
            while (u.c == ' ' || u.c == '=') u = raw();
            if (u.c == 1 && macros_.contains(u.name)) m = macros_.find(u.name)->second;
            else if (u.c) m.body.push_back(std::move(u));
        } else if (op == Op::declare) {
            m.body = given();
            m.body.insert(m.body.begin(), {{1, "operatorname"}, {U'*', {}}, {U'{', {}}});
            m.body.push_back({U'}', {}});
        } else if (op == Op::def) {
            for (t = raw(); t.c && t.c != '{'; t = raw())
                if (t.c >= '1' && t.c <= '9') m.args = static_cast<int>(t.c - '0');
            put(std::move(t));
            m.body = given();
        } else {
            for (bool count = true;; count = false) {
                t = raw();
                while (t.c == ' ') t = raw();
                if (t.c != '[') { put(std::move(t)); break; }
                if (count) {
                    const std::string n = words_to_bracket();
                    m.args = n.size() == 1 && n[0] >= '0' && n[0] <= '9' ? n[0] - '0' : 0;
                } else { put({U'[', {}}), (void)raw(); m.first = given_to_bracket(); }
            }
            m.body = given();
        }
        if (macros_.size() < 500) macros_[name] = std::move(m);
    }
    [[nodiscard]] std::vector<Tok> given_to_bracket() {
        std::vector<Tok> out;
        for (Tok t = raw(); t.c && t.c != ']'; t = raw()) out.push_back(std::move(t));
        return out;
    }

    /// A sign typed as itself.
    void typed(std::vector<Node>& out, char32_t c) {
        if (text_) {
            const auto twice = [&](char32_t one, char32_t two) { return next_raw(c) ? two : one; };
            if (c == ' ' || c == '~') { out.push_back(space(250)); return; }
            if (c == '`') c = twice(0x2018, 0x201C);
            else if (c == '\'') c = twice(0x2019, 0x201D);
            else if (c == '-' && next_raw('-')) c = next_raw('-') ? 0x2014 : 0x2013;
            out.push_back(sign(c, Atom::ord));
            return;
        }
        if (c == '~') { out.push_back(space(250)); return; }
        if (c >= 0x2060 && c <= 0x2064) return;   // drawn as nothing
        if (c == 0x200B || c == 0xFE0E || c == 0xFE0F) return;
        const bool up = c == 0xB2 || c == 0xB3 || c == 0xB9 || c == 0x2070 || (c >= 0x2074 && c <= 0x2079), down = c >= 0x2080 && c <= 0x2089;
        if (up || down) {   // x² is x^2
            put({c == 0xB2 ? U'2' : c == 0xB3 ? U'3' : c == 0xB9 ? U'1' : (c & 15) + U'0', {}});
            script(out, {down ? U'_' : U'^', {}});
            return;
        }
        if (c >= 0x2033 && c <= 0x2034) { put({U'\'', {}}); if (c == 0x2034) put({U'\'', {}}); script(out, {U'\'', {}}); return; }
        if (c == '"') c = 0x201D;
        if (c == '`') c = 0x2018;
        out.push_back(sign(c, atom_of(c)));
    }

    void item(std::vector<Node>& out, const Tok& t) {
        if (t.c == '{') { out.push_back(group()); return; }
        if (t.c != 1) { typed(out, t.c); return; }
        const Command* found = command(t.name);
        if (found && found->op == Op::textaccent && !text_ && t.name.size() == 1 && t.name[0] >= 'a' && t.name[0] <= 'z') found = nullptr;
        if (!found) {
            if (const Symbol* s = symbol(t.name)) {
                smallint_ = t.name == "smallint";
                out.push_back(sign(s->code, text_ ? Atom::ord : s->atom));
                smallint_ = false;
            } else out.push_back(source(t));
            return;
        }
        const Command& c = *found;
        switch (c.op) {
            case Op::space: out.push_back(space(c.x)); return;
            case Op::skip: if (next('*')) {} out.push_back(space(dimension())); return;
            case Op::swallow: (void)words(); return;
            case Op::ignore: case Op::infix: return;
            case Op::frac: {
                Node f = make(Kind::fraction);
                f.code = c.code, f.code2 = c.code2, f.x = c.code ? 0.0f : -1.0f;
                f.n = c.n > 3 ? 0 : c.n, f.flag = c.n == 4;
                char side = 'c';
                if (f.flag && next('[')) { const auto w = words_to_bracket(); side = w.empty() ? 'c' : w[0]; }
                if (c.n == 5) {
                    const auto fence = [&] {
                        const auto ts = given();
                        if (ts.empty()) return char32_t{0};
                        for (auto it = ts.rbegin(); it != ts.rend(); ++it) put(*it);
                        return delimiter();
                    };
                    f.code = fence(), f.code2 = fence();
                    const std::string bar = words(), style = words();
                    f.x = bar.empty() ? -1.0f : length(bar).value_or(-1);
                    f.n = style.size() == 1 && style[0] >= '0' && style[0] <= '3' ? style[0] - '0' : -1;
                }
                f.y = side == 'l' ? -1.0f : side == 'r' ? 1.0f : 0.0f;
                f.kids.push_back(arg()), f.kids.push_back(arg());
                out.push_back(std::move(f));
                return;
            }
            case Op::sqrt: {
                Node n = make(Kind::root), degree;
                if (t.name == "root") {   // \root 3 \of x
                    std::vector<Tok> ts;
                    for (Tok u = raw(); u.c && !u.is("of"); u = raw()) ts.push_back(std::move(u));
                    put({U'}', {}});
                    for (auto it = ts.rbegin(); it != ts.rend(); ++it) put(std::move(*it));
                    degree = group(), n.flag = true;
                } else if (next('[')) degree = optional(), n.flag = !degree.kids.empty();
                n.kids.push_back(arg()), n.kids.push_back(std::move(degree));
                out.push_back(std::move(n));
                return;
            }
            case Op::left: out.push_back(fenced()); return;
            case Op::big: {
                Node n = make(Kind::fence, static_cast<Atom>(c.n));
                n.code = delimiter(), n.x = c.x;
                out.push_back(std::move(n));
                return;
            }
            case Op::accent: case Op::textaccent: {
                Node n = make(Kind::accent);
                n.code = c.code, n.flag = c.n == 1;
                n.kids.push_back(arg());
                out.push_back(std::move(n));
                return;
            }
            case Op::line: case Op::brace: {
                Node n = make(c.op == Op::line ? Kind::line : Kind::brace);
                n.code = c.code, n.flag = c.n & 1;
                if (c.n & 2) n.atom = Atom::inner, n.limits = Limits::always;
                n.kids.push_back(arg());
                out.push_back(std::move(n));
                return;
            }
            case Op::set: {
                Node n = make(Kind::stack), over = arg(), base = arg(), under;
                if (c.n == 3) under = std::move(base), base = arg();
                n.atom = c.n == 2 ? Atom::rel : base.kids.size() == 1 ? base.kids[0].atom : Atom::ord;
                if (n.atom != Atom::rel && n.atom != Atom::bin && n.atom != Atom::op) n.atom = Atom::ord;
                n.has_sup = c.n != 1, n.has_sub = c.n == 1 || c.n == 3;
                if (c.n == 1) std::swap(over, under);
                n.kids.push_back(std::move(base)), n.kids.push_back(std::move(over)), n.kids.push_back(std::move(under));
                out.push_back(std::move(n));
                return;
            }
            case Op::arrow: {
                Node n = make(Kind::arrow, Atom::rel), under;
                n.code = c.code;
                if (next('[')) under = optional();
                n.kids.push_back(arg()), n.kids.push_back(std::move(under));
                out.push_back(std::move(n));
                return;
            }
            case Op::face: case Op::bold: {
                const Saved all(*this);
                if (c.op == Op::face) {
                    const bool bold = !face_.given && face_.bold;   // \boldsymbol{\mathcal{A}}
                    face_ = c.face, face_.bold |= bold;
                } else face_.bold = true;
                Node n = arg();
                add(out, std::move(n));
                return;
            }
            case Op::old_face: face_ = c.face; return;
            case Op::text: {
                const Saved all(*this);
                if (!text_) face_ = {.given = true};
                if (c.n == 3) face_ = {c.face.family, true, face_.bold && c.face.family == face_.family, false};
                if (c.n == 1) face_.bold = true;
                if (c.n == 2) face_.italic = true;
                text_ = true;
                out.push_back(arg());
                return;
            }
            case Op::fn: {
                const Saved all(*this);
                text_ = true, face_ = {.given = true};
                std::vector<Node> kids;
                for (const char l : t.name) kids.push_back(sign(static_cast<unsigned char>(l), Atom::ord));
                Node n = list(std::move(kids), Atom::op);
                n.limits = c.n ? Limits::display : Limits::beside;
                out.push_back(std::move(n));
                return;
            }
            case Op::operatorname: {
                const Saved all(*this);
                const bool star = next('*') || t.name.size() > 12;
                face_ = {.given = true}, text_ = false;
                Node n = arg();
                for (Node& k : n.kids) {
                    if (k.kind != Kind::symbol) continue;
                    k.atom = Atom::ord;
                    if (k.code == 0x2212) k.glyph = glyph_of('-');
                    if (k.code == 0x2217) k.glyph = glyph_of('*');
                }
                n.kind = Kind::list, n.atom = Atom::op, n.limits = star ? Limits::display : Limits::beside;
                out.push_back(std::move(n));
                return;
            }
            case Op::limits:
                if (out.empty()) { say("\\" + t.name + " after nothing"); return; }
                (out.back().kind == Kind::scripts ? out.back().kids[0] : out.back()).limits = c.n ? Limits::always : Limits::beside;
                return;
            case Op::begin: out.push_back(environment()); return;
            case Op::tag: {
                const Saved all(*this);
                const bool star = next('*');
                text_ = true, face_ = {.given = true};
                Node n = arg();
                if (!star) n.kids.insert(n.kids.begin(), sign('(', Atom::ord)), n.kids.push_back(sign(')', Atom::ord));
                n.kind = Kind::text;
                tag_.clear(), tag_.push_back(std::move(n));
                return;
            }
            case Op::color: { const int k = colour(); if (k >= 0) colour_ = k; return; }
            case Op::textcolor: {
                const Saved all(*this);
                if (const int k = colour(); k >= 0) colour_ = k;
                Node n = arg();
                if (text_) out.push_back(std::move(n));
                else for (Node& k : n.kids) out.push_back(std::move(k));
                return;
            }
            case Op::colorbox: case Op::fcolorbox: {
                Node n = make(Kind::framed);
                n.n = c.op == Op::fcolorbox ? kBox | kGround : kGround;
                if (c.op == Op::fcolorbox) n.colour = colour();
                n.colour2 = colour();
                n.kids.push_back(words_arg());
                out.push_back(std::move(n));
                return;
            }
            case Op::framed: {
                Node n = make(Kind::framed);
                n.n = c.n;
                if (c.n == kBox && !c.code) {   // a formula of its own
                    Node d = make(Kind::style, Atom::none), body = arg();
                    body.kids.insert(body.kids.begin(), std::move(d));
                    n.kids.push_back(std::move(body));
                } else n.kids.push_back(c.code ? words_arg() : arg());
                out.push_back(std::move(n));
                return;
            }
            case Op::phantom: case Op::smash: {
                Node n = make(Kind::phantom);
                n.n = c.n;
                if (c.op == Op::smash) {
                    n.n = 4 | 8;
                    if (next('[')) n.n = words_to_bracket() == "b" ? 8 : 4;
                }
                n.kids.push_back(arg());
                if (n.kids[0].kids.size() == 1 && n.kids[0].kids[0].atom != Atom::none) n.atom = n.n & 2 ? Atom::ord : n.kids[0].kids[0].atom;
                out.push_back(std::move(n));
                return;
            }
            case Op::lap: {
                Node n = make(Kind::lap);
                n.n = c.n;
                n.kids.push_back(t.name.starts_with("math") ? arg() : words_arg());
                out.push_back(std::move(n));
                return;
            }
            case Op::negate: {
                Node a = arg();
                if (a.kids.size() == 1 && a.kids[0].kind == Kind::symbol) {
                    const Node& k = a.kids[0];
                    if (const char32_t s = struck(k.code); s && glyph_of(s) >= 0) { out.push_back(sign(s, k.atom)); return; }
                }
                Node n = make(Kind::negated, a.kids.size() == 1 ? a.kids[0].atom : Atom::rel);
                n.kids.push_back(std::move(a));
                out.push_back(std::move(n));
                return;
            }
            case Op::atom: {
                Node a = arg();
                Node n = make(Kind::list, static_cast<Atom>(c.n));
                if (n.atom == Atom::op) n.limits = Limits::display;
                n.kids.push_back(std::move(a));
                out.push_back(std::move(n));
                return;
            }
            case Op::choice: {
                Node n = make(Kind::choice);
                for (int i = 0; i < 4; ++i) n.kids.push_back(arg());
                out.push_back(std::move(n));
                return;
            }
            case Op::style: case Op::size: {
                Node n = make(c.op == Op::style ? Kind::style : Kind::size, Atom::none);
                n.n = c.n, n.x = c.x;
                out.push_back(std::move(n));
                return;
            }
            case Op::define: case Op::def: case Op::let: case Op::declare: define(c.op); return;
            case Op::raise: {
                Node n = make(Kind::raised);
                n.x = dimension();
                n.kids.push_back(words_arg());
                out.push_back(std::move(n));
                return;
            }
            case Op::rule: {
                Node n = make(Kind::rule);
                if (next('[')) n.z = length(words_to_bracket()).value_or(0);
                n.x = std::max(dimension(), 0.0f), n.y = std::max(dimension(), 0.0f);
                out.push_back(std::move(n));
                return;
            }
            case Op::sign: out.push_back(sign(c.code, text_ ? Atom::ord : static_cast<Atom>(c.n))); return;
            case Op::small: {
                Node n = sign(c.code, static_cast<Atom>(c.n));
                if (n.glyph >= 0) n.glyph = small_form(n.glyph);
                out.push_back(std::move(n));
                return;
            }
            case Op::dots: {   // low before a comma, in the middle between two signs
                Tok u = solid();
                const Command* k = u.c == 1 ? command(u.name) : nullptr;
                const Symbol* s = u.c == 1 ? symbol(u.name) : nullptr;
                const Atom a = u.c == 1 ? (s ? s->atom : k && k->op == Op::negate ? Atom::rel : Atom::none) : u.c ? atom_of(u.c) : Atom::none;
                put(std::move(u));
                out.push_back(sign(!text_ && (a == Atom::bin || a == Atom::rel || a == Atom::op) ? 0x22EF : 0x2026, text_ ? Atom::ord : Atom::inner));
                return;
            }
            case Op::math: if (text_) out.push_back(inner_math('(')); return;
            case Op::mathsign: {
                const Saved all(*this);
                text_ = false, face_ = {};
                out.push_back(arg());
                return;
            }
            case Op::href: (void)words(); add(out, arg()); return;
            case Op::prescript: {
                Node n = make(Kind::scripts), above = arg(), below = arg();
                n.has_sub = n.has_sup = true;
                n.kids.push_back(list({})), n.kids.push_back(std::move(below)), n.kids.push_back(std::move(above));
                out.push_back(std::move(n)), out.push_back(arg());
                return;
            }
        }
    }
};

} // namespace

Parsed parse(std::string_view tex, float px) { return Parser(tex, px).all(); }

} // namespace eemacs::core::math
