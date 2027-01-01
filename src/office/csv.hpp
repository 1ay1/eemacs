#pragma once
// eemacs::office — a table as it is written down for the table view.

#include <string>
#include <string_view>
#include <utility>

namespace eemacs::office {

/// Cells, a row at a time. Empty rows at the start and end, and empty cells after the last of a row, are left out.
class Csv {
  public:
    void cell(int column, std::string_view s) {
        if (s.empty() || column < column_ || full()) return;
        if (any_) for (; waiting_ > 0; --waiting_) out_ += "\"\"\n";   // (an empty line would be no row)
        waiting_ = 0, any_ = true, row_ = true;
        out_.append(static_cast<std::size_t>(column - column_), ',');
        column_ = column;
        if (s.find_first_of(",\"\n\r") == s.npos && s.front() != ' ' && s.back() != ' ') { out_ += s; return; }
        out_ += '"';
        for (const char c : s) { if (c == '"') out_ += '"'; if (c != '\r') out_ += c; }
        out_ += '"';
    }
    void row() {
        if (row_) out_ += '\n'; else ++waiting_;
        row_ = false, column_ = 0;
    }
    void rows(int n) { waiting_ += n; }
    [[nodiscard]] bool full() const { return out_.size() > kMost; }
    [[nodiscard]] std::string take() { return std::move(out_); }

  private:
    static constexpr std::size_t kMost = 400u << 20;
    std::string out_;
    int  column_ = 0, waiting_ = 0;
    bool any_ = false, row_ = false;
};

} // namespace eemacs::office
