#include <eemacs/core/frame_plan.hpp>

namespace eemacs::core {

bool is_page(std::string_view buffer) noexcept { return buffer == "Welcome" || buffer == "Settings" || buffer == "Extensions" || buffer == "Find in Project"; }

WindowPlan plan_window(const WindowView& v, const BufferView* b, const std::filesystem::path& project_root) {
    WindowPlan p;
    if (!b) return p;
    p.page = is_page(b->name);
    p.utility = b->name.starts_with(' ') && v.mode_line && v.mode_line->none;
    p.app = b->special;
    p.trailing = !b->no_trailing && !p.utility;
    if (b->numbers != BufferView::Numbers::frontend) p.numbers = b->numbers;
    if (p.utility) p.numbers = BufferView::Numbers::off;
    p.cursor = b->cursor;
    if (!b->file.empty()) {
        const std::filesystem::path f(b->file);
        std::error_code ec;
        const auto rel = project_root.empty() ? std::filesystem::path()
                                              : std::filesystem::relative(f.parent_path(), project_root, ec);
        if (!project_root.empty() && !ec && !rel.empty() && !rel.native().starts_with("..")) {
            p.in_project = true;
            if (rel != ".")
                for (const auto& part : rel) p.dirs.push_back(part.string());
        } else if (f.has_parent_path() && f.parent_path().has_filename()) {
            p.dirs.push_back(f.parent_path().filename().string());
        }
    }
    return p;
}

std::vector<float> lisp_split_weights(const Layout& split, float chrome_rows) {
    const bool row = split.kind == Layout::Kind::side_by_side;
    std::vector<float> out;
    for (const auto& k : split.kids) {
        const int n = row ? k.cols : k.lines;
        if (n <= 0) return {};
        out.push_back(static_cast<float>(n) + (row ? 0.0f : chrome_rows));
    }
    return out;
}

std::vector<float> choose_split_weights(const std::vector<float>& lisp, const std::vector<float>* prev_lisp,
                                        const std::vector<float>* prev_weights) {
    if (!lisp.empty() && (!prev_lisp || *prev_lisp != lisp)) return lisp;
    if (prev_weights) return *prev_weights;
    return lisp;
}

MinibufferPlace minibuffer_place(const Snapshot& s) noexcept {
    if (!s.minibuffer) return MinibufferPlace::none;
    const auto& mb = *s.minibuffer;
    if (mb.shown_in > 0) return MinibufferPlace::child_frame;
    if (mb.shown_in < 0) return MinibufferPlace::hidden;
    return mb.lines.empty() ? MinibufferPlace::echo_native : MinibufferPlace::echo_lines;
}

} // namespace eemacs::core
