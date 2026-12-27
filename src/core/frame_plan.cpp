#include <eemacs/core/frame_plan.hpp>

#include <cmath>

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

bool same_split_shares(const std::vector<float>& a, const std::vector<float>& b) noexcept {
    if (a.size() != b.size() || a.empty()) return false;
    if (a == b) return true;
    float ta = 0, tb = 0;
    for (std::size_t i = 0; i < a.size(); ++i) ta += a[i], tb += b[i];
    if (ta <= 0 || tb <= 0 || ta == tb) return false;   // (the same room shared out otherwise: a change)
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::fabs(b[i] - a[i] * tb / ta) > 1.0f) return false;
    return true;
}

std::vector<float> choose_split_weights(const std::vector<float>& lisp, const std::vector<float>* prev_lisp,
                                        const std::vector<float>* prev_weights, const std::vector<float>* asked) {
    if (prev_weights && asked && same_split_shares(*asked, lisp)) return *prev_weights;
    if (!lisp.empty() && (!prev_lisp || !same_split_shares(*prev_lisp, lisp))) return lisp;
    if (prev_weights) return *prev_weights;
    return lisp;
}

std::vector<int> lisp_pane_cells(const std::vector<float>& lisp, const std::vector<float>& weights, float chrome_rows) {
    const std::size_t n = lisp.size();
    if (n < 2 || weights.size() != n) return {};
    float total = 0, sum = 0;
    for (std::size_t i = 0; i < n; ++i) total += lisp[i], sum += weights[i];
    if (sum <= 0) return {};
    std::vector<int> out(n);
    int left = static_cast<int>(std::lround(total - chrome_rows * static_cast<float>(n)));
    bool same = true;
    for (std::size_t i = 0; i < n; ++i) {
        out[i] = i + 1 < n ? static_cast<int>(std::lround(total * weights[i] / sum - chrome_rows)) : left;
        left -= out[i];
        if (out[i] < 1) return {};
        same = same && out[i] == static_cast<int>(std::lround(lisp[i] - chrome_rows));
    }
    return same ? std::vector<int>{} : out;
}

MinibufferPlace minibuffer_place(const Snapshot& s) noexcept {
    if (!s.minibuffer) return MinibufferPlace::none;
    const auto& mb = *s.minibuffer;
    if (mb.shown_in > 0) return MinibufferPlace::child_frame;
    if (mb.shown_in < 0) return MinibufferPlace::hidden;
    return mb.lines.empty() ? MinibufferPlace::echo_native : MinibufferPlace::echo_lines;
}

} // namespace eemacs::core
