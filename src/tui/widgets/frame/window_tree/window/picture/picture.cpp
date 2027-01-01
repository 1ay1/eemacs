#include <eemacs/tui/widgets/frame/window_tree/window/picture/picture.hpp>

#include <algorithm>
#include <format>
#include <utility>
#include <vector>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

namespace {

[[nodiscard]] std::string said(const Pictures::Info& i) {
    std::string out = i.format;
    if (i.ok()) out += std::format(" · {} × {}", i.w, i.h);
    const double kb = static_cast<double>(i.bytes) / 1024;
    if (i.bytes > 0) out += (out.empty() ? "" : " · ") + (kb < 1 ? std::format("{} bytes", i.bytes) : kb < 1024 ? std::format("{:.0f} KB", kb) : std::format("{:.1f} MB", kb / 1024));
    return out;
}

} // namespace

Element PictureView::view() const {
    return sized([self = *this](int w, int h) { return self.render(w, h); });
}

Element PictureView::render(int w, int h) const {
    const auto info = pictures().info(state->file);
    const auto cell = maya::graphics::cell_pixels();
    std::string trouble;
    if (info.coming) trouble = "Fetching this picture\u2026";
    else if (!info.ok()) trouble = "This picture can\u2019t be shown.";
    else if (!Pictures::here()) trouble = "This terminal has too few colours to show pictures.";
    PictureBox box;
    if (trouble.empty()) {
        // in blocks a small icon would be a cell or two: drawn larger, by whole steps
        const int most_w = std::max(1, w - 2), most_h = std::max(1, h - 3);
        int k = 1;
        if (maya::graphics::support() == maya::graphics::Support::blocks)
            while (k < 8 && info.w * k * 2 <= most_w * cell.w / 2 && info.h * k * 2 <= most_h * cell.h / 2) k *= 2;
        box = fit_picture(info.w * k, info.h * k, most_w, most_h, cell);
        // (the one before stands until this one is ready: a window is dragged)
        if (std::exchange(state->played, info.written) != info.written) state->player = pictures().play(state->file);
        auto p = state->player ? state->player->frame(box) : nullptr;
        if (!p && !(state->player && state->player->playing() && state->shown)) p = pictures().get(state->file, box);
        if (p) state->shown = std::move(p), state->box = box;
        else if (state->shown) box = state->box;
    } else state->shown = nullptr;

    const auto line = [w](const std::string& s, Face f) {
        const std::string t = ellipsize(s, w);
        Runs r;
        r.pad((w - width_of(t)) / 2).add(t, f).pad_to(w);
        return std::move(r).element();
    };
    using namespace maya::dsl;
    std::vector<Element> rows;
    const int high = trouble.empty() ? box.rows : 1;
    for (int i = std::max(0, (h - high - 2) / 2); i > 0; --i) rows.push_back(Runs{}.pad(w).element());
    if (!trouble.empty()) rows.push_back(line(trouble, Face::default_));
    else {
        auto p = maya::picture(state->shown);
        p.width(maya::Dimension::fixed(box.cols)).height(maya::Dimension::fixed(box.rows)).shrink(0.f);
        rows.push_back(maya::dsl::h(Runs{}.pad((w - box.cols) / 2).element(), std::move(p).build()).build());
    }
    std::string about = said(info);
    if (const auto playing = trouble.empty() && state->player ? state->player->playing() : std::nullopt)
        about += *playing ? " · Space pauses" : " · Space plays";
    rows.push_back(Runs{}.pad(w).element());
    rows.push_back(line(about, Face::shadow));
    return (v(std::move(rows)) | width(w) | height(h) | region(target::TextArea{window})).build();
}

} // namespace eemacs::tui
