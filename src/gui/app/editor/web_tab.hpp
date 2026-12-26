#pragma once
// eemacs::app::web — the browser's tabs, each a process of its own
// (lisp/web/web-child.el), by the name of the buffer that shows it. A tab
// says over a socket what its page looks like; a thread reads that, and
// settle() hands it to the UI thread, where everything else here is called.

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/gui/widgets/frame/window_tree/window/web_view/web_view.hpp>

namespace eemacs::app::web {

/// A picture the page shows, kept in a file its tab wrote.
/// (a canvas's file is written again and again: `version` counts).
struct Picture { std::string file, type; int version = 0; };

struct Tab {
    std::shared_ptr<const eemacs::gui::WebScene> scene;
    eemacs::gui::WebScrolls                      scrolls;
    std::map<int, int>                           scroll_seq;   // the last time the page itself moved a box
    std::map<std::uint64_t, Picture>             pictures;
    mayag::CursorShape                           shape = mayag::CursorShape::arrow;
    std::string                                  url, title;
    std::string                                  over;          // where the link under the pointer leads ("": none)
    bool                                         back = false, forward = false, loading = false;
    mayag::Vec2                                  size{};        // the pane, as the tab was last told: in the page's own pixels
    float                                        zoom = 1.0f;   // how much larger than itself the page is shown (Ctrl+= and Ctrl+-)
};

/// What a tab asks of the editor.
struct Asked {
    enum class What : std::uint8_t { state, menu, context, copy, say, open, key, ended, found };
    struct Row { std::string text; bool chosen = false, off = false; };
    What             what{};
    std::string      tab, text, more;       // copy, say, open, key: `text`; context: the link, what is selected
    bool             field = false;         // context: in a field that can be typed in
    mayag::Vec2      at{};
    std::vector<Row> rows;
};

/// Run a tab called `name`. False: no process could be started.
[[nodiscard]] bool start(const std::string& name);
void end(std::string_view name);
void end_all();
[[nodiscard]] Tab* find(std::string_view name) noexcept;
/// Tell a tab something: a Lisp form (web-child.el lists them).
void tell(std::string_view name, const std::string& form);

/// Take in what the tabs have said since; what they asked, in order.
[[nodiscard]] std::vector<Asked> settle();
/// Called (from any thread) when there is something to settle.
void on_wake(std::function<void()> f);
void wake();

} // namespace eemacs::app::web
