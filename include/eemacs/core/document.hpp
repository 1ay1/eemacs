#pragma once
// eemacs::core — the document: a buffer's text as both frontends and the
// renderer see it. Designed against what makes GNU Emacs redisplay slow:
//
//  * GNU Emacs keeps a gap buffer and finds line N by counting newlines
//    (count_lines, the long-line freeze). Here the text is a sequence of
//    lines, line N is O(1), and an edit copies only the lines it touches:
//    the line table is a persistent chunked vector, so a new version shares
//    every untouched chunk with the old one. Undo, the frontends and a
//    background lexer each hold an immutable snapshot for free.
//
//  * GNU Emacs re-fontifies regions with regexps (font-lock / jit-lock) and
//    can flash stale colours. Here syntax is an incremental per-line lexer
//    whose carried state is cached per line: an edit relexes from its first
//    line until the state that flows out of a line is what it was before,
//    which is almost always that one line.
//
//  * GNU Emacs redisplay diffs glyph matrices to find what changed. Here
//    every line carries a stable id and a version stamp, and every edit says
//    exactly which lines it replaced: a renderer caches rows by (id, version)
//    and rebuilds only those whose stamp moved.
//
// Columns are code points; byte offsets are UTF-8.

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include <eemacs/core/edit.hpp>

namespace eemacs::core {

/// The languages the document lexes. `elisp` has its own fontifier; the rest
/// map onto the shared lexer's language tables (src/core/languages.cpp: its
/// words, how it writes a comment and a string, what a name is). The `code_*`
/// ones are any language with no table of its own, told apart by how it
/// writes a comment (`//`, `#`, `--`, `;`, `%`): strings, numbers, comments
/// and the words most languages share are coloured from the first frame,
/// before (or without) a grammar of its own.
enum class Lang : std::uint16_t {
    plain, cpp, c, elisp, python, rust, shell, json, cmake, markdown, go, typescript, toml, yaml,
    dockerfile, makefile, config, code_slash, code_hash, code_dash, code_semi, code_percent,
    java, csharp, kotlin, swift, php, zig, scala, dart, groovy, proto, glsl, wgsl, solidity, fsharp, d, odin, objc,
    css, scss, html, xml, ruby, crystal, perl, raku, r, julia, elixir, nim, powershell, fish, nix, hcl, graphql, gdscript,
    haskell, lean, lua, sql, ada, clojure, lisp, erlang, ocaml, llvm, wat, gleam, tex, typst, tsx,
    ignore,   // (the last: languages.cpp sizes its tables by it; the numbers after are more_languages.inc's rows)
};

/// What a run of a line is (font-lock's faces, frontend-neutral). Each
/// frontend maps it to its own face once.
enum class Syntax : std::uint8_t {
    text, keyword, type, function, number, string, comment, constant,
    op, punct, preproc, property, builtin, heading,
};

/// One highlighted run: bytes [beg, end) of a line. A backend that colours
/// with its own faces (Emacs) also names one: `face` indexes the frontend's
/// face style table (0: draw by `syntax`).
struct SyntaxSpan {
    std::uint32_t beg = 0, end = 0;
    Syntax        syntax = Syntax::text;
    std::uint16_t face = 0;
    friend constexpr bool operator==(SyntaxSpan, SyntaxSpan) = default;
};

/// A line's identity across edits: the id stays with the line's text while
/// lines around it are inserted or removed; the version changes when the
/// line's own text (or its syntax) changes. A renderer keys its row cache on
/// both.
struct LineStamp {
    std::uint32_t id = 0;
    std::uint32_t version = 0;
    friend constexpr bool operator==(LineStamp, LineStamp) = default;
};

/// A document version. Copying it is O(1) (shared chunks); editing it
/// returns a new version and leaves this one intact.
class Document {
  public:
    Document();
    /// Split `text` into lines and lex it (the whole file once, at load, a big
    /// one in pieces side by side). `external`: as with_external_syntax, and
    /// nothing is lexed.
    [[nodiscard]] static Document from(std::string_view text, Lang lang, bool external = false);
    /// ... of a text it then holds on to, and doesn't copy.
    [[nodiscard]] static Document from(std::shared_ptr<const std::string> text, Lang lang, bool external = false);
    /// The next version of this one, read from `text` whole: after thousands of
    /// changes, cheaper than each of them. A line that is as it was is the same
    /// line; one that changed keeps its id and, where the colours are Lisp's, its
    /// colours around the change till Lisp answers.
    [[nodiscard]] Document reread(std::string_view text) const;

