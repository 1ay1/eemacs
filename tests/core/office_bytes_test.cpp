// Any file as its bytes (src/office/bytes.cpp).

#include "office_test.hpp"

#include <eemacs/office/office.hpp>

#include <cstdio>

using namespace eemacs;
using namespace office_test;

namespace {

int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

std::string trouble(auto f) {
    try { f(); } catch (const office::Trouble& e) { return e.what(); }
    return {};
}
std::string kind(const Folder& f, std::string bytes) {
    bytes.resize(std::max<std::size_t>(bytes.size(), 300));
    const auto s = office::bytes_shown(f.file("kind", bytes), 0, 16);
    return s.substr(0, s.find('\n'));
}

} // namespace

int main() {
    const Folder f;
    std::string all;
    for (int i = 0; i < 256; ++i) all += static_cast<char>(i);
    const auto file = f.file("all", all + "end");
    CHECK(office::bytes_shown(file, 0, 16) == "259\t\n00000000  00 01 02 03 04 05 06 07  08 09 0a 0b 0c 0d 0e 0f  ................\n");
    CHECK(office::bytes_shown(file, 70, 1).ends_with("00000040  40                                                @\n"));   // (a row's start)
    CHECK(office::bytes_shown(file, 256, 4096).ends_with("00000100  65 6e 64                                          end\n"));
    CHECK(office::bytes_shown(file, 1u << 30, 4096) == "259\t\n");
    CHECK(office::bytes_shown(f.file("empty", ""), 0, 4096) == "0\t\n");
    CHECK(!trouble([&] { (void)office::bytes_shown((f.at / "missing").string(), 0, 16); }).empty());
    CHECK(!trouble([&] { (void)office::bytes_shown(f.at.string(), 0, 16); }).empty());

    CHECK(office::bytes_found(file, "end", false, 0, false) == "256");
    CHECK(office::bytes_found(file, "41 42", true, 0, false) == "65" && office::bytes_found(file, "0x4142", true, 0, false) == "65");
    CHECK(office::bytes_found(file, "41 42", true, 66, false).empty() && office::bytes_found(file, "41 42", true, 200, true) == "65");
    CHECK(office::bytes_found(file, "41 42", true, 65, true).empty());
    CHECK(!trouble([&] { (void)office::bytes_found(file, "4x", true, 0, false); }).empty());
    // over the edge of two pieces, both ways
    std::string large((8u << 20) + 100, 'a');
    large.replace((4u << 20) - 2, 6, "needle");
    const auto big = f.file("large", large);
    CHECK(office::bytes_found(big, "needle", false, 0, false) == std::to_string((4u << 20) - 2));
    CHECK(office::bytes_found(big, "needle", false, large.size(), true) == std::to_string((4u << 20) - 2));
    CHECK(office::bytes_found(big, "needle", false, (4u << 20) + 104, true) == std::to_string((4u << 20) - 2));

    CHECK(kind(f, std::string("\x7f" "ELF\2\1\1\0\0\0\0\0\0\0\0\0\2\0\x3e\0", 20)).contains("A program for Linux or a system like it (ELF), 64-bit, for x86-64"));
    CHECK(kind(f, std::string("\0asm\1\0\0\0", 8)).contains("WebAssembly"));
    CHECK(kind(f, std::string("\xca\xfe\xba\xbe\0\0\0\x34", 8)).contains("Java 8"));
    CHECK(kind(f, "MZ").contains("DOS"));
    CHECK(kind(f, "\x7f" "ELF").contains("ELF"));
    std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
