// eemacs::office — SQLite databases, by the system's library, and never written:
// opened read-only, and what lies beside it (a log of the newest changes, and
// that log's index) is read where it can be, and neither made nor changed.

#include "csv.hpp"
#include "library.hpp"
#include "words.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

#include <unistd.h>

struct sqlite3;   // (the library's own names)
struct sqlite3_stmt;

namespace eemacs::office {

namespace {

constexpr int kRow = 100, kDone = 101, kInterrupted = 9, kReadOnly = 1, kUri = 0x40, kBlob = 4, kNull = 5;

struct System {
    int (*open)(const char*, ::sqlite3**, int, const char*) = nullptr;
    int (*close)(::sqlite3*) = nullptr;
    int (*limit)(::sqlite3*, int, int) = nullptr;
    int (*config)(::sqlite3*, int, ...) = nullptr;
    int (*prepare)(::sqlite3*, const char*, int, ::sqlite3_stmt**, const char**) = nullptr;
    int (*step)(::sqlite3_stmt*) = nullptr;
    int (*finalize)(::sqlite3_stmt*) = nullptr;
    int (*columns)(::sqlite3_stmt*) = nullptr;
    const char* (*column_name)(::sqlite3_stmt*, int) = nullptr;
    int (*type)(::sqlite3_stmt*, int) = nullptr;
    int (*size)(::sqlite3_stmt*, int) = nullptr;
    const unsigned char* (*value)(::sqlite3_stmt*, int) = nullptr;
    const char* (*error)(::sqlite3*) = nullptr;
    void (*interrupt)(::sqlite3*) = nullptr;
    int (*bind)(::sqlite3_stmt*, int, const char*, int, void (*)(void*)) = nullptr;
    bool there = false;

    System() {
        const Library l{"libsqlite3.so.0", "libsqlite3.so", "libsqlite3.dylib"};
        there = l.find(open, "sqlite3_open_v2") && l.find(close, "sqlite3_close") && l.find(prepare, "sqlite3_prepare_v2") && l.find(step, "sqlite3_step") && l.find(finalize, "sqlite3_finalize")
             && l.find(columns, "sqlite3_column_count") && l.find(column_name, "sqlite3_column_name") && l.find(type, "sqlite3_column_type") && l.find(size, "sqlite3_column_bytes")
             && l.find(value, "sqlite3_column_text") && l.find(error, "sqlite3_errmsg") && l.find(bind, "sqlite3_bind_text") && l.find(interrupt, "sqlite3_interrupt");
        (void)l.find(limit, "sqlite3_limit"), (void)l.find(config, "sqlite3_db_config");
    }
};
[[nodiscard]] const System& sys() {
    static const System s;
    return s;
}

/// A file's name as SQLite's kind of address.
[[nodiscard]] std::string address_of(const std::string& file) {
    std::string out = "file:";
    for (const char ch : file) {
        const auto c = static_cast<unsigned char>(ch);
        if (std::isalnum(c) || c == '/' || c == '-' || c == '_' || c == '.') out += ch;
        else { char s[8]; std::snprintf(s, sizeof s, "%%%02X", c); out += s; }
    }
    return out;
}
[[nodiscard]] std::string named(std::string_view name) {   // as SQL writes it
    std::string out = "\"";
    for (const char c : name) { if (c == '"') out += '"'; out += c; }
    return out + '"';
}

class Base {
  public:
    explicit Base(const std::string& file) {
        bool log = false;   // it is of the kind that keeps its newest changes in a file beside it
        {
            const File f(file);
            const auto t = text(f.all());
            if (!t.starts_with("SQLite format 3") || t.size() < 100) throw Trouble("This isn't an SQLite database, or it is locked with a password.");
            log = t[18] == 2 || t[19] == 2;
        }
        if (!sys().there) throw Trouble("Databases need a library this system doesn't have. Install SQLite to look into them.");
        const auto there = [&](const char* with) { return ::access((file + with).c_str(), F_OK) == 0; };
        const auto uri = address_of(file);
        // Only with both files there does the library read the log without making one of them; it is told to leave the
        // index as it is. Else, or when another program holds the database, it is read as a file that never changes.
        if (log ? there("-wal") && there("-shm") : true) if (open(uri + "?mode=ro&readonly_shm=1")) return;
        if (!open(uri + "?mode=ro&immutable=1")) throw Trouble("This database can't be read: it is damaged, or it is locked with a password.");
        std::error_code ec;
        if (const auto size = std::filesystem::file_size(file + "-wal", ec); !ec && size > 0) waiting_ = "Its newest changes are still in the file beside it (-wal), and aren't shown.";
        else if (there("-journal")) waiting_ = "A program was writing to it, so its newest changes may be shown by halves.";
    }
    [[nodiscard]] ::sqlite3* db() const { return db_.get(); }
    /// What of it isn't read, if so.
    [[nodiscard]] std::string_view waiting() const { return waiting_; }

