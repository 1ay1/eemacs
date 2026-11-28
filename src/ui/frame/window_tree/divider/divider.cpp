#include <eemacs/ui/frame/window_tree/divider/divider.hpp>

#include <maya/dsl.hpp>

#include <eemacs/ui/face/face.hpp>
#include <eemacs/ui/input/target.hpp>

namespace eemacs::ui {

Element Divider::view() const {
    using namespace maya::dsl;
    const Target t = target::Divider{split, index, Axis::row};
    const bool hot = ix.hot(t);
    // A left-only border stretches to the full height with no height math.
    Element bar = maya::detail::box()
                      .border(hot ? maya::BorderStyle::Bold : maya::BorderStyle::Single,
                              fg_of(hot ? Face::vertical_border_hot : Face::vertical_border))
                      .border_sides({.top = false, .right = false, .bottom = false, .left = true})
                      .width(maya::Dimension::fixed(1))();
    return (box()(std::move(bar)) | width(1) | region(t)).build();
}

} // namespace eemacs::ui
