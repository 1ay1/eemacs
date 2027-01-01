#pragma once
// eemacs::app::pdf — PDFs, each read by a process of its own: a broken or
// hostile file can end that process, never the editor. The process holds the
// document open and draws pages with Poppler's library when the system has it
// (looked for as it runs, never linked), or else asks Poppler's programs.

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/gui/widgets/frame/window_tree/window/pages/pages.hpp>

namespace eemacs::app::pdf {

/// The process itself, `eemacs --pdf-pages FILE`: what it is asked comes in as
/// lines (draw CODE W H, words PAGE, outline, marks FROM COUNT, ...: `answer` in
/// pdf_child.cpp), what it says goes out. CODE: page * 8 + how it is shown (PagesState::look).
[[nodiscard]] int child(const char* file);

using Link = eemacs::gui::PageLink;
using Words = eemacs::gui::PageWords;

struct Said {
    enum class What : std::uint8_t { sizes, labels, drawn, thumb, part, clip, words, outline, marks, changed, about, extracted, locked, ended } what{};
    int page = 0, w = 0, h = 0, look = 0;   // marks: the first page, how many; changed: the page, and 1 when it could be; locked: passwords tried
    std::vector<mayag::Vec2>  sizes{};     // of every page, in points; empty: it can't be read, `why`
    std::vector<std::uint8_t> rgba{};
    std::shared_ptr<const Words> words{};
    std::vector<std::string>  labels{};
    std::vector<eemacs::gui::PageHeading> outline{};
    std::vector<std::vector<eemacs::gui::PageMark>> marks{};   // of each page
    std::vector<std::vector<eemacs::gui::PageField>> fields{};
    std::string why{};                     // clip: a PNG; changed, extracted: why it isn't saved, "" when it is; about: lines of "Name\tvalue"
};

/// Words to go in a line asked: hexadecimal.
[[nodiscard]] std::string hex(std::string_view s);

/// A document being read. All of it is for the UI thread; `wake` is called on another.
class Reader {
  public:
    Reader(const std::string& file, std::function<void()> wake);
    ~Reader();
    Reader(const Reader&) = delete;
    Reader& operator=(const Reader&) = delete;
    void ask(const std::string& line);
    [[nodiscard]] std::vector<Said> settle();

  private:
    struct Session;
    std::shared_ptr<Session> s_;
};

} // namespace eemacs::app::pdf
