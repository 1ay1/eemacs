#pragma once
// eemacs::office — what its own files share: a reader for each kind of file.

#include "words.hpp"

#include <functional>
#include <string>

namespace eemacs::office {

/// What a reader is given.
struct Source {
    std::string file;       // its name
    Bytes       bytes;
    Pictures&   pictures;
};

[[nodiscard]] std::string docx(const Zip& z, Pictures& pictures);
[[nodiscard]] std::string odt(const Zip& z, Pictures& pictures);
[[nodiscard]] std::string flat_odt(const Source& s);   // .fodt: the same in one XML file
[[nodiscard]] std::string pptx(const Zip& z, Pictures& pictures);
[[nodiscard]] std::string odp(const Zip& z, Pictures& pictures);
[[nodiscard]] std::string epub(const Zip& z, Pictures& pictures);
[[nodiscard]] std::string fb2(std::string_view bytes, Pictures& pictures);
[[nodiscard]] std::string rtf(std::string_view bytes, Pictures& pictures);
/// Word's and PowerPoint's files from before 2007, and Word 2003's in XML.
[[nodiscard]] std::string doc(Bytes b, Pictures& pictures);
[[nodiscard]] std::string ppt(Bytes b, Pictures& pictures);
[[nodiscard]] std::string word_xml(std::string_view bytes, Pictures& pictures);
[[nodiscard]] std::string calendar(std::string_view text, Pictures& pictures);
[[nodiscard]] std::string cards(std::string_view text, Pictures& pictures);
[[nodiscard]] std::string certificates(Bytes b);
[[nodiscard]] std::string torrent(Bytes b);

/// Workbooks from before 2007, and what else is called .xls: their sheets' names, and one as comma separated text.
[[nodiscard]] bool old_workbook(Bytes b);
[[nodiscard]] std::vector<std::string> old_sheets(Bytes b);
[[nodiscard]] std::string old_sheet(Bytes b, std::size_t n);
[[nodiscard]] std::vector<std::string> other_sheets(std::string_view file);
[[nodiscard]] std::string other_sheet(std::string_view file, std::size_t n);

/// The page a letter is written as. `to` has where a link may go, `picture` the file of one.
[[nodiscard]] std::string web_letter(const std::string& html, std::function<std::string(const std::string&)> to, std::function<std::string(const std::string&)> picture);

/// Texts with signs in them.
[[nodiscard]] std::string org(std::string_view text);
[[nodiscard]] std::string rst(std::string_view text);

/// Slide `n` (from 1) of a presentation, from its parts as Markdown.
[[nodiscard]] std::string slide_shown(int n, const std::string& title, const std::string& body, const std::string& notes, bool hidden);

} // namespace eemacs::office
