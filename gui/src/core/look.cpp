#include <eemacs/gui/core/look.hpp>

#include <cmath>

namespace eemacs::gui {

float Look::advance(const Ctx& c, std::string_view s, float size, bool mono) const {
    mayag::TextStyle st;
    st.size = size;
    if (mono) {
        st.family = mayag::FontFamily::mono;
        st.ligatures = false;
    }
    return c.measurer().advance(s, st);
}

Look Look::of(const Ctx& c, const EmacsTheme& t) {
    Look l;
    l.theme = &t;
    l.radius = t.chrome.radius_small + 1.0f;
    l.radius_lg = t.chrome.radius_medium + 1.0f;
    const float w = l.advance(c, "0000000000", l.code, true) / 10.0f;
    l.cell_w = w > 0.0f ? w : l.code * 0.6f;
    l.line_h = std::round(l.code * 1.55f);
    return l;
}

} // namespace eemacs::gui
