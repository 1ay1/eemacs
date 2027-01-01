// eemacs::office on databases: tables and rows, a log beside one, what is written to be a trap, and nothing ever written.

#include "office_test.hpp"

#include <eemacs/office/office.hpp>

#include <algorithm>
#include <cstdio>
#include <iterator>

#include <dlfcn.h>

using namespace eemacs::office;

namespace {

int failures = 0;
void check(bool ok, const char* what, int line) { if (!ok) ++failures, std::printf("line %d: %s\n", line, what); }
void equal(const std::string& got, const std::string& want, int line) { if (got != want) ++failures, std::printf("line %d: got\n%s\nnot\n%s\n", line, got.c_str(), want.c_str()); }
#define CHECK(x) check((x), #x, __LINE__)
#define CHECK_EQ(a, b) equal((a), (b), __LINE__)

/// The system's library, to make them with.
struct Maker {
    using Exec = int (*)(void*, const char*, int (*)(void*, int, char**, char**), void*, char**);
    void* lib = nullptr;
    void* db = nullptr;
    Exec  exec = nullptr;
    explicit Maker(const std::string& file) {
        for (const char* n : {"libsqlite3.so.0", "libsqlite3.so", "libsqlite3.dylib"}) if (lib == nullptr) lib = ::dlopen(n, RTLD_NOW);
        if (lib == nullptr) return;
        exec = reinterpret_cast<Exec>(::dlsym(lib, "sqlite3_exec"));
        reinterpret_cast<int (*)(const char*, void**)>(::dlsym(lib, "sqlite3_open"))(file.c_str(), &db);
    }
    ~Maker() { if (db != nullptr) reinterpret_cast<int (*)(void*)>(::dlsym(lib, "sqlite3_close"))(db); }
    Maker(const Maker&) = delete;
    Maker& operator=(const Maker&) = delete;
    [[nodiscard]] bool there() const { return db != nullptr && exec != nullptr; }
    void operator()(const char* sql) const { CHECK(exec(db, sql, nullptr, nullptr, nullptr) == 0); }
};

std::string read(const std::string& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
std::string trouble(const auto& f) {
    try { (void)f(); } catch (const Trouble& e) { return e.what(); }
    return "";
}

void database_tables_and_rows() {
    const office_test::Folder d;
    const auto file = (d.at / "gar#den %3f?mode=rw.db").string();
    {
        const Maker m(file);
        if (!m.there()) return;
        m("create table plants(id integer primary key, name text, height real, photo blob);"
          "insert into plants values(1,'Rose, red',1.5,x'00ff'),(2,'Ivy \"old\"',null,null),(3,'100% a_b',-2,null);"
          "create table \"odd \"\"name\"\"; drop\"(a, \"b c\" int); create table 'it''s'(x primary key) without rowid;"
          "create view tall as select name from plants where height > 1; create table empty(first, second);");
    }
    const auto before = read(file);
    const auto t = tables(file);
    CHECK_EQ(t, "\nt\t0\tempty\tfirst, second\nt\t0\tit's\tx (key)\nt\t0\todd \"name\"; drop\ta, b c int\n"
                "t\t3\tplants\tid integer (key), name text, height real, photo blob\nv\t?\ttall\tname text\n");
    CHECK_EQ(table_rows(file, 3, 0, 100, ""), "sep=,\nid,name,height,photo\n1,\"Rose, red\",1.5,(2 bytes of data)\n2,\"Ivy \"\"old\"\"\"\n3,100% a_b,-2.0\n");
    CHECK_EQ(table_rows(file, 3, 1, 1, ""), "sep=,\nid,name,height,photo\n2,\"Ivy \"\"old\"\"\"\n");
    CHECK_EQ(table_rows(file, 3, 0, 100, "0% A_"), "sep=,\nid,name,height,photo\n3,100% a_b,-2.0\n");
    CHECK_EQ(table_rows(file, 3, 0, 100, "' or 1=1 --"), "sep=,\nid,name,height,photo\n");
    CHECK_EQ(table_rows(file, 0, 0, 100, ""), "sep=,\nfirst,second\n");
    CHECK_EQ(table_rows(file, 4, 0, 100, ""), "sep=,\nname\n\"Rose, red\"\n");
    CHECK(!trouble([&] { return table_rows(file, 5, 0, 1, ""); }).empty());
    CHECK(read(file) == before);
    CHECK(std::distance(std::filesystem::directory_iterator(d.at), {}) == 1);
}

void database_with_a_log_beside_it() {
    const office_test::Folder d;
    const auto file = (d.at / "live.db").string(), alone = (d.at / "alone.db").string();
    const Maker m(file);
    if (!m.there()) return;
    m("pragma journal_mode=wal; create table a(x); insert into a values(1); pragma wal_checkpoint(truncate); insert into a values(2);");
    const auto db = read(file), wal = read(file + "-wal"), shm = read(file + "-shm");
    CHECK(!wal.empty() && !shm.empty());
    // what is only in the log is read, and none of the three changes (copies: within one process the library shares the index)
    const auto copy = (d.at / "copy.db").string();
    for (const char* with : {"", "-wal", "-shm"}) std::filesystem::copy_file(file + with, copy + with);
    CHECK_EQ(tables(copy), "\nt\t2\ta\tx\n");
    CHECK(read(copy) == db && read(copy + "-wal") == wal && read(copy + "-shm") == shm);
    CHECK_EQ(tables(file), "\nt\t2\ta\tx\n");
    CHECK_EQ(table_rows(file, 0, 0, 9, ""), "sep=,\nx\n1\n2\n");
    CHECK(read(file) == db && read(file + "-wal") == wal);
    // a copy with its log and no index: what isn't shown is said, and no index is made
    std::filesystem::copy_file(file, alone);
    std::filesystem::copy_file(file + "-wal", alone + "-wal");
    CHECK(tables(alone).starts_with("Its newest changes are still in the file beside it (-wal), and aren't shown.\nt\t1\ta"));
    CHECK(!std::filesystem::exists(alone + "-shm"));
    CHECK(read(alone) == db && read(alone + "-wal") == wal);
    // it closed cleanly, and kept to that kind
    std::filesystem::remove(alone + "-wal");
    CHECK_EQ(tables(alone), "\nt\t1\ta\tx\n");
    CHECK(!std::filesystem::exists(alone + "-wal") && !std::filesystem::exists(alone + "-shm"));
    // and one that a program holds for itself
    m("begin exclusive; insert into a values(3);");
    CHECK(tables(file).contains("t\t"));
    m("rollback;");
}

void database_damaged_and_hostile() {
    const office_test::Folder d;
    CHECK(!trouble([&] { return tables(d.file("no.db", "just words")); }).empty());
    CHECK(!trouble([&] { return tables(d.file("nothing.db", "")); }).empty());
    CHECK(!trouble([&] { return tables(d.file("cut.db", std::string("SQLite format 3\0", 16) + std::string(200, 'x'))); }).empty());
    const auto file = (d.at / "a.db").string();
    {
        const Maker m(file);
        if (!m.there()) return;
        m("create table a(x, y); with recursive n(i) as (select 1 union all select i + 1 from n where i < 3000) insert into a select i, hex(i) from n;"
          "create view forever as with recursive n(i) as (select 1 union all select i + 1 from n) select i from n where i < 0;"
          "create view big as select zeroblob(900000000) as z, printf('%.60000c', 'x') as long;"
          "create table 'tab\tand\nline'(\"c\nd\");");
    }
    const auto whole = read(file);
    CHECK(tables(file).contains("\ttab and line\tc d\n"));
    CHECK(!trouble([&] { return table_rows(file, 2, 0, 1, ""); }).empty());   // too large a value: said, not made
    CHECK(std::ranges::count(table_rows(file, 0, 2990, 1000, ""), '\n') == 12);
    // bytes turned over, and cut anywhere: a sentence or what is left, never the end of the process
    std::uint32_t r = 7;
    for (int k = 0; k < 150; ++k) {
        auto s = whole;
        for (int i = 0; i < 20; ++i) r = r * 1664525 + 1013904223, s[100 + r % (k % 2 == 0 ? 3900 : s.size() - 100)] = static_cast<char>(r >> 24);
        if (k % 5 == 0) s.resize(r % s.size());
        const auto bad = d.file("bad.db", s);
        (void)trouble([&] { return tables(bad); });
        (void)trouble([&] { return table_rows(bad, 0, 0, 5000, k % 3 == 0 ? "7" : ""); });
    }
}

} // namespace

int main() {
    database_tables_and_rows();
    database_with_a_log_beside_it();
    database_damaged_and_hostile();
    std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