  private:
    [[nodiscard]] bool open(const std::string& uri);
    struct Close { void operator()(::sqlite3* db) const { sys().close(db); } };
    std::unique_ptr<::sqlite3, Close> db_;   // (closed too when the constructor throws)
    std::string_view                  waiting_;
};

class Statement {
  public:
    Statement(const Base& b, const std::string& sql) : b_(b) {
        if (const int r = sys().prepare(b.db(), sql.c_str(), static_cast<int>(sql.size()), &s_, nullptr); r != 0 || s_ == nullptr) trouble(r);
    }
    ~Statement() { sys().finalize(s_); }
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;
    void bind(int i, const std::string& v) { if (const int r = sys().bind(s_, i, v.c_str(), static_cast<int>(v.size()), nullptr); r != 0) trouble(r); }   // (v outlasts this)
    [[nodiscard]] bool next() {
        const int r = sys().step(s_);
        if (r != kRow && r != kDone) trouble(r);
        return r == kRow;
    }
    [[nodiscard]] int columns() const { return sys().columns(s_); }
    [[nodiscard]] std::string name(int i) const { const char* n = sys().column_name(s_, i); return n == nullptr ? "" : n; }
    [[nodiscard]] int type(int i) const { return sys().type(s_, i); }
    [[nodiscard]] int size(int i) const { return sys().size(s_, i); }
    [[nodiscard]] std::string_view value(int i) const {
        const auto* v = sys().value(s_, i);
        return v == nullptr ? std::string_view{} : std::string_view(reinterpret_cast<const char*>(v), static_cast<std::size_t>(sys().size(s_, i)));
    }

  private:
    [[noreturn]] void trouble(int r) const {
        if (r == kInterrupted) throw Trouble("This takes too long to read.");
        const char* e = sys().error(b_.db());
        throw Trouble("This can't be read from the database: " + std::string(e == nullptr ? "it is damaged" : e) + ".");
    }
    const Base&     b_;
    ::sqlite3_stmt* s_ = nullptr;
};

bool Base::open(const std::string& uri) {
    ::sqlite3* db = nullptr;
    const int  r = sys().open(uri.c_str(), &db, kReadOnly | kUri, nullptr);
    db_.reset(db);   // (there is one to close even when that failed)
    if (r != 0 || db == nullptr) return false;
    if (sys().limit != nullptr) (void)sys().limit(db, 0, 64 << 20);     // the longest value
    if (sys().config != nullptr) {
        (void)sys().config(db, 1010, 1, nullptr);   // SQLITE_DBCONFIG_DEFENSIVE
        (void)sys().config(db, 1017, 0, nullptr);   // SQLITE_DBCONFIG_TRUSTED_SCHEMA: a view of it can't call what does more than count
    }
    try { Statement s(*this, "select count(*) from sqlite_master"); return s.next(); } catch (const Trouble&) { return false; }
}

/// What is asked while it lives ends after `seconds`. (Counting is one step of the library's, that nothing else ends.)
class Patience {
  public:
    Patience(const Base& b, double seconds)
        : t_([this, &b, seconds](const std::stop_token& stop) {
              std::unique_lock l(m_);
              if (!c_.wait_for(l, stop, std::chrono::duration<double>(seconds), [&] { return stop.stop_requested(); }) && !stop.stop_requested()) over_ = true;
              // (again and again: a question asked after it would not hear of it)
              while (!stop.stop_requested()) { sys().interrupt(b.db()); (void)c_.wait_for(l, stop, std::chrono::milliseconds(50), [] { return false; }); }
          }) {}
    [[nodiscard]] bool over() const { return over_; }

