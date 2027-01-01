// live — pictures in the terminal: a picture's own file, and those a document names.

#include "live/live.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace live {

void picture_open(const Model& m, Window& w, const eemacs::core::BufferView& b) {
    if (!b.picture) w.picture.reset();
    else if (!w.picture || w.picture->file != b.file) w.picture = std::make_shared<PictureState>(PictureState{.file = b.file});
    if (!w.document) return;
    constexpr std::string_view kPreview = "Preview: ";
    std::string file = b.file;
    if (b.name.starts_with(kPreview) && m.snapshot)
        for (const auto& of : m.snapshot->all_buffers)
            if (of.name == std::string_view(b.name).substr(kPreview.size())) file = of.file;
    w.document->of_file(std::move(file));
}

} // namespace live
