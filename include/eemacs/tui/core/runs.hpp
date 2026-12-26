#pragma once
// eemacs::tui — Runs: one line of styled text, built left to right.
//
// maya paints a TextElement whose `runs` partition its content into styled
// byte ranges. Runs keeps that invariant by construction (append-only, no
// gaps, no overlap) and tracks the display width as it goes, so widgets can
// pad and right-align without re-measuring.

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <maya/element/element.hpp>
#include <maya/element/text.hpp>
#include <maya/style/style.hpp>

#include <eemacs/tui/face/face.hpp>

namespace eemacs::tui {

class Runs {
public:
    Runs() = default;
    explicit Runs(maya::Style base) : base_(base) {}

    Runs& add(std::string_view s, maya::Style st) {
        if (s.empty()) return *this;
        const st_t merged = base_.merge(st);
        if (!runs_.empty() && runs_.back().style == merged &&
            runs_.back().byte_offset + runs_.back().byte_length == text_.size()) {
            runs_.back().byte_length += s.size();
        } else {
            runs_.push_back({text_.size(), s.size(), merged});
        }
        text_ += s;
        width_ += maya::string_width(s);
        return *this;
    }
    Runs& add(std::string_view s, Face f) { return add(s, style(f)); }
    Runs& add(std::string_view s) { return add(s, maya::Style{}); }

    /// `n` spaces in `st` (e.g. padding that must carry a background).
    Runs& pad(int n, maya::Style st = {}) {
        if (n > 0) add(std::string(static_cast<std::size_t>(n), ' '), st);
        return *this;
    }
    Runs& pad(int n, Face f) { return pad(n, style(f)); }

    /// Pad with spaces up to display column `col`.
    Runs& pad_to(int col, maya::Style st = {}) { return pad(col - width_, st); }
    Runs& pad_to(int col, Face f) { return pad_to(col, style(f)); }

    Runs& append(const Runs& o) {
        for (const auto& r : o.runs_)
            add(std::string_view(o.text_).substr(r.byte_offset, r.byte_length), r.style);
        return *this;
    }

    [[nodiscard]] int width() const noexcept { return width_; }
    [[nodiscard]] bool empty() const noexcept { return text_.empty(); }
    [[nodiscard]] const std::string& text() const noexcept { return text_; }

    [[nodiscard]] maya::Element element(maya::TextWrap wrap = maya::TextWrap::NoWrap) && {
        return maya::Element{maya::TextElement{
            .content = std::move(text_),
            .style   = base_,
            .wrap    = wrap,
            .runs    = std::move(runs_),
        }};
    }
    [[nodiscard]] maya::Element element(maya::TextWrap wrap = maya::TextWrap::NoWrap) const& {
        return Runs(*this).element(wrap);
    }

private:
    using st_t = maya::Style;
    maya::Style                  base_{};
    std::string                  text_;
    std::vector<maya::StyledRun> runs_;
    int                          width_ = 0;
};

/// Truncate `s` to at most `cols` display columns, appending "…" if cut.
[[nodiscard]] std::string ellipsize(std::string_view s, int cols);

/// Display width of `s` (wide chars count 2).
[[nodiscard]] inline int width_of(std::string_view s) noexcept { return maya::string_width(s); }

} // namespace eemacs::tui
