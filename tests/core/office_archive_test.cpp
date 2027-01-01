// Archives (src/office/archive.cpp): what is in them, and that nothing taken
// out of one ends up outside the folder it was meant for.

#include "office_test.hpp"

#include <eemacs/office/office.hpp>

#include <cstdio>
#include <cstdlib>
#include <iterator>

using namespace eemacs;
using namespace office_test;
namespace fs = std::filesystem;

namespace {

int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

struct Member { std::string name; char type; std::string data, link; };

std::string tar(const std::vector<Member>& members) {
    std::string out;
    for (const auto& m : members) {
        std::string h(512, '\0');
        const auto put = [&](std::size_t at, const std::string& s) { h.replace(at, s.size(), s); };
        const auto octal = [](std::size_t v) { char s[16]; std::snprintf(s, sizeof s, "%011zo", v); return std::string(s); };
        put(0, m.name), put(100, "0000755"), put(108, "0000000"), put(116, "0000000"), put(124, octal(m.data.size())), put(136, octal(1'700'000'000)), put(148, "        ");
        h[156] = m.type;
        put(157, m.link), put(257, "ustar"), put(263, "00");
        unsigned sum = 0;
        for (const char c : h) sum += static_cast<unsigned char>(c);
        char s[8];
        std::snprintf(s, sizeof s, "%06o", sum);
        put(148, std::string(s) + '\0');
        out += h + m.data;
        out.resize((out.size() + 511) / 512 * 512);
    }
    return out + std::string(1024, '\0');
}
std::string trouble(auto f) {
    try { f(); } catch (const office::Trouble& e) { return e.what(); }
    return {};
}
std::string said(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}

void zips(const Folder& f) {
    const auto file = f.file("a.zip", zip({{"docs/", ""}, {"docs/read me.txt", "hello"}, {"../../evil.txt", "evil"}, {"/etc/abs", "abs"}, {"line\nbreak", "x"}, {"caf\x82", "dos"}}));
    const auto list = office::archive(file);
    CHECK(list.starts_with("\n"));
    CHECK(list.contains("d\t0\t\tdocs\n"));
    CHECK(list.contains("f\t5\t\tdocs/read me.txt\n"));
    CHECK(list.contains("\tevil.txt\n") && !list.contains(".."));
    CHECK(list.contains("\tetc/abs\n"));
    CHECK(list.contains("\tline?break\n"));
    const fs::path one = f.at / "one";
    fs::create_directories(one);
    CHECK(office::extract(file, one.string(), "docs/read me.txt") == (one / "docs/read me.txt").string());
    CHECK(said(one / "docs/read me.txt") == "hello");
    CHECK((fs::status(one / "docs/read me.txt").permissions() & fs::perms::owner_write) == fs::perms::none);
    CHECK(trouble([&] { (void)office::extract(file, one.string(), "not there"); }).contains("isn't in the archive"));
    CHECK(trouble([&] { (void)office::extract(file, one.string(), "../../evil.txt"); }).contains("isn't in the archive"));
    const fs::path all = f.at / "deep/all";
    fs::create_directories(all);
    CHECK(office::extract(file, all.string(), "").starts_with("5 files extracted"));
    CHECK(said(all / "evil.txt") == "evil" && !fs::exists(f.at / "evil.txt"));
    // one file of it is damaged: the others are taken out all the same
    std::string bad = zip({{"good", "good one"}, {"bad", "was here"}, {"also good", "yes"}});
    bad[bad.find("was here")] = 'X';
    const fs::path some = f.at / "some";
    fs::create_directories(some);
    (void)office::extract(f.file("bad.zip", bad), some.string(), "");
    CHECK(said(some / "good") == "good one" && said(some / "also good") == "yes");
    CHECK(trouble([&] { (void)office::archive(f.file("cut.zip", zip({{"a", "b"}}).substr(0, 20))); }).contains("damaged"));
    CHECK(office::archive(f.file("empty.zip", zip({}))) == "\n");
    CHECK(!trouble([&] { (void)office::archive(f.file("nothing.zip", "")); }).empty());
    CHECK(!trouble([&] { (void)office::archive((f.at / "missing.zip").string()); }).empty());
}

void tars(const Folder& f) {
    const std::string data = tar({{"a/", '5', "", ""}, {"a/one", '0', "first", ""}, {"a/up", '2', "", "one"}, {"out", '2', "", "../.."}, {"abs", '2', "", "/etc"}, {"abs/passwd", '0', "bad", ""},
                                  {"a/again", '1', "", "a/one"}, {"a/steal", '1', "", "../../secret"}, {"a/pipe", '6', "", ""}, {"../../over", '0', "over", ""},
                                  {"swap", '2', "", "a"}, {"swap/in", '0', "inside", ""}, {"a/far", '2', "", "one/../../../.."}});
    const auto file = f.file("a.tar", data);
    std::string list;
    if (const auto why = trouble([&] { list = office::archive(file); }); why.contains("Install libarchive")) { std::printf("no libarchive here: tar not tested\n"); return; }
    CHECK(list.contains("f\t5\t2023-11-1") && list.contains("\ta/one\n"));
    CHECK(list.contains("\ta/up\tone\n") && list.contains("\tabs\t/etc\n"));
    CHECK(!list.contains("pipe"));
    f.file("secret", "secret");
    const fs::path to = f.at / "x/y";
    fs::create_directories(to);
    const auto result = office::extract(file, to.string(), "");
    CHECK(result.contains("3 links that led out"));
    CHECK(said(to / "a/one") == "first" && said(to / "a/again") == "first");
    CHECK(fs::is_symlink(to / "a/up") && said(to / "a/up") == "first");
    CHECK(!fs::is_symlink(to / "out") && !fs::exists(to / "a/steal") && !fs::exists(f.at / "over"));
    CHECK(said(to / "over") == "over");
    CHECK(fs::is_directory(fs::symlink_status(to / "abs")) && said(to / "abs/passwd") == "bad");   // a folder of its own, not the link
    CHECK(fs::is_directory(fs::symlink_status(to / "swap")));
    // a link that was in the folder already isn't gone through
    const fs::path trap = f.at / "trap";
    fs::create_directories(trap), fs::create_directories(f.at / "elsewhere");
    fs::create_directory_symlink(f.at / "elsewhere", trap / "a");
    CHECK(!trouble([&] { (void)office::extract(file, trap.string(), "a/one"); }).empty());
    CHECK(fs::is_empty(f.at / "elsewhere"));
    // cut short: what is before the damage is listed, with a word about it
    CHECK(!office::archive(f.file("cut.tar", data.substr(0, 1700))).starts_with("\n") || !office::archive((f.at / "cut.tar").string()).contains("swap"));
    CHECK(!trouble([&] { (void)office::archive(f.file("no.tar", std::string(3000, 'x'))); }).empty());
}

/// A disc with one file on it, as ISO 9660 has it, and perhaps a word that there is UDF too.
std::string disc(bool iso, bool udf) {
    std::string d(24 * 2048, '\0');
    const auto put = [&](std::size_t at, const std::string& s) { d.replace(at, s.size(), s); };
    const auto both = [](std::uint32_t v, int n) {   // small end first, then large end first
        std::string s;
        for (int i = 0; i < n; ++i) s += static_cast<char>(v >> (8 * i));
        for (int i = n; i-- > 0;) s += static_cast<char>(v >> (8 * i));
        return s;
    };
    const auto record = [&](std::uint32_t at, std::uint32_t size, bool folder, const std::string& name) {
        std::string r = std::string(1, '\0') + both(at, 4) + both(size, 4) + std::string("\x7c\x01\x02\x03\x04\x05\0", 7) + (folder ? '\2' : '\0') + std::string(2, '\0') + both(1, 2) + static_cast<char>(name.size()) + name;
        if ((r.size() + 1) % 2 != 0) r += '\0';
        return static_cast<char>(r.size() + 1) + r;
    };
    std::size_t at = 16 * 2048;
    if (iso) {
        const std::string self(1, '\0');
        put(at, std::string("\1CD001\1", 7)), put(at + 80, both(24, 4)), put(at + 120, both(1, 2)), put(at + 124, both(1, 2)), put(at + 128, both(2048, 2)), put(at + 132, both(10, 4));
        put(at + 140, both(21, 4).substr(0, 4)), put(at + 148, both(21, 4).substr(4)), put(at + 156, record(22, 2048, true, self)), put(at + 881, "\1");
        put(at + 2048, std::string("\xff" "CD001\1", 7));
        put(22 * 2048, record(22, 2048, true, self) + record(22, 2048, true, "\1") + record(23, 5, false, "NOTE.TXT;1"));
        put(23 * 2048, "hello");
        at += 2 * 2048;
    }
    if (udf) for (const char* s : {"BEA01", "NSR02", "TEA01"}) put(at + 1, std::string(s) + '\1'), at += 2048;
    return d;
}

/// Discs written as UDF, with 7-Zip and without it: a stand-in for it is all that is asked.
void discs(const Folder& f) {
    const std::string was = std::getenv("PATH") != nullptr ? std::getenv("PATH") : "";
    const fs::path none = f.at / "none", some = f.at / "programs", to = f.at / "disc";
    fs::create_directories(none), fs::create_directories(some), fs::create_directories(to);
    const auto only = f.file("udf.iso", disc(false, true)), two = f.file("two.iso", disc(true, true)), plain = f.file("plain.iso", disc(true, false));
    ::setenv("PATH", none.c_str(), 1);
    CHECK(trouble([&] { (void)office::archive(only); }).contains("Install it (7z)"));
    std::string list;
    if (const auto why = trouble([&] { list = office::archive(plain); }); why.contains("Install libarchive")) std::printf("no libarchive here: plain discs not tested\n");
    else {
        CHECK(list.starts_with("\n") && list.contains("f\t5\t") && list.contains("NOTE.TXT"));
        list = office::archive(two);
        CHECK(list.starts_with("This may be only a part") && list.contains("Install 7-Zip") && list.contains("NOTE.TXT"));
    }
    const auto stand_in = [&](const std::string& script) {
        std::ofstream(some / "7z") << "#!/bin/sh\n" + script;
        fs::permissions(some / "7z", fs::perms::owner_all);
    };
    ::setenv("PATH", (some.string() + ":/usr/bin:/bin").c_str(), 1);
    const std::string names = "[ $1 = l ] && printf 'Path = d\\nFolder = +\\n\\nPath = d/a\\nFolder = -\\nSize = 3\\nModified = 2024-01-02 03:04:05\\n\\nPath = ../b\\nFolder = -\\nSize = 2\\n'\n";
    stand_in(names + "[ $1 = x ] && printf onetw\nexit 0\n");
    CHECK(office::archive(two) == "\nd\t0\t\td\nf\t3\t2024-01-02 03:04\td/a\nf\t2\t\tb\n");
    CHECK(office::extract(two, to.string(), "") == "2 files extracted");
    CHECK(said(to / "d/a") == "one" && said(to / "b") == "tw" && !fs::exists(f.at / "b"));
    stand_in(names + "[ $1 = x ] && printf onetwo\nexit 0\n");   // more than it said there is
    CHECK(trouble([&] { (void)office::extract(two, to.string(), ""); }).contains("damaged"));
    stand_in("exit 2\n");
    CHECK(trouble([&] { (void)office::archive(only); }).contains("damaged"));
    ::setenv("PATH", was.c_str(), 1);
}

} // namespace

int main() {
    const Folder f;
    zips(f);
    tars(f);
    discs(f);
    std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
