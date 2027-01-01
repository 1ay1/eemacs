#pragma once
// eemacs::office — what is in the files of other programs: a letter, a book, a
// workbook, an archive, a database, as Markdown or as a table, for both
// frontends' own views. Standard library only; what the system has for some of
// them is opened when it is needed, never linked.
//
// It reads files from anywhere, so it runs in a process of its own (child):
// a file made to break it can only end that.

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace eemacs::office {

/// Why a file can't be shown, in a sentence for whoever opened it.
struct Trouble : std::runtime_error {
    using std::runtime_error::runtime_error;
};

/// FILE as Markdown. Its pictures are written to the folder `cache`.
[[nodiscard]] std::string document(const std::string& file, const std::string& cache);

/// The same for `text`, which is of a kind that is written as text (Org, reStructuredText,
/// calendars, address cards); `name` is the file's. "" when it is of no such kind.
[[nodiscard]] std::string text_document(const std::string& name, std::string_view text, const std::string& cache = {});

/// The letters in a file of them (.mbox), five hundred from `from` (from 0) on: a line with how many
/// there are in all, then a table whose links go to eemacs:letter-N.
[[nodiscard]] std::string letters(const std::string& file, long from);
/// Letter `n` of them, or the only one of an .eml; its attached files' links go to eemacs:part-N.
[[nodiscard]] std::string letter(const std::string& file, long n, const std::string& cache);
/// Writes the attached file `part` of it to `folder`, and says where that is.
[[nodiscard]] std::string letter_part(const std::string& file, long n, int part, const std::string& folder);

/// The names of a workbook's sheets, and one of them (from 0) as comma separated text.
[[nodiscard]] std::vector<std::string> sheets(const std::string& file);
[[nodiscard]] std::string sheet(const std::string& file, int n);

/// What is in an archive: a line that is empty or says what is wrong with it, then
/// one for each file: KIND, SIZE, DATE and NAME (and where a link leads), with tabs
/// between them. KIND: f a file, d a folder, l a link, k a file locked with a password.
[[nodiscard]] std::string archive(const std::string& file);
/// The file `name` of it to the same place under `folder`, its path being the
/// answer; or, "", everything, and the answer says how much that was.
[[nodiscard]] std::string extract(const std::string& file, const std::string& folder, const std::string& name);

/// Any file as its bytes: a line with its size, a tab and what it is, then `n` bytes
/// from `at`, sixteen in a row: where, as numbers, as letters.
[[nodiscard]] std::string bytes_shown(const std::string& file, std::uint64_t at, std::size_t n);
/// Where `what` is in it, `hex` when that is written like "7f 45 4c", from `from` on or,
/// `back`, starting before it; "" when it isn't.
[[nodiscard]] std::string bytes_found(const std::string& file, const std::string& what, bool hex, std::uint64_t from, bool back);

/// The tables of an SQLite database: a line that is empty or says what isn't shown of it, then
/// one for each: t a table, v a view; how many rows (~ about, ? not known), its name, its columns; tabs between them.
[[nodiscard]] std::string tables(const std::string& file);
/// `count` rows of table `n` of them, from row `from` (both from 0) on, as comma separated text under
/// the names of its columns; those with `what` in them, unless that is "".
[[nodiscard]] std::string table_rows(const std::string& file, int n, long from, int count, const std::string& what);

/// The process itself: `--document FILE CACHE`, and the others of kModes in office.cpp.
/// Nothing when that isn't what the program was started for.
[[nodiscard]] std::optional<int> child(int argc, char** argv);

} // namespace eemacs::office
