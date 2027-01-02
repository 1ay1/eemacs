#include <eemacs/tui/widgets/frame/window_tree/window/mode_line/mode_line.hpp>

#include <algorithm>
#include <string>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/glyphs.hpp>
#include <eemacs/tui/core/icons.hpp>
#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

namespace {

struct Segment {
    ModeSeg seg;
    Runs    runs;
    int     priority;   // higher survives longer
    bool    right;
};

[[nodiscard]] std::string_view eol_name(Eol e) noexcept {
    switch (e) {
        case Eol::lf:   return "LF";
        case Eol::crlf: return "CRLF";
        case Eol::cr:   return "CR";
    }
    return "LF";
}

} // namespace

std::string plain_encoding(const BufferInfo& b) {
    std::string out = b.encoding == "UTF-8" ? std::string() : b.encoding;
    if (b.eol != Eol::lf) out += (out.empty() ? "" : " ") + std::string(eol_name(b.eol));
    return out;
}

Element ModeLine::view() const {
    return sized([self = *this](int w, int) { return self.render(w); }, 1);
}

Element ModeLine::render(int w) const {
    const Face bar = active ? Face::mode_line : Face::mode_line_inactive;
    const maya::Style bar_st = style(bar);
    const auto dimmed = [&](Face f) { return active ? bar_st + f : bar_st + Face::mode_line_dim; };
    const auto hot = [&](ModeSeg s) { return ix.hot(target::ModeLineSeg{window, s}); };
    const auto seg_base = [&](ModeSeg s) { return hot(s) ? bar_st + Face::mode_line_hot : bar_st; };

    std::vector<Segment> segs;
    const auto make = [&](ModeSeg s, int prio, bool right) -> Runs& {
        segs.push_back({s, Runs(seg_base(s)), prio, right});
        return segs.back().runs;
    };

    // ── left ────────────────────────────────────────────────────────────
    {
        auto& r = make(ModeSeg::badge, 100, false);
        const maya::Style b = active ? style(Face::mode_line_badge) : style(Face::mode_line_badge_off);
        r.add(" " + std::to_string(number) + " ", b);
    }
    if (recording) {
        auto& r = make(ModeSeg::badge, 90, false);
        r.add(" \u25CF " + *recording + " ", bar_st + Face::error);
    }
    {
        auto& r = make(ModeSeg::modified, 95, false);
        r.pad(1);
        if (buffer.readonly)      r.add(glyph::lock, dimmed(Face::mode_line_readonly));
        else if (buffer.modified) r.add(glyph::modified, dimmed(Face::mode_line_modified));
        else                      r.add(glyph::check, dimmed(Face::mode_line_dim));
    }
    {
        auto& r = make(ModeSeg::buffer, 99, false);
        const Icon ic = icon_for(buffer.name);
        r.pad(1).add(ic.glyph, active ? bar_st + ic.face : bar_st + Face::mode_line_dim).pad(1);
        r.add(buffer.name, active ? bar_st + Face::mode_line_buffer_id : bar_st);
        r.pad(1);
    }
    {
        auto& r = make(ModeSeg::position, 80, false);
        const int pct = total_lines <= 1 ? 100 : (point.line * 100) / std::max(1, total_lines - 1);
        r.pad(1).add(std::to_string(point.line + 1) + ":" + std::to_string(point.col), dimmed(Face::default_));
        r.add("  " + std::to_string(pct) + "%", dimmed(Face::mode_line_dim)).pad(1);
    }

    // ── right ───────────────────────────────────────────────────────────
    if (buffer.diagnostics.any()) {
        auto& r = make(ModeSeg::minor_modes, 60, true);
        r.pad(1);
        if (buffer.diagnostics.errors)
            r.add(std::string(glyph::error) + " " + std::to_string(buffer.diagnostics.errors) + " ",
                  dimmed(Face::error));
        if (buffer.diagnostics.warnings)
            r.add(std::string(glyph::warning) + " " + std::to_string(buffer.diagnostics.warnings) + " ",
                  dimmed(Face::warning));
        if (buffer.diagnostics.notes)
            r.add(std::string(glyph::info) + " " + std::to_string(buffer.diagnostics.notes) + " ",
                  dimmed(Face::info));
    }
    if (buffer.vc_branch) {
        auto& r = make(ModeSeg::vc, 70, true);
        r.pad(1).add(std::string(glyph::branch) + " " + *buffer.vc_branch, dimmed(Face::mode_line_vc)).pad(1);
    }
    {
        auto& r = make(ModeSeg::major_mode, 85, true);
        r.pad(1).add(buffer.major_mode, dimmed(Face::mode_line_mode));
        r.pad(1);
    }
    if (!buffer.minor_modes.empty()) {
        auto& r = make(ModeSeg::minor_modes, 40, true);
        std::string s;
        for (const auto& m : buffer.minor_modes) s += (s.empty() ? "" : " ") + m;
        r.add(s, dimmed(Face::mode_line_dim)).pad(1);
    }
    {
        auto& r = make(ModeSeg::encoding, 30, true);
        r.pad(1).add(buffer.encoding, dimmed(Face::mode_line_dim)).pad(1);
    }
    {
        auto& r = make(ModeSeg::eol, 20, true);
        r.add(eol_name(buffer.eol), dimmed(Face::mode_line_dim)).pad(1);
    }

    // ── responsive: drop lowest priority until it fits ──────────────────
    const auto total = [&] {
        int n = 0;
        for (const auto& s : segs) n += s.runs.width();
        return n;
    };
    while (total() > w && segs.size() > 1) {
        auto it = std::ranges::min_element(segs, {}, &Segment::priority);
        segs.erase(it);
    }

    using namespace maya::dsl;
    std::vector<Element> kids;
    bool spaced = false;
    for (auto& s : segs) {
        if (s.right && !spaced) { kids.push_back(spacer()); spaced = true; }
        const Target t = target::ModeLineSeg{window, s.seg};
        kids.push_back(chip(std::move(s.runs), t));
    }
    if (!spaced) kids.push_back(spacer());
    return (h(std::move(kids)) | bgc(bg_of(bar)) | width(w) | height(1) |
            region(target::ModeLine{window}))
        .build();
}

} // namespace eemacs::tui
