#include <eemacs/gui/widgets/frame/window_tree/window/tab_line/file_tab/file_tab.hpp>
#include <eemacs/gui/widgets/controls/badge/badge.hpp>

#include <mayag/widget/file_icon.hpp>
#include <mayag/widget/icons.hpp>

#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>

#include <algorithm>
#include <string_view>
#include <utility>

namespace eemacs::gui {

Node FileTab::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const bool is_cur = current;
    const bool terminal = l.plain && tab.name.starts_with("*Terminal");   // a shell's, in the panel or in a pane

    // close affordance: × on the current tab; a dot on modified tabs that
    // turns into × when the tab is hovered (group_hovered).
    const bool dotted = tab.modified || tab.waiting || tab.busy;
    Node close = tab.pinned ? (h(node(icon(c, Icon::pin, 12, Rgb_(face::fg_dim)))) | size(18, 18) | center | tooltip("Pinned")).build()
               : IconButton{.icon = Icon::close, .glyph = 12, .box = {18, 18}, .target = target::BufferTabClose{window, index},
                            .tip = terminal ? "Close terminal" : l.plain ? "Close file" : "Close buffer",
                            .rest = !dotted && (l.tab_close == Look::TabClose::always || is_cur) ? 1.0f : 0.0f, .named = false}
                     .view(c);
    // Settings › Close buttons › Never: a tab closes by Ctrl+W, a middle click, its menu
    if (l.tab_close == Look::TabClose::never && !tab.pinned) close = (box() | size(6, 18)).build();
    Node mark = dotted
        ? (z(node(std::move(close)),
             h(node(Dot{.ink = tab.modified ? face::fg_warning : tab.waiting ? face::fg_accent : face::fg_faint, .size = tab.busy ? 6.0f : 8.0f}.view(c))) |
                 size(18, 18) | center |
                 group_hovered(opacity(l.tab_close == Look::TabClose::never ? 1.0f : 0.0f)) | transition())).build()
        : std::move(close);

    // two files of one name are "main.py<src>" and "main.py<lib>" to Emacs: the
    // name, and its folder beside it, quieter
    const auto [name_of, folder] = l.plain && !terminal ? tab.parts() : std::pair<std::string_view, std::string_view>(tab.text(), {});
    auto said = text_owned(std::string(name_of)) | font(l.ui) | fg(is_cur || tab.waiting ? face::fg_default : face::fg_dim) | ellipsis | shrink() | min_size(0, 0);
    Node name = tab.preview ? (std::move(said) | italic).build() : std::move(said).build();
    // a shell's tab is a terminal's, not a file with no type
    // (nor is a page of the editor's own)
    static constexpr std::pair<std::string_view, Icon> kPages[] = {
        {"Settings", Icon::settings}, {"Welcome", Icon::sparkles}, {"All Changes", Icon::git_branch}, {"Find in Project", Icon::search},
        {"Extensions", Icon::plug}, {"*Debug Console*", Icon::bug}};
    const auto own = std::ranges::find(kPages, std::string_view(tab.name), &std::pair<std::string_view, Icon>::first);
    Node glyph = own != std::end(kPages) ? icon(c, own->second, 13, Rgb_(is_cur ? face::fg_accent : face::fg_dim))
               : terminal ? icon(c, Icon::terminal, 13, Rgb_(is_cur || tab.waiting ? face::fg_accent : face::fg_dim))
                          : file_icon(c.theme, tab.parts().first, 12).build();
    // a short tab (a narrow pane's) is its name first: the icon goes, then the
    // close button (Ctrl+W and a middle click still close it)
    const bool tight = width < 104, tiny = width < 72;
    std::vector<Node> cells;
    if ((l.tab_icons || terminal) && !tight) cells.push_back(std::move(glyph));   // Settings › Icons in tabs
    cells.push_back(std::move(name));
    if (!folder.empty() && !tight)
        cells.push_back((text_owned(std::string(folder)) | font(l.ui_small) | fg(face::fg_faint) | ellipsis | shrink(4) | min_size(0, 0)).build());
    if (!tiny) cells.push_back(std::move(mark));
    auto body = h_list(std::move(cells), 7)
                | pad(0, tiny ? 8.0f : 10.0f) | height(l.tab_h) | mayag::dsl::width(width - 1) | clip |
                align(mayag::Align::center) | group() | pointer_cursor | on(target::BufferTab{window, index}) |
                role(mayag::a11y::Role::tab) | label(tab.text());
    if (!tab.tip.empty()) body = std::move(body) | tooltip(tab.tip);
    if (is_cur)
        return (z(node((std::move(body) | bg(active ? face::bg_window : face::bg_window_dim)).build()),
                  box() | mayag::dsl::width(pct(100)) | height(2) | bg(active ? face::fg_accent : face::fg_faint) |
                      absolute(0, 0)) | when(lifted, opacity(0.35f))).build();
    return (std::move(body) | hovered(bg(face::fade(face::fg_default, 0.04f))) | transition() | when(lifted, opacity(0.35f))).build();
}

} // namespace eemacs::gui