  private:
    std::mutex                  m_;
    std::condition_variable_any c_;
    std::atomic<bool>           over_ = false;
    std::jthread                t_;   // (last: it ends before what it uses)
};

[[nodiscard]] std::string on_one_line(std::string s) {
    for (char& c : s) if (static_cast<unsigned char>(c) < 32) c = ' ';
    return s;
}

} // namespace

std::string tables(const std::string& file) {
    const Base b(file);
    std::string out = std::string(b.waiting()) + "\n";
    struct Table { std::string name, type, sql; };
    std::vector<Table> all;
    {
        Statement s(b, "select name, type, coalesce(sql, '') from sqlite_master where type in ('table', 'view') and name not like 'sqlite~_%' escape '~' order by type, name collate nocase");
        while (s.next() && all.size() < 20'000) all.push_back({std::string(s.value(0)), std::string(s.value(1)), std::string(s.value(2))});
    }
    // counting is reading all of it: what isn't counted by then is told by the number of the last row
    std::optional<Patience> patience(std::in_place, b, 2.0);
    std::vector<std::string> counts;
    for (const auto& t : all) {
        std::string count;
        if (t.type == "table" && !patience->over()) try { Statement s(b, "select count(*) from " + named(t.name)); if (s.next()) count = s.value(0); } catch (const Trouble&) {}
        counts.push_back(count);
    }
    patience.reset();
    patience.emplace(b, 5.0);
    std::size_t n = 0;
    for (const auto& t : all) {
        std::string count = counts[n++], columns;
        if (t.type == "table" && count.empty()) try { Statement s(b, "select max(rowid) from " + named(t.name)); if (s.next() && !s.value(0).empty()) count = "~" + std::string(s.value(0)); } catch (const Trouble&) {}
        try {
            Statement s(b, "select name, type, pk from pragma_table_info(" + [&] { std::string q = "'"; for (const char c : t.name) { if (c == '\'') q += '\''; q += c; } return q + "'"; }() + ")");
            while (s.next()) {
                columns += (columns.empty() ? "" : ", ") + std::string(s.value(0));
                if (!s.value(1).empty()) columns += " " + lower(s.value(1));
                if (s.value(2) != "0") columns += " (key)";
            }
        } catch (const Trouble&) {}
        out += std::string(t.type == "view" ? "v" : "t") + "\t" + (count.empty() ? "?" : count) + "\t" + on_one_line(t.name) + "\t" + on_one_line(columns) + "\n";
    }
    return out;
}

std::string table_rows(const std::string& file, int n, long from, int count, const std::string& what) {
    const Base b(file);
    std::string name;
    {
        Statement s(b, "select name from sqlite_master where type in ('table', 'view') and name not like 'sqlite~_%' escape '~' order by type, name collate nocase limit 1 offset " + std::to_string(std::max(0, n)));
        if (!s.next()) throw Trouble("This table isn't in the database any more.");
        name = s.value(0);
    }
    const Patience patience(b, 40);
    std::string where;
    if (!what.empty()) {
        const Statement all(b, "select * from " + named(name));
        for (int i = 0; i < std::min(all.columns(), 900); ++i) where += (where.empty() ? " where " : " or ") + named(all.name(i)) + " like ?1 escape '~'";
    }
    std::string like = "%";
    for (const char c : what) { if (c == '%' || c == '_' || c == '~') like += '~'; like += c; }
    like += '%';
    Statement s(b, "select * from " + named(name) + where + " limit " + std::to_string(std::clamp(count, 1, 1'000'000)) + " offset " + std::to_string(std::max(0L, from)));
    if (!what.empty()) s.bind(1, like);
    Csv out;
    const int columns = s.columns();
    for (int i = 0; i < columns; ++i) out.cell(i, s.name(i));
    out.row();
    while (!out.full() && s.next()) {
        for (int i = 0; i < columns; ++i) {
            const int type = s.type(i);
            if (type == kNull) continue;
            if (type == kBlob) { out.cell(i, "(" + said_size(static_cast<std::uint64_t>(s.size(i))) + " of data)"); continue; }
            auto v = s.value(i);
            if (v.size() > 20'000) { std::size_t cut = 20'000; while (cut > 0 && (static_cast<unsigned char>(v[cut]) & 0xc0) == 0x80) --cut; out.cell(i, std::string(v.substr(0, cut)) + "…"); }
            else out.cell(i, v);
        }
        out.row();
    }
    return "sep=,\n" + out.take();
}

} // namespace eemacs::office
