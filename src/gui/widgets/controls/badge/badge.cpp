#include <eemacs/gui/widgets/controls/badge/badge.hpp>

namespace eemacs::gui {

Node IconText::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    return (h(node(mayag::dsl::icon(c, icon, glyph, Rgb_(icon_ink ? *icon_ink : ink))),
              text_owned(text) | font(size > 0 ? size : look.ui_small) | fg(ink) | when(strong, semibold) | ellipsis | shrink() |
                  min_size(0, 0))
            | mayag::dsl::gap(gap) | align(mayag::Align::center) | shrink() | min_size(0, 0))
        .build();
}

Node Dot::view(const Ctx&) const {
    using namespace mayag::dsl;
    return (box() | mayag::dsl::size(size, size) | radius(size * 0.5f) | bg(ink)).build();
}

Node Badge::view(const Ctx&) const {
    using namespace mayag::dsl;
    const Look& l = look;
    switch (kind) {
        case Kind::tile:
            return (h(text_owned(text) | font(l.ui_small) | bold | monospace | fg(ink)) | size(18, 18) | center |
                    radius(corner(5)) | bg(face::fade(ink, 0.16f)) | when(!tip.empty(), tooltip(tip)))
                .build();
        case Kind::pill:
            return (h(text_owned(text) | font(l.ui_small - 1.5f) | fg(ink)) | pad(1, 6) | radius(corner(5)) |
                    bg(face::fade(face::fg_default, 0.07f)) | when(!tip.empty(), tooltip(tip)))
                .build();
        case Kind::letter: break;
    }
    return (text_owned(text) | font(l.ui_small) | semibold | fg(ink) | when(!tip.empty(), tooltip(tip))).build();
}

Badge symbol_badge(const Look& l, std::string_view kind, bool* known) {
    struct K { std::string_view words; const char* letter; mayag::var::Token ink; const char* says; };
    // (each list: the words, a space around each)
    static const K kinds[] = {
        {" class struct interface trait protocol union record object type typedef impl typeparameter ", "T", face::fl_type, "A type"},
        {" enum enummember ", "E", face::fl_type, "An enumeration"},
        {" namespace module package section heading headline ", "N", face::fl_preprocessor, "A group of definitions"},
        {" def function fn func fun defun method sub proc procedure constructor lambda defsubst ", "f", face::fl_function, "A function"},
        {" macro defmacro define ", "m", face::fl_keyword, "A macro"},
        {" variable var let const constant field property defvar defconst defcustom val member key string number boolean array ", "v", face::fl_property, "A value"},
    };
    std::string word = " ";
    for (const char ch : kind) word += static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch);
    word += ' ';
    for (const K& k : kinds)
        if (word.size() > 2 && k.words.find(word) != std::string_view::npos) {
            if (known) *known = true;
            return Badge{.look = l, .text = k.letter, .ink = k.ink, .kind = Badge::Kind::tile, .tip = k.says};
        }
    if (known) *known = false;
    return Badge{.look = l, .text = "\u00B7", .ink = face::fg_faint, .kind = Badge::Kind::tile};
}

} // namespace eemacs::gui
