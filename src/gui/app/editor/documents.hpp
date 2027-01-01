#pragma once
// eemacs::app — a Markdown file as a document: its text read, its pictures,
// formulas and diagrams asked for, and what the pointer and the keys do on it.

#include <optional>

#include "editor/model.hpp"
#include "editor/reduce.hpp"

namespace eemacs::app {

/// `w` shows a document: its text read again if it changed, and what it draws
/// besides words found, measured and queued for a worker to decode.
void document_pictures(Model& m, Window& w);
/// Find's text marked on the page, and the place it is at brought into view.
void document_find(const Model& m, Window& w);

bool document_press(Model& m, const Target& t, mayag::Vec2 local, mayag::MouseButton button);
bool document_click(Model& m, const Target& t, mayag::Vec2 local, int count, mayag::MouseButton button);
bool document_drag(Model& m, const mayag::Dragged& g);
/// Copy, Select All and Escape on a document, and Ctrl+V of a picture in Markdown's text; nullopt when it isn't one's.
[[nodiscard]] std::optional<Cmd> document_key(Model& m, const mayag::KeyEvent& k);

/// A picture off the clipboard, for the Markdown text that has the keyboard; false when `p` is another paste.
bool document_paste(Model& m, const ShellPaste& p);

} // namespace eemacs::app