    [[nodiscard]] int line_count() const noexcept { return count_; }
    /// Which document this is (every version of it shares the id; another
    /// buffer's never does). With a line's stamp it names that line's
    /// content uniquely: what a renderer caches a row under.
    [[nodiscard]] std::uint64_t id() const noexcept { return uid_; }
    [[nodiscard]] std::string_view line(int i) const noexcept;
    [[nodiscard]] LineStamp stamp(int i) const noexcept;
    [[nodiscard]] Lang lang() const noexcept { return lang_; }
    /// The syntax runs of line `i` (sorted, non-overlapping; plain text is
    /// not listed). Valid until the document is edited.
    [[nodiscard]] std::span<const SyntaxSpan> syntax(int i) const noexcept;

    /// Every line, joined with '\n' (saving, the clipboard, tests).
    [[nodiscard]] std::string text() const;
    /// The lines as strings: the shape core/edit's TextEdit works on.
    [[nodiscard]] std::vector<std::string> lines() const;
    /// f(text) for every line, in order: asking for each by its number looks for it each time.
    template <class F>
    void each_line(F&& f) const {
        walk_lines([](void* g, std::string_view s) { (*static_cast<std::remove_reference_t<F>*>(g))(s); }, &f);
    }

    /// Apply `e` (from replace_range / delete_*): lines [e.first, e.first +
    /// e.removed] are replaced by e.lines (added + 1 of them). Relexes from e.first until
    /// the carried state settles, but no further than line `lex_through`
    /// (the last line on screen): what lies beyond is left stale, marked, and
    /// finished by lex_more() in idle time. jit-lock's idea, without its
    /// flash: everything visible is always right. Returns the new version;
    /// `relexed`, if given, is how many lines the lexer touched.
    [[nodiscard]] Document apply(const TextEdit& e, int* relexed = nullptr, int lex_through = 1 << 30) const;

    /// Lines from here down may carry stale syntax (an edit's relex stopped
    /// at the screen's edge); nullopt when everything is current.
    [[nodiscard]] std::optional<int> stale_from() const noexcept { return stale_from_; }
    /// Relex up to `budget` stale lines (idle work). Returns the new version
    /// (versions of relexed lines bumped, so a renderer redraws them).
    [[nodiscard]] Document lex_more(int budget) const;

    /// Coloured from outside from now on (Emacs's font-lock): edits stop
    /// relexing; changed lines keep no runs until with_syntax sets them.
    /// The language stays (it says what the file is).
    [[nodiscard]] Document with_external_syntax() const;
    [[nodiscard]] bool external_syntax() const noexcept { return external_; }
    /// Lines [first, first + spans.size()) get these runs (sorted, byte
    /// offsets); lines whose runs differ get a new version.
    [[nodiscard]] Document with_syntax(int first, std::vector<std::vector<SyntaxSpan>> spans) const;
    /// What the lexer makes of lines [first, first + n), read from a little above
    /// them: colours to show until those from outside come.
    [[nodiscard]] std::vector<std::vector<SyntaxSpan>> lexed(int first, int n) const;
    /// The same lines, lexed here, with `over` drawn over what the lexer made of them (a language
    /// server's semantic tokens over a language with no mode of its own): where a run of `over`
    /// names no kind, the lexer's kind shows through its style.
    [[nodiscard]] Document with_syntax_over(int first, std::vector<std::vector<SyntaxSpan>> over) const;

