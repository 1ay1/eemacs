#include "math_detail.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <unordered_map>

namespace eemacs::core::math {

namespace {

// ── signs ───────────────────────────────────────────────────────────────────

struct Names { Atom atom; std::string_view all; };   // name code name code ...
/// KaTeX's list, and what LaTeX's text has of its own.
constexpr Names kNames[] = {
    {Atom::ord,
     "aleph 2135 forall 2200 hbar 210F exists 2203 nabla 2207 flat 266D ell 2113 natural 266E clubsuit 2663 wp 2118 sharp 266F diamondsuit 2662 Re 211C "
     "heartsuit 2661 Im 2111 spadesuit 2660 dag 2020 ddag 2021 hslash 210F triangledown 25BD lozenge 25CA circledS 24C8 circledR AE measuredangle 2221 "
     "nexists 2204 mho 2127 Finv 2132 Game 2141 backprime 2035 blacktriangle 25B2 blacktriangledown 25BC blacksquare 25A0 blacklozenge 29EB bigstar 2605 "
     "sphericalangle 2222 complement 2201 eth F0 diagup 2571 diagdown 2572 square 25A1 Box 25A1 Diamond 25CA yen A5 checkmark 2713 beth 2136 daleth 2138 "
     "gimel 2137 digamma 3DD varkappa 3F0 angle 2220 infty 221E prime 2032 triangle 25B3 Gamma 393 Delta 394 Theta 398 Lambda 39B Xi 39E Pi 3A0 Sigma 3A3 "
     "Upsilon 3A5 Phi 3A6 Psi 3A8 Omega 3A9 neg AC lnot AC top 22A4 bot 22A5 alpha 3B1 beta 3B2 gamma 3B3 delta 3B4 epsilon 3F5 zeta 3B6 eta 3B7 theta 3B8 "
     "iota 3B9 kappa 3BA lambda 3BB mu 3BC nu 3BD xi 3BE omicron 3BF pi 3C0 rho 3C1 sigma 3C3 tau 3C4 upsilon 3C5 phi 3D5 chi 3C7 psi 3C8 omega 3C9 "
     "varepsilon 3B5 vartheta 3D1 varpi 3D6 varrho 3F1 varsigma 3C2 varphi 3C6 surd 221A backslash 5C varvdots 22EE degree B0 pounds A3 mathsterling A3 "
     "maltese 2720 vert 7C Vert 2016 emptyset 2205 partial 2202 vdots 22EE And 26 imath 131 jmath 237 S A7 P B6 ss DF ae E6 AE C6 oe 153 OE 152 aa E5 AA C5 "
     "o F8 O D8 l 142 L 141 i 131 j 237 copyright A9 textregistered AE trademark 2122 texttrademark 2122 euro 20AC Bbbk 1D55C lightning 21AF textdegree B0 "
     "textbackslash 5C textasciitilde 7E textasciicircum 5E textbar 7C textless 3C textgreater 3E textdollar 24 textunderscore 5F textellipsis 2026 "
     "textendash 2013 textemdash 2014 textquoteleft 2018 textquoteright 2019 textquotedblleft 201C textquotedblright 201D textbraceleft 7B textbraceright 7D "
     "textdagger 2020 textdaggerdbl 2021 textbullet 2022 textsterling A3 Alpha 391 Beta 392 Epsilon 395 Zeta 396 Eta 397 Iota 399 Kappa 39A Mu 39C Nu 39D "
     "Omicron 39F Rho 3A1 Tau 3A4 Chi 3A7 rightangle 221F"},
    {Atom::rel,
     "equiv 2261 prec 227A succ 227B sim 223C preceq 2AAF succeq 2AB0 simeq 2243 mid 2223 ll 226A gg 226B asymp 224D parallel 2225 bowtie 22C8 smile 2323 "
     "sqsubseteq 2291 sqsupseteq 2292 doteq 2250 frown 2322 ni 220B propto 221D vdash 22A2 dashv 22A3 owns 220B longleftarrow 27F5 Leftarrow 21D0 "
     "Longleftarrow 27F8 longrightarrow 27F6 Rightarrow 21D2 Longrightarrow 27F9 leftrightarrow 2194 longleftrightarrow 27F7 Leftrightarrow 21D4 "
     "Longleftrightarrow 27FA mapsto 21A6 longmapsto 27FC nearrow 2197 hookleftarrow 21A9 hookrightarrow 21AA searrow 2198 leftharpoonup 21BC "
     "rightharpoonup 21C0 swarrow 2199 leftharpoondown 21BD rightharpoondown 21C1 nwarrow 2196 rightleftharpoons 21CC nless 226E lneq 2A87 lneqq 2268 "
     "lnsim 22E6 lnapprox 2A89 nprec 2280 npreceq 22E0 precnsim 22E8 precnapprox 2AB9 nsim 2241 nmid 2224 nvdash 22AC nvDash 22AD ntriangleleft 22EA "
     "ntrianglelefteq 22EC subsetneq 228A subsetneqq 2ACB ngtr 226F gneq 2A88 gneqq 2269 gnsim 22E7 gnapprox 2A8A nsucc 2281 nsucceq 22E1 succnsim 22E9 "
     "succnapprox 2ABA ncong 2246 nparallel 2226 nVDash 22AF ntriangleright 22EB ntrianglerighteq 22ED supsetneq 228B supsetneqq 2ACC nVdash 22AE "
     "precneqq 2AB5 succneqq 2AB6 nleftarrow 219A nrightarrow 219B nLeftarrow 21CD nRightarrow 21CF nleftrightarrow 21AE nLeftrightarrow 21CE "
     "vartriangle 25B3 leqq 2266 leqslant 2A7D eqslantless 2A95 lesssim 2272 lessapprox 2A85 approxeq 224A lll 22D8 lessgtr 2276 lesseqgtr 22DA "
     "lesseqqgtr 2A8B doteqdot 2251 risingdotseq 2253 fallingdotseq 2252 backsim 223D backsimeq 22CD subseteqq 2AC5 Subset 22D0 sqsubset 228F "
     "preccurlyeq 227C curlyeqprec 22DE precsim 227E precapprox 2AB7 vartriangleleft 22B2 trianglelefteq 22B4 vDash 22A8 Vvdash 22AA smallsmile 2323 "
     "smallfrown 2322 bumpeq 224F Bumpeq 224E geqq 2267 geqslant 2A7E eqslantgtr 2A96 gtrsim 2273 gtrapprox 2A86 ggg 22D9 gtrless 2277 gtreqless 22DB "
     "gtreqqless 2A8C eqcirc 2256 circeq 2257 triangleq 225C thicksim 223C thickapprox 2248 supseteqq 2AC6 Supset 22D1 sqsupset 2290 succcurlyeq 227D "
     "curlyeqsucc 22DF succsim 227F succapprox 2AB8 vartriangleright 22B3 trianglerighteq 22B5 Vdash 22A9 shortparallel 2225 between 226C pitchfork 22D4 "
     "varpropto 221D blacktriangleleft 25C0 therefore 2234 backepsilon 220D blacktriangleright 25B6 because 2235 llless 22D8 gggtr 22D9 eqsim 2242 Join 22C8 "
     "Doteq 2251 dashrightarrow 21E2 dashleftarrow 21E0 leftleftarrows 21C7 leftrightarrows 21C6 Lleftarrow 21DA twoheadleftarrow 219E leftarrowtail 21A2 "
     "looparrowleft 21AB leftrightharpoons 21CB curvearrowleft 21B6 circlearrowleft 21BA Lsh 21B0 upuparrows 21C8 upharpoonleft 21BF downharpoonleft 21C3 "
     "origof 22B6 imageof 22B7 multimap 22B8 leftrightsquigarrow 21AD rightrightarrows 21C9 rightleftarrows 21C4 twoheadrightarrow 21A0 rightarrowtail 21A3 "
     "looparrowright 21AC curvearrowright 21B7 circlearrowright 21BB Rsh 21B1 downdownarrows 21CA upharpoonright 21BE downharpoonright 21C2 "
     "rightsquigarrow 21DD leadsto 21DD Rrightarrow 21DB restriction 21BE approx 2248 cong 2245 ge 2265 geq 2265 gets 2190 gt 3E in 2208 subset 2282 "
     "supset 2283 subseteq 2286 supseteq 2287 nsubseteq 2288 nsupseteq 2289 models 22A8 leftarrow 2190 le 2264 leq 2264 lt 3C rightarrow 2192 to 2192 "
     "ngeq 2271 nleq 2270 uparrow 2191 Uparrow 21D1 downarrow 2193 Downarrow 21D3 updownarrow 2195 Updownarrow 21D5 perp 22A5 mapsfrom 21A4 "
     "longmapsfrom 27FB updownarrows 21C5 coloneqq 2254 eqqcolon 2255 dblcolon 2237 Coloneqq 2A74 ne 2260 neq 2260 notin 2209 notni 220C ngeqslant 2271 "
     "nleqslant 2270 ngeqq 2271 nleqq 2270 nshortmid 2224 nshortparallel 2226 nsubseteqq 2288 nsupseteqq 2289 varsubsetneq 228A varsubsetneqq 2ACB "
     "varsupsetneq 228B varsupsetneqq 2ACC lvertneqq 2268 gvertneqq 2269 shortmid 2223 vcentcolon 2236 ratio 2236 nsubset 2284 nsupset 2285 nequiv 2262 "
     "napprox 2249 nsimeq 2244 Lleftrightarrow 21D4 leftrightharpoondown 2950 leftrightharpoonup 294E measeq 225E questeq 225F stareq 225B arceq 2258 "
     "wedgeq 2259 veeeq 225A eqdef 225D"},
    {Atom::bin,
     "mp 2213 ominus 2296 uplus 228E sqcap 2293 ast 2217 sqcup 2294 bigcirc 25EF ddagger 2021 wr 2240 amalg 2A3F unlhd 22B4 unrhd 22B5 lessdot 22D6 "
     "gtrdot 22D7 lhd 22B2 rhd 22B3 dotplus 2214 Cap 22D2 Cup 22D3 doublebarwedge 2A5E boxminus 229F boxplus 229E divideontimes 22C7 ltimes 22C9 rtimes 22CA "
     "leftthreetimes 22CB rightthreetimes 22CC curlywedge 22CF curlyvee 22CE circleddash 229D circledast 229B centerdot 22C5 intercal 22BA doublecap 22D2 "
     "doublecup 22D3 boxtimes 22A0 cdot 22C5 circ 2218 div F7 pm B1 times D7 cap 2229 cup 222A setminus 2216 land 2227 lor 2228 wedge 2227 vee 2228 "
     "barwedge 22BC veebar 22BB odot 2299 oplus 2295 otimes 2297 oslash 2298 circledcirc 229A boxdot 22A1 bigtriangleup 25B3 bigtriangledown 25BD "
     "dagger 2020 diamond 22C4 star 22C6 triangleleft 25C3 triangleright 25B9 bullet 2219 minuso 29B5 smallsetminus 2216"},
    {Atom::open,
     "lmoustache 23B0 lgroup 27EE langle 27E8 lbrace 7B lbrack 5B lparen 28 lfloor 230A lceil 2308 lvert 7C lVert 2016 llbracket 27E6 lBrace 2983 "
     "ulcorner 231C llcorner 231E lang 27E8 llangle 27EA lBrack 27E6"},
    {Atom::close,
     "rmoustache 23B1 rgroup 27EF rangle 27E9 rbrace 7D rbrack 5D rparen 29 rfloor 230B rceil 2309 rvert 7C rVert 2016 rrbracket 27E7 rBrace 2984 "
     "urcorner 231D lrcorner 231F rang 27E9 rrangle 27EB rBrack 27E7"},
    {Atom::op,
     "coprod 2210 bigvee 22C1 bigwedge 22C0 biguplus 2A04 bigcap 22C2 bigcup 22C3 int 222B intop 222B iint 222C iiint 222D prod 220F sum 2211 bigotimes 2A02 "
     "bigoplus 2A01 bigodot 2A00 oint 222E oiint 222F oiiint 2230 bigsqcup 2A06 ointctrclockwise 2233 varointclockwise 2232 iiiint 2A0C bigsqcap 2A05 "
     "bigtimes 2A09 smallint 222B"},
    {Atom::punct,
     "ldotp 2E cdotp 22C5"},
    {Atom::inner,
     "ldots 2026 ddots 22F1 iddots 22F0 adots 22F0"},
};

[[nodiscard]] std::uint32_t hex(std::string_view s) noexcept {
    std::uint32_t v = 0;
    for (const char c : s) v = v * 16 + static_cast<std::uint32_t>(c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10);
    return v;
}

/// The next word of `s`, taken off it.
[[nodiscard]] std::string_view word(std::string_view& s) noexcept {
    s.remove_prefix(std::min(s.find_first_not_of(' '), s.size()));
    const auto w = s.substr(0, s.find(' '));
    s.remove_prefix(w.size());
    return w;
}

struct Signs {
    std::unordered_map<std::string_view, Symbol> by_name;
    std::unordered_map<char32_t, Atom> by_code;
    Signs() {
        by_name.reserve(900), by_code.reserve(700);
        for (const auto& n : kNames)
            for (auto rest = n.all; ;) {
                const auto name = word(rest), code = word(rest);
                if (code.empty()) break;
                by_name.emplace(name, Symbol{hex(code), n.atom});
            }
        // a sign typed as itself: two names may give it two classes, and a relation is the likelier
        for (const Atom a : {Atom::rel, Atom::bin, Atom::op, Atom::open, Atom::close, Atom::punct, Atom::inner})
            for (const auto& [name, s] : by_name)
                if (s.atom == a) by_code.emplace(s.code, a);
        for (const char32_t c : {U'+', U'-', U'*', U'\u2212', U'\u00b7', U'\u2217'}) by_code[c] = Atom::bin;
        for (const char32_t c : {U'=', U'<', U'>', U':'}) by_code[c] = Atom::rel;
        for (const char32_t c : {U'(', U'['}) by_code[c] = Atom::open;
        for (const char32_t c : {U')', U']', U'!', U'?'}) by_code[c] = Atom::close;
        for (const char32_t c : {U',', U';'}) by_code[c] = Atom::punct;
        for (const char32_t c : {U'\u2026', U'\u22ef', U'\u22f1', U'\u22f0'}) by_code[c] = Atom::inner;
        for (const char32_t c : {U'|', U'\u2016', U'.', U'\u25b3', U'\u25bd', U'&', U'/', U'\\'}) by_code[c] = Atom::ord;
    }
};
[[nodiscard]] const Signs& signs() {
    static const Signs all;
    return all;
}

// ── what is short for other commands ────────────────────────────────────────

struct Shorts { std::string_view name; Short is; };
constexpr Shorts kShorts[] = {
    {"iff", {0, R"(\;\Longleftrightarrow\;)"}}, {"implies", {0, R"(\;\Longrightarrow\;)"}}, {"impliedby", {0, R"(\;\Longleftarrow\;)"}},
    {"lq", {0, "`"}}, {"rq", {0, "'"}}, {"colon", {0, R"(\mathpunct{:}\mkern2mu)"}},
    {"varGamma", {0, R"(\mathit{\Gamma})"}}, {"varDelta", {0, R"(\mathit{\Delta})"}}, {"varTheta", {0, R"(\mathit{\Theta})"}},
    {"varLambda", {0, R"(\mathit{\Lambda})"}}, {"varXi", {0, R"(\mathit{\Xi})"}}, {"varPi", {0, R"(\mathit{\Pi})"}},
    {"varSigma", {0, R"(\mathit{\Sigma})"}}, {"varUpsilon", {0, R"(\mathit{\Upsilon})"}}, {"varPhi", {0, R"(\mathit{\Phi})"}},
    {"varPsi", {0, R"(\mathit{\Psi})"}}, {"varOmega", {0, R"(\mathit{\Omega})"}},
    {"substack", {1, R"(\begin{subarray}{c}#1\end{subarray})"}}, {"mathstrut", {0, R"(\vphantom{(})"}}, {"strut", {0, R"(\rule[-.36em]{0pt}{1.2em})"}},
    {"limsup", {0, R"(\operatorname*{lim\,sup})"}}, {"liminf", {0, R"(\operatorname*{lim\,inf})"}},
    {"injlim", {0, R"(\operatorname*{inj\,lim})"}}, {"projlim", {0, R"(\operatorname*{proj\,lim})"}},
    {"varlimsup", {0, R"(\operatorname*{\overline{lim}})"}}, {"varliminf", {0, R"(\operatorname*{\underline{lim}})"}},
    {"varinjlim", {0, R"(\operatorname*{\underrightarrow{lim}})"}}, {"varprojlim", {0, R"(\operatorname*{\underleftarrow{lim}})"}},
    {"argmin", {0, R"(\operatorname*{arg\,min})"}}, {"argmax", {0, R"(\operatorname*{arg\,max})"}}, {"plim", {0, R"(\operatorname*{plim})"}},
    {"bmod", {0, R"(\mathbin{\mkern1mu\mathrm{mod}\mkern1mu})"}},
    {"pod", {1, R"(\mathchoice{\mkern18mu}{\mkern8mu}{\mkern8mu}{\mkern8mu}(#1))"}},
    {"pmod", {1, R"(\pod{\mathrm{mod}\mkern6mu#1})"}},
    {"mod", {1, R"(\mathchoice{\mkern18mu}{\mkern12mu}{\mkern12mu}{\mkern12mu}\mathrm{mod}\mkern6mu#1)"}},
    {"Colonapprox", {0, R"(\mathrel{\dblcolon\approx})"}}, {"colonapprox", {0, R"(\mathrel{\vcentcolon\approx})"}},
    {"Colonsim", {0, R"(\mathrel{\dblcolon\sim})"}}, {"colonsim", {0, R"(\mathrel{\vcentcolon\sim})"}},
    {"coloneq", {0, R"(\mathrel{\vcentcolon\mathrel{-}})"}}, {"Coloneq", {0, R"(\mathrel{\dblcolon\mathrel{-}})"}},
    {"eqcolon", {0, R"(\mathrel{\mathrel{-}\vcentcolon})"}}, {"Eqcolon", {0, R"(\mathrel{\mathrel{-}\dblcolon})"}},
    {"Eqqcolon", {0, R"(\mathrel{=\dblcolon})"}}, {"colonequals", {0, R"(\coloneqq)"}}, {"coloncolonequals", {0, R"(\Coloneqq)"}},
    {"equalscolon", {0, R"(\eqqcolon)"}}, {"equalscoloncolon", {0, R"(\Eqqcolon)"}}, {"colonminus", {0, R"(\coloneq)"}},
    {"coloncolonminus", {0, R"(\Coloneq)"}}, {"minuscolon", {0, R"(\eqcolon)"}}, {"minuscoloncolon", {0, R"(\Eqcolon)"}},
    {"coloncolon", {0, R"(\dblcolon)"}}, {"coloncolonapprox", {0, R"(\Colonapprox)"}}, {"coloncolonsim", {0, R"(\Colonsim)"}},
    {"simcolon", {0, R"(\mathrel{\sim\vcentcolon})"}}, {"simcoloncolon", {0, R"(\mathrel{\sim\dblcolon})"}},
    {"approxcolon", {0, R"(\mathrel{\approx\vcentcolon})"}}, {"approxcoloncolon", {0, R"(\mathrel{\approx\dblcolon})"}},
    {"darr", {0, R"(\downarrow)"}}, {"dArr", {0, R"(\Downarrow)"}}, {"Darr", {0, R"(\Downarrow)"}}, {"uarr", {0, R"(\uparrow)"}},
    {"uArr", {0, R"(\Uparrow)"}}, {"Uarr", {0, R"(\Uparrow)"}}, {"larr", {0, R"(\leftarrow)"}}, {"lArr", {0, R"(\Leftarrow)"}},
    {"Larr", {0, R"(\Leftarrow)"}}, {"rarr", {0, R"(\rightarrow)"}}, {"rArr", {0, R"(\Rightarrow)"}}, {"Rarr", {0, R"(\Rightarrow)"}},
    {"harr", {0, R"(\leftrightarrow)"}}, {"hArr", {0, R"(\Leftrightarrow)"}}, {"Harr", {0, R"(\Leftrightarrow)"}},
    {"lrarr", {0, R"(\leftrightarrow)"}}, {"lrArr", {0, R"(\Leftrightarrow)"}}, {"Lrarr", {0, R"(\Leftrightarrow)"}},
    {"N", {0, R"(\mathbb{N})"}}, {"R", {0, R"(\mathbb{R})"}}, {"Z", {0, R"(\mathbb{Z})"}}, {"cnums", {0, R"(\mathbb{C})"}},
    {"Complex", {0, R"(\mathbb{C})"}}, {"natnums", {0, R"(\mathbb{N})"}}, {"reals", {0, R"(\mathbb{R})"}}, {"Reals", {0, R"(\mathbb{R})"}},
    {"alef", {0, R"(\aleph)"}}, {"alefsym", {0, R"(\aleph)"}}, {"bull", {0, R"(\bullet)"}}, {"clubs", {0, R"(\clubsuit)"}},
    {"Dagger", {0, R"(\ddagger)"}}, {"diamonds", {0, R"(\diamondsuit)"}}, {"empty", {0, R"(\emptyset)"}}, {"exist", {0, R"(\exists)"}},
    {"hearts", {0, R"(\heartsuit)"}}, {"image", {0, R"(\Im)"}}, {"infin", {0, R"(\infty)"}}, {"isin", {0, R"(\in)"}},
    {"plusmn", {0, R"(\pm)"}}, {"real", {0, R"(\Re)"}}, {"sdot", {0, R"(\cdot)"}}, {"sect", {0, R"(\S)"}}, {"spades", {0, R"(\spadesuit)"}},
    {"sub", {0, R"(\subset)"}}, {"sube", {0, R"(\subseteq)"}}, {"supe", {0, R"(\supseteq)"}}, {"thetasym", {0, R"(\vartheta)"}},
    {"weierp", {0, R"(\wp)"}},
    {"bra", {1, R"(\mathinner{\langle{#1}|})"}}, {"ket", {1, R"(\mathinner{|{#1}\rangle})"}}, {"braket", {1, R"(\mathinner{\langle{#1}\rangle})"}},
    {"Bra", {1, R"(\left\langle#1\right|)"}}, {"Ket", {1, R"(\left|#1\right\rangle)"}}, {"Braket", {1, R"(\left\langle#1\right\rangle)"}},
    {"set", {1, R"(\{\,#1\,\})"}}, {"Set", {1, R"(\left\{\:#1\:\right\})"}}, {"abs", {1, R"(\left|#1\right|)"}}, {"norm", {1, R"(\left\|#1\right\|)"}},
    {"cancelto", {2, R"({\cancel{#2}}^{#1})"}}, {"overbar", {1, R"(\overline{#1})"}},
    {"TeX", {0, R"(\text{T\kern-.1667em\raisebox{-.5ex}{E}\kern-.125em X})"}},
    {"LaTeX", {0, R"(\text{L\kern-.3em\raisebox{.2em}{\scriptsize A}\kern-.12em\TeX})"}},
    {"KaTeX", {0, R"(\text{K\kern-.2em\raisebox{.2em}{\scriptsize A}\kern-.12em\TeX})"}},
};

// ── colours ─────────────────────────────────────────────────────────────────

struct Colour { std::string_view name; int rgb; };
constexpr Colour kColours[] = {   // the ones CSS and dvips name alike are CSS's
    {"black", 0x000000}, {"white", 0xffffff}, {"red", 0xff0000}, {"green", 0x008000}, {"blue", 0x0000ff}, {"cyan", 0x00ffff}, {"magenta", 0xff00ff},
    {"yellow", 0xffff00}, {"gray", 0x808080}, {"grey", 0x808080}, {"orange", 0xffa500}, {"purple", 0x800080}, {"brown", 0xa52a2a}, {"pink", 0xffc0cb},
    {"lime", 0x00ff00}, {"olive", 0x808000}, {"teal", 0x008080}, {"violet", 0xee82ee}, {"navy", 0x000080}, {"maroon", 0x800000}, {"aqua", 0x00ffff},
    {"fuchsia", 0xff00ff}, {"silver", 0xc0c0c0}, {"gold", 0xffd700}, {"crimson", 0xdc143c}, {"coral", 0xff7f50}, {"salmon", 0xfa8072}, {"tomato", 0xff6347},
    {"indigo", 0x4b0082}, {"turquoise", 0x40e0d0}, {"orchid", 0xda70d6}, {"plum", 0xdda0dd}, {"khaki", 0xf0e68c}, {"tan", 0xd2b48c}, {"chocolate", 0xd2691e},
    {"darkgray", 0xa9a9a9}, {"lightgray", 0xd3d3d3}, {"darkgrey", 0xa9a9a9}, {"lightgrey", 0xd3d3d3}, {"dimgray", 0x696969}, {"slategray", 0x708090},
    {"darkred", 0x8b0000}, {"darkgreen", 0x006400}, {"darkblue", 0x00008b}, {"darkorange", 0xff8c00}, {"darkviolet", 0x9400d3}, {"darkcyan", 0x008b8b},
    {"darkmagenta", 0x8b008b}, {"lightblue", 0xadd8e6}, {"lightgreen", 0x90ee90}, {"lightyellow", 0xffffe0}, {"lightpink", 0xffb6c1}, {"lightcyan", 0xe0ffff},
    {"skyblue", 0x87ceeb}, {"steelblue", 0x4682b4}, {"royalblue", 0x4169e1}, {"dodgerblue", 0x1e90ff}, {"cornflowerblue", 0x6495ed}, {"deepskyblue", 0x00bfff},
    {"midnightblue", 0x191970}, {"forestgreen", 0x228b22}, {"seagreen", 0x2e8b57}, {"limegreen", 0x32cd32}, {"springgreen", 0x00ff7f}, {"yellowgreen", 0x9acd32},
    {"hotpink", 0xff69b4}, {"deeppink", 0xff1493}, {"firebrick", 0xb22222}, {"orangered", 0xff4500}, {"goldenrod", 0xdaa520}, {"sienna", 0xa0522d},
    {"lavender", 0xe6e6fa}, {"beige", 0xf5f5dc}, {"ivory", 0xfffff0}, {"wheat", 0xf5deb3}, {"transparent", 0xffffff},
    {"RedOrange", 0xf26035}, {"BurntOrange", 0xf7921d}, {"Emerald", 0x00a99d}, {"ProcessBlue", 0x00b0f0}, {"NavyBlue", 0x006eb8}, {"RoyalPurple", 0x613f99},
    {"Mulberry", 0xa93c93}, {"RubineRed", 0xed017d}, {"BrickRed", 0xb6321c}, {"Cerulean", 0x00a2e3}, {"PineGreen", 0x008b72}, {"OliveGreen", 0x3c8031},
    {"JungleGreen", 0x00a99a}, {"BlueViolet", 0x473992}, {"Periwinkle", 0x7977b8}, {"Sepia", 0x671800}, {"WildStrawberry", 0xee2967}, {"Dandelion", 0xfdbc42},
};

// ── the mathematical alphabets ──────────────────────────────────────────────

[[nodiscard]] bool latin(char32_t c) noexcept { return (c >= U'A' && c <= U'Z') || (c >= U'a' && c <= U'z'); }

/// Letters that had a code point before the alphabets were made, and have it still.
constexpr std::array<std::array<char32_t, 2>, 24> kHoles{{
    {0x1D455, 0x210E}, {0x1D49D, 0x212C}, {0x1D4A0, 0x2130}, {0x1D4A1, 0x2131}, {0x1D4A3, 0x210B}, {0x1D4A4, 0x2110}, {0x1D4A7, 0x2112}, {0x1D4A8, 0x2133},
    {0x1D4AD, 0x211B}, {0x1D4BA, 0x212F}, {0x1D4BC, 0x210A}, {0x1D4C4, 0x2134}, {0x1D506, 0x212D}, {0x1D50B, 0x210C}, {0x1D50C, 0x2111}, {0x1D515, 0x211C},
    {0x1D51D, 0x2128}, {0x1D53A, 0x2102}, {0x1D53F, 0x210D}, {0x1D545, 0x2115}, {0x1D547, 0x2119}, {0x1D548, 0x211A}, {0x1D549, 0x211D}, {0x1D551, 0x2124},
}};

/// Where the Greek letter stands in an alphabet of them; -1: it isn't one.
[[nodiscard]] int greek(char32_t c) noexcept {
    if (c >= 0x391 && c <= 0x3A9) return static_cast<int>(c - 0x391);
    if (c >= 0x3B1 && c <= 0x3C9) return static_cast<int>(c - 0x3B1) + 26;
    switch (c) {
        case 0x3F4: return 17;
        case 0x2207: return 25;
        case 0x2202: return 51;
        case 0x3F5: return 52;
        case 0x3D1: return 53;
        case 0x3F0: return 54;
        case 0x3D5: return 55;
        case 0x3F1: return 56;
        case 0x3D6: return 57;
        default: return -1;
    }
}

} // namespace

const Symbol* symbol(std::string_view name) noexcept {
    const auto& all = signs().by_name;
    const auto it = all.find(name);
    return it == all.end() ? nullptr : &it->second;
}

Atom atom_of(char32_t code) noexcept {
    const auto& all = signs().by_code;
    if (const auto it = all.find(code); it != all.end()) return it->second;
    const bool arrow = (code >= 0x2190 && code <= 0x21FF) || (code >= 0x27F0 && code <= 0x27FF) || (code >= 0x2900 && code <= 0x297F);
    const bool compared = (code >= 0x223C && code <= 0x228B) || (code >= 0x2A7D && code <= 0x2ACC);
    return arrow || compared ? Atom::rel : Atom::ord;
}

const Short* shorthand(std::string_view name) noexcept {
    static const auto all = [] {
        std::unordered_map<std::string_view, Short> m;
        for (const auto& s : kShorts) m.emplace(s.name, s.is);
        return m;
    }();
    const auto it = all.find(name);
    return it == all.end() ? nullptr : &it->second;
}

char32_t styled(char32_t code, Face face) noexcept {
    const bool digit = code >= U'0' && code <= U'9', letter = latin(code);
    const int g = greek(code);
    if (!digit && !letter && g < 0) {
        if (face.given && !face.italic) return code;
        return code == 0x131 ? 0x1D6A4 : code == 0x237 ? 0x1D6A5 : code;
    }
    if (g >= 0) {
        if (face.family == Family::sans || face.family == Family::mono || face.family == Family::blackboard) face.bold = false;
        const bool capital = g < 26, slant = face.given ? face.italic && g != 25 : !capital;   // as TeX has them: Γ stands, γ leans
        const char32_t base = face.bold ? (slant ? 0x1D71C : 0x1D6A8) : slant ? 0x1D6E2 : 0;
        return base ? base + static_cast<char32_t>(g) : code;
    }
    const auto pick = [&](char32_t plain, char32_t bold, char32_t italic, char32_t both) {
        return face.bold && face.italic ? both : face.bold ? bold : face.italic ? italic : plain;
    };
    if (!face.given && letter) face.italic = true;
    char32_t base = 0;
    if (digit) {
        switch (face.family) {
            case Family::blackboard: base = 0x1D7D8; break;
            case Family::sans: base = face.bold ? 0x1D7EC : 0x1D7E2; break;
            case Family::mono: base = 0x1D7F6; break;
            default: base = face.bold ? 0x1D7CE : 0;
        }
        return base ? base + (code - U'0') : code;
    }
    switch (face.family) {
        case Family::roman: base = pick(0, 0x1D400, 0x1D434, 0x1D468); break;
        case Family::sans: base = pick(0x1D5A0, 0x1D5D4, 0x1D608, 0x1D63C); break;
        case Family::mono: base = 0x1D670; break;
        case Family::blackboard: base = 0x1D538; break;
        case Family::calligraphic:
        case Family::script: base = face.bold ? 0x1D4D0 : 0x1D49C; break;
        case Family::fraktur: base = face.bold ? 0x1D56C : 0x1D504; break;
    }
    if (!base) return code;
    const char32_t at = base + (code >= U'a' ? code - U'a' + 26 : code - U'A');
    for (const auto& [hole, real] : kHoles)
        if (hole == at) return real;
    return at;
}

int colour_of(std::string_view name, std::string_view model) noexcept {
    while (!name.empty() && name.front() == ' ') name.remove_prefix(1);
    while (!name.empty() && name.back() == ' ') name.remove_suffix(1);
    if (model == "rgb" || model == "RGB" || model == "gray") {   // three numbers, to 1 or to 255
        std::array<double, 3> v{};
        std::size_t n = 0;
        for (std::size_t i = 0; i < name.size() && n < v.size(); ++n) {
            double unit = 0;   // the last digit's worth, once past the point
            for (; i < name.size() && name[i] != ','; ++i) {
                if (name[i] == '.') unit = 1;
                else if (name[i] >= '0' && name[i] <= '9') {
                    if (unit > 0) v[n] += (name[i] - '0') * (unit /= 10);
                    else v[n] = std::min(v[n] * 10 + (name[i] - '0'), 1e6);
                } else if (name[i] != ' ') return -1;
            }
            ++i;
        }
        if (model == "gray") v[1] = v[2] = v[0], n = n == 1 ? 3 : 0;
        if (n != 3) return -1;
        int rgb = 0;
        for (const double x : v) rgb = rgb * 256 + static_cast<int>(std::clamp(model == "RGB" ? x : x * 255, 0.0, 255.0) + 0.5);
        return rgb;
    }
    const bool hashed = name.starts_with('#');
    const auto digits = hashed ? name.substr(1) : name;
    const bool all_hex = std::ranges::all_of(digits, [](char c) { return (c >= '0' && c <= '9') || ((c | 0x20) >= 'a' && (c | 0x20) <= 'f'); });
    if (all_hex && digits.size() == 6) return static_cast<int>(hex(digits));
    if (all_hex && digits.size() == 3 && (hashed || model == "HTML")) {
        const auto v = static_cast<int>(hex(digits));
        return (v >> 8) * 0x110000 + ((v >> 4) & 15) * 0x1100 + (v & 15) * 0x11;
    }
    for (const auto& c : kColours)
        if (c.name == name) return c.rgb;
    std::string low(name);
    for (char& c : low) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);   // Red, ForestGreen
    for (const auto& c : kColours)
        if (c.name == low) return c.rgb;
    return -1;
}

} // namespace eemacs::core::math
