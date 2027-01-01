// eemacs::core — Sheet and SheetView: CSV and TSV as tables.

#include <eemacs/core/sheet.hpp>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <random>
#include <string>


using namespace eemacs::core;

namespace {

int g_checks = 0, g_failed = 0;
void check(bool ok, const char* what, int line) {
    ++g_checks;
    if (ok) return;
    ++g_failed;
    std::printf("line %d: %s\n", line, what);
}
#define CHECK(x) check((x), #x, __LINE__)

void numbers() {
    CHECK(cell_number("12") == 12.0);
    CHECK(cell_number(" -3.5 ") == -3.5);
    CHECK(cell_number("1,204.50") == 1204.5);
    CHECK(cell_number("$9") == 9.0);
    CHECK(cell_number("-$9.25") == -9.25);
    CHECK(cell_number("(120)") == -120.0);
    CHECK(cell_number("12%") == 12.0);
    CHECK(cell_number("1e3") == 1000.0);
    CHECK(cell_number("\"7\"") == 7.0);
    CHECK(cell_number(".5") == 0.5);
    for (const char* s : {"", "-", "1,2", "12,34", "1.2.3", "12a", "2024-01-05", "10:30", "e3", "1e", ".", "1,,000"}) CHECK(!cell_number(s));
    CHECK(said_number(1204.5) == "1,204.5");
    CHECK(said_number(-1234567) == "-1,234,567");
    CHECK(said_number(0) == "0");
    CHECK(said_number(0.25) == "0.25");
    CHECK(said_number(-0.001) == "-0.001");
    CHECK(said_number(999) == "999");
    CHECK(said_number(-999.5) == "-999.5");
}

void reading() {
    const auto s = Sheet::read("name,city,price\nAda,\"London, UK\",12.50\nBob,\"a \"\"b\"\"\",9\n\nEve,\"two\nlines\",1000\n");
    CHECK(s->rows() == 3 && s->columns() == 3 && s->header() && s->separator() == ',');
    CHECK(s->column(1).name == "city" && !s->column(1).number && s->column(2).number);
    CHECK(s->cell(0, 1) == "London, UK");
    CHECK(s->cell(1, 1) == "a \"b\"");
    CHECK(s->cell(2, 1) == "two\nlines");
    CHECK(s->cell(2, 2) == "1000");
    CHECK(s->cell(0, 9).empty() && s->cell(9, 0).empty());
    CHECK(s->line(0) == 1 && s->line(1) == 2 && s->line(2) == 4);
    const auto told = Sheet::read("sep=;\nname,x;2024\n1,5;2\n");
    CHECK(told->rows() == 1 && told->columns() == 2 && told->header() && told->separator() == ';' && told->cell(0, 0) == "1,5" && told->line(0) == 2);
    CHECK(told->column(1).name == "2024" && Sheet::read("sep=,\n")->rows() == 0 && Sheet::read("sep=")->rows() == 1);
    CHECK(s->row_at(1) == 0 && s->row_at(4) == 2 && s->row_at(5) == 2 && s->row_at(0) == 0);
    const auto p = s->place(0, 2);
    CHECK(p.there && p.line == 1 && p.col == 17 && p.length == 5);
    CHECK(!s->place(0, 7).there);

    CHECK(Sheet::read("a;b;c\n1;2;3\n")->separator() == ';');
    CHECK(Sheet::read("a\tb,c\n1\t2,3\n4\t5,6")->columns() >= 2);
    CHECK(Sheet::read("a|b\n1|2\n")->separator() == '|');
    const auto bare = Sheet::read("1,2\n3,4\n");
    CHECK(!bare->header() && bare->rows() == 2 && bare->column(0).name == "Column 1");
    const auto odd = Sheet::read("a,b\n1\n1,2,3\n");   // rows as long as they like
    CHECK(odd->columns() == 3 && odd->cell(0, 1).empty() && odd->cell(1, 2) == "3" && odd->column(2).name == "Column 3");
    const auto dos = Sheet::read("a,b\r\nx,y\r\n");
    CHECK(dos->rows() == 1 && dos->cell(0, 1) == "y" && dos->column(1).name == "b");
    CHECK(Sheet::read("\xEF\xBB\xBF" "a,b\nx,y\n")->column(0).name == "a");
    const auto inches = Sheet::read("size,what\n5\" ,pipe\n6\",nail\n");   // a quote that opens nothing
    CHECK(inches->rows() == 2 && inches->cell(1, 1) == "nail");
    const auto open = Sheet::read("a,b\n\"never closed,1\nx,2\n");
    CHECK(open->rows() == 2 && open->cell(1, 0) == "x");
    CHECK(Sheet::read("")->rows() <= 0 && Sheet::read("")->columns() == 0);
    CHECK(Sheet::read("\n\n")->columns() == 0);
    const auto zip = Sheet::read("zip,n\n00123,1\n04500,2\n");
    CHECK(!zip->column(0).number && zip->column(1).number);
    const auto wide = Sheet::read("k\n" + std::string("\xE4\xBD\xA0\xE5\xA5\xBD\xE4\xBD\xA0\xE5\xA5\xBD") + "\n");
    CHECK(wide->column(0).width == 8);
}

void sorting() {
    const auto s = Sheet::read("n,w\n10,pear\n9,Apple\n,zoo\n-1,apple\nx,\n9,fig\n");
    CHECK(s->sorted(0, false) == (std::vector<std::uint32_t>{3, 1, 5, 0, 4, 2}) || !s->column(0).number);
    const auto t = Sheet::read("n,w\n10,pear\n9,Apple\n,zoo\n-1,apple\n9,fig\n");
    CHECK(t->sorted(0, false) == (std::vector<std::uint32_t>{3, 1, 4, 0, 2}));
    CHECK(t->sorted(0, true) == (std::vector<std::uint32_t>{0, 1, 4, 3, 2}));   // the empty one last again
    CHECK(t->sorted(1, false) == (std::vector<std::uint32_t>{1, 3, 4, 0, 2}));
    const auto long_ = Sheet::read("w\nabcdefghz\nABCDEFGHa\nabcdefgh\n");
    CHECK(long_->sorted(0, false) == (std::vector<std::uint32_t>{2, 1, 0}));
    const auto a = t->about(0);
    CHECK(a.numbers == 4 && a.empty == 1 && a.sum == 27 && a.least == -1 && a.most == 10);
    CHECK(t->about(1).different == 5);
}

void view() {
    SheetView v;
    const auto doc = [](std::string_view t) { return Document::from(t, Lang::plain); };
    v.show(doc("n,w\n3,c\n1,a\n2,b\n"), "x.csv", nullptr);
    CHECK(v.sheet() && v.sheet()->rows() == 3 && v.record(0) == 0);
    v.sort(0);
    CHECK(v.record(0) == 1 && v.record(2) == 0 && v.sorted_by() == 0 && !v.sorted_down());
    v.sort(0);
    CHECK(v.record(0) == 0 && v.sorted_down());
    CHECK(v.said() == "3" && v.take_reveal() && !v.take_reveal());
    v.pick_line(2, "A");
    CHECK(v.record(v.row()) == 1 && v.col() == 1);
    v.sort(0);
    CHECK(v.sorted_by() == -1 && v.record(0) == 0);
    v.move(SheetView::Move::last, 1);
    v.move(SheetView::Move::end, 1);
    CHECK(v.row() == 2 && v.col() == 1 && v.said() == "b");
    v.move(SheetView::Move::page_up, 100);
    CHECK(v.row() == 0);
    v.pick(0, 0);
    CHECK(v.summed() == "Row 1 of 3  ·  Sum 6  ·  Average 2  ·  1 to 3");
    v.extend(1, 1);
    CHECK(v.summed() == "4 cells  ·  Sum 4  ·  Average 2  ·  1 to 3");
    CHECK(v.copied() == "3\tc\n1\ta\n");
    v.move(SheetView::Move::down, 1);
    CHECK(v.chosen().one() && v.copied() == "b" && v.sheet()->lines(0) == 1);
    v.pick(2, 1);
    v.show(doc("n,w\n3,c\n"), "x.csv", nullptr);   // the text got shorter under it
    CHECK(v.row() == 0 && v.said() == "c");
    v.show(doc(""), "x.csv", nullptr);
    CHECK(v.said().empty() && v.summed().empty());
    v.move(SheetView::Move::down, 1);

    // a large one comes from another thread
    std::string big = "id,name\n";
    for (int i = 0; i < 60000; ++i) big += std::to_string((i * 7919) % 60000) + ",name " + std::to_string(i) + "\n";
    std::mutex mu;
    std::condition_variable cv;
    int came = 0;
    const auto wake = [&] { { std::lock_guard lk(mu); ++came; } cv.notify_all(); };
    const Document d = doc(big);
    SheetView b;
    const auto until = [&](auto&& done) {
        std::unique_lock lk(mu);
        const auto by = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        for (;;) {
            lk.unlock();
            b.show(d, "big.csv", wake);
            const bool ok = done();
            lk.lock();
            if (ok) return true;
            const int had = came;
            if (!cv.wait_until(lk, by, [&] { return came != had; })) return false;
        }
    };
    CHECK(until([&] { return b.sheet() != nullptr; }));
    CHECK(b.sheet() && b.sheet()->rows() == 60000);
    b.sort(0);
    CHECK(until([&] { return b.sheet()->cell(b.record(0), 0) == "0" && b.sheet()->cell(b.record(59999), 0) == "59999"; }));
    CHECK(until([&] { return b.summed().find("Sum 1,799,970,000") != std::string::npos; }));
}

/// Anything at all is read without a crash, and every place in it asked for.
void garbage() {
    std::mt19937 rng(7);
    static constexpr std::string_view kBits[] = {",", "\"", "\n", "\r\n", "\"\"", "a", "12", ";", "\t", "|", "\xE4", "é", " ", "\"x\ny\"", std::string_view("\0", 1)};
    for (int n = 0; n < 4000; ++n) {
        std::string t;
        for (std::size_t k = rng() % 40; k > 0; --k) t += kBits[rng() % std::size(kBits)];
        const auto s = Sheet::read(t);
        for (int r = -1; r <= s->rows(); ++r)
            for (int c = -1; c <= s->columns(); ++c) (void)s->cell(r, c), (void)s->place(r, c);
        for (int c = 0; c < s->columns(); ++c) {
            auto o = s->sorted(c, c % 2 == 0);
            std::ranges::sort(o);
            bool all = static_cast<int>(o.size()) == std::max(0, s->rows());
            for (std::size_t i = 0; i < o.size(); ++i) all &= o[i] == i;
            CHECK(all);
            (void)s->about(c);
        }
        for (int l = 0; l < 50; ++l) (void)s->row_at(l);
    }
}

/// `--time`: how long a large one takes (not a test).
void timed() {
    std::string big = "id,name,city,price,when\n";
    std::mt19937 rng(3);
    for (int i = 0; i < 1'000'000; ++i)
        big += std::to_string(rng() % 1000000) + ",name " + std::to_string(rng() % 100000) + ",\"City, " + std::to_string(rng() % 500) + "\"," + std::to_string(rng() % 10000) + "." + std::to_string(rng() % 100) + ",2024-01-02\n";
    const auto ms = [](auto&& f) {
        const auto t = std::chrono::steady_clock::now();
        f();
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    };
    std::shared_ptr<const Sheet> s;
    const double size = static_cast<double>(big.size()) / 1e6;
    std::printf("%.0f MB: read %.0f ms", size, ms([&] { s = Sheet::read(std::move(big)); }));
    std::printf(", sort numbers %.0f ms", ms([&] { (void)s->sorted(0, false); }));
    std::printf(", sort words %.0f ms", ms([&] { (void)s->sorted(1, false); }));
    std::printf(", add up %.0f ms", ms([&] { (void)s->about(3); }));
    std::vector<std::string_view> c;
    std::printf(", 60 rows cut %.3f ms\n", ms([&] { for (int r = 500000; r < 500060; ++r) s->cells(r, c); }));
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string_view(argv[1]) == "--time") { timed(); return 0; }
    numbers();
    reading();
    sorting();
    view();
    garbage();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