    /// Same text, versions and ids? (Versions share structure, so this is
    /// usually a pointer compare.)
    [[nodiscard]] bool same(const Document& o) const noexcept;

  private:
    void walk_lines(void (*f)(void*, std::string_view), void* g) const;
    struct Line;
    struct Block;
    void read(std::string_view text, const Document& had);
    void read_new(std::shared_ptr<const std::string> whole);
    struct Chunk;
    struct Group;
    static constexpr int kChunk = 64;   // lines per chunk
    static constexpr int kGroup = 64;   // chunks per group: an edit copies one chunk, one group, the root
    using ChunkPtr = std::shared_ptr<const Chunk>;
    using GroupPtr = std::shared_ptr<const Group>;

    /// Where line i lives: its group, chunk within the group, index within the chunk.
    struct Where { std::size_t group = 0, chunk = 0, index = 0; int group_start = 0, chunk_start = 0; };
    [[nodiscard]] Where find(int i) const noexcept;
    [[nodiscard]] const std::shared_ptr<const Line>& held(int i) const noexcept;
    [[nodiscard]] const Line& at(int i) const noexcept;
    void set_groups(std::vector<GroupPtr> groups);
    void set_chunks(const std::vector<ChunkPtr>& chunks);

    // root: groups and the first line of each (both small: ~n/4096 entries)
    std::shared_ptr<const std::vector<GroupPtr>> groups_;
    std::shared_ptr<const std::vector<int>>      group_starts_;
    int                                          count_ = 0;
    Lang                                         lang_ = Lang::plain;
    std::uint32_t                                next_id_ = 1;
    std::uint64_t                                uid_ = 0;
    std::optional<int>                           stale_from_;
    bool                                         external_ = false;

    /// Replace old lines [first, next) with `lines` (structural splice).
    [[nodiscard]] Document splice(int first, int next, std::vector<std::shared_ptr<const Line>> lines) const;
    /// Relex old lines from `from` while their carried state differs from
    /// `carry`, at most through `limit`; returns the relexed copies, advances
    /// `carry`, and sets `next` to the first line not relexed.
    struct Carry;
    [[nodiscard]] std::vector<std::shared_ptr<const Line>> relex_tail(int from, int limit, Carry& carry, int& next) const;
};

/// The language a file name suggests (whole name first: CMakeLists.txt).
[[nodiscard]] Lang lang_for(std::string_view file_name) noexcept;
/// The language called NAME: a mode's id ("kotlin", "typescriptreact"), what
/// follows ``` in Markdown ("python", "c++", "sh"), or a file ending.
[[nodiscard]] Lang lang_named(std::string_view name) noexcept;
/// The colours of one line on its own, as if nothing was open above it.
[[nodiscard]] std::vector<SyntaxSpan> colours_of(Lang l, std::string_view line);
/// What `l` is called ("kotlin", "cpp"; "code-slash" for a language with no
/// table of its own); empty for plain text.
[[nodiscard]] std::string_view lang_id(Lang l) noexcept;

/// What a language of the rest (more_languages.inc) is called, and how it writes a comment.
struct LanguageFacts { std::string_view name, id, line, open, close; };
[[nodiscard]] std::optional<LanguageFacts> facts_of(Lang l);
[[nodiscard]] std::vector<LanguageFacts> more_languages();
/// The same of any language the lexer knows (its `name` and `id` too), as `lang_named` finds it by NAME.
[[nodiscard]] std::optional<LanguageFacts> facts_named(std::string_view name);
/// The Emacs mode for a file by a name that mode isn't told of ("bashrc": "sh-mode"); empty: none is known.
[[nodiscard]] std::string_view mode_of_file(std::string_view name);

}  // namespace eemacs::core
