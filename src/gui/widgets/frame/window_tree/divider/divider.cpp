#include <eemacs/gui/widgets/frame/window_tree/divider/divider.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/widgets/controls/resizer/resizer.hpp>

namespace eemacs::gui {

Node Divider::view(const Ctx& c) const {
    return Resizer{.axis = stacked ? Axis::column : Axis::row, .target = target::Divider{split, index}}.view(c);
}

} // namespace eemacs::gui
