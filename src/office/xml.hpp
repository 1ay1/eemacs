#pragma once
// eemacs::office — XML as programs really write it: read piece by piece
// (Reader), or as a tree (Tree). It never fails: what is broken is passed over.
// Names are asked for without their prefix, which every program picks its own way.

#include <cstdint>
#include <deque>
#include <string>
#include <string_view>

namespace eemacs::office::xml {

/// &amp; and the like as what they stand for.
[[nodiscard]] std::string decode(std::string_view raw);
void put(std::string& out, char32_t c);   // as UTF-8
[[nodiscard]] std::string_view local(std::string_view name);
/// An attribute of a tag: by its whole name ("r:id"), or without a prefix.
[[nodiscard]] std::string attribute(std::string_view attrs, std::string_view name, bool* there = nullptr);

class Reader {
  public:
    enum class Kind : std::uint8_t { open, close, text, end };
    explicit Reader(std::string_view s) : s_(s) {}
    Kind next();   // <a/> is an open and a close

    std::string_view name, attrs, text;   // `text` as it is written: decode() it, unless `verbatim`
    bool             verbatim = false;
    [[nodiscard]] bool is(std::string_view n) const { return local(name) == n; }
    [[nodiscard]] std::string at(std::string_view a) const { return attribute(attrs, a); }
    [[nodiscard]] std::size_t place() const { return i_; }
    void skip(std::size_t to) { i_ = to; }

  private:
    std::string_view s_;
    std::size_t      i_ = 0;
    bool             closing_ = false;
};

struct Node {
    std::string_view name, attrs, raw;   // a text has no name
    const Node*      first = nullptr;
    const Node*      next = nullptr;
    bool             verbatim = false;

    [[nodiscard]] bool is(std::string_view n) const { return !name.empty() && local(name) == n; }
    [[nodiscard]] std::string at(std::string_view a) const { return attribute(attrs, a); }
    [[nodiscard]] bool has(std::string_view a) const { bool is = false; static_cast<void>(attribute(attrs, a, &is)); return is; }
    /// The first of its children of that name; and of theirs, down a path "pPr/pStyle".
    [[nodiscard]] const Node* child(std::string_view path) const;
    /// child(path)'s attribute, "" without one.
    [[nodiscard]] std::string value(std::string_view path, std::string_view a = "val") const;
    [[nodiscard]] std::string own_text() const { return verbatim ? std::string(raw) : decode(raw); }
    [[nodiscard]] std::string all_text() const;   // every word in it
    /// The first of that name anywhere under it.
    [[nodiscard]] const Node* deep(std::string_view n) const;

    struct Iterator {
        const Node* at;
        const Node& operator*() const { return *at; }
        Iterator& operator++() { at = at->next; return *this; }
        bool operator!=(const Iterator& o) const { return at != o.at; }
    };
    [[nodiscard]] Iterator begin() const { return {first}; }
    [[nodiscard]] Iterator end() const { return {nullptr}; }
};

class Tree {
  public:
    static constexpr int         kDeepest = 200;          // what is nested deeper is left out
    static constexpr std::size_t kMostNodes = 12'000'000;

    explicit Tree(std::string text, bool html = false);
    Tree(const Tree&) = delete;
    Tree& operator=(const Tree&) = delete;
    /// It has the file's outermost elements.
    [[nodiscard]] const Node& root() const { return nodes_.front(); }

  private:
    std::string      text_;
    std::deque<Node> nodes_;
};

/// `s` in UTF-8, whatever its first bytes or its <?xml encoding="..."?> say it is in.
[[nodiscard]] std::string utf8(std::string s, bool xml = true);
/// `s`, in the character set of that name ("windows-1251"), in UTF-8.
[[nodiscard]] std::string from_charset(std::string_view s, const std::string& charset);

} // namespace eemacs::office::xml
