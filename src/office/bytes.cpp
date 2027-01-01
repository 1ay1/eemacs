// eemacs::office — any file as its bytes: a piece at a time, so that a disc
// image is as quick to look at as a picture; what a program is, in a few words;
// and where in a file some bytes are.

#include "words.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <iterator>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace eemacs::office {

namespace {

class Open {
  public:
    explicit Open(const std::string& file) : fd_(::open(file.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK)) {
        struct stat st{};
        if (fd_ < 0) throw Trouble("This file can't be opened.");
        if (::fstat(fd_, &st) != 0 || !S_ISREG(st.st_mode)) { ::close(fd_); throw Trouble("This isn't a file that can be read."); }
        size_ = static_cast<std::uint64_t>(st.st_size);
    }
    ~Open() { ::close(fd_); }
    Open(const Open&) = delete;
    Open& operator=(const Open&) = delete;
    [[nodiscard]] std::uint64_t size() const { return size_; }
    [[nodiscard]] std::string read(std::uint64_t at, std::size_t n) const {
        std::string out(at >= size_ ? 0 : static_cast<std::size_t>(std::min<std::uint64_t>(n, size_ - at)), '\0');
        std::size_t got = 0;
        while (got < out.size()) {
            const ssize_t r = ::pread(fd_, out.data() + got, out.size() - got, static_cast<off_t>(at + got));
            if (r <= 0) break;
            got += static_cast<std::size_t>(r);
        }
        out.resize(got);
        return out;
    }

  private:
    int           fd_;
    std::uint64_t size_ = 0;
};

using Names = std::initializer_list<std::pair<std::uint32_t, std::string_view>>;
[[nodiscard]] std::string named(std::uint32_t v, Names names) {
    for (const auto& [k, n] : names) if (k == v) return std::string(n);
    return "an unknown machine";
}

[[nodiscard]] std::string elf(Bytes b) {
    const bool big = at8(b, 5) == 2, wide = at8(b, 4) == 2;
    const auto n16 = [&](std::size_t i) { return big ? be16(b, i) : le16(b, i); };
    const auto type = n16(16);
    std::string out = type == 1 ? "Compiled code, not linked yet" : type == 2 ? "A program" : type == 3 ? "A program or a library" : type == 4 ? "The memory of a program that crashed" : "Compiled code";
    out += " for Linux or a system like it (ELF), " + std::string(wide ? "64" : "32") + "-bit, for ";
    out += named(n16(18), {{3, "x86"}, {8, "MIPS"}, {20, "PowerPC"}, {21, "PowerPC 64"}, {22, "IBM Z"}, {40, "ARM"}, {62, "x86-64"}, {183, "ARM 64"}, {243, "RISC-V"}, {247, "BPF"}, {258, "LoongArch"}});
    return out;
}
[[nodiscard]] std::string pe(Bytes b, std::size_t at) {
    const auto flags = le16(b, at + 22), magic = le16(b, at + 24), system = le16(b, at + 24 + 68);
    std::string out = (flags & 0x2000) != 0 ? "A library (DLL)" : system == 2 ? "A program with windows" : system == 3 ? "A program for the command line" : system >= 10 && system <= 13 ? "A program for starting a computer (EFI)" : "A program";
    out += system >= 10 && system <= 13 ? ", " : " for Windows, ";
    out += std::string(magic == 0x20b ? "64" : "32") + "-bit, for " + named(le16(b, at + 4), {{0x14c, "x86"}, {0x1c0, "ARM"}, {0x1c4, "ARM"}, {0x8664, "x86-64"}, {0xaa64, "ARM 64"}});
    return out;
}
[[nodiscard]] std::string mach(Bytes b) {
    const bool big = at8(b, 0) == 0xfe;
    const auto n32 = [&](std::size_t i) { return big ? be32(b, i) : le32(b, i); };
    const auto type = n32(12);
    return std::string(type == 2 ? "A program" : type == 6 ? "A library" : type == 1 ? "Compiled code, not linked yet" : type == 8 ? "A plug-in" : "Compiled code") + " for macOS or iOS (Mach-O), for "
         + named(n32(4), {{7, "x86"}, {0x01000007, "x86-64"}, {12, "ARM"}, {0x0100000c, "ARM 64"}, {18, "PowerPC"}, {0x01000012, "PowerPC 64"}});
}

/// What a file is by its first bytes; "" when they say nothing.
[[nodiscard]] std::string kind(std::string_view head) {
    const Bytes b = bytes(head);
    if (head.starts_with("\x7f" "ELF")) return elf(b);
    if (head.starts_with("MZ")) { const auto at = le32(b, 60); return at + 100 < b.size() && le32(b, at) == 0x4550 ? pe(b, at) : "A program for DOS or Windows"; }
    if (const auto m = be32(b, 0); m == 0xfeedface || m == 0xfeedfacf || m == 0xcefaedfe || m == 0xcffaedfe) return mach(b);
    if (be32(b, 0) == 0xcafebabe) {
        // a class says a version there, a program for two machines how many
        if (const auto v = be16(b, 6); v >= 45) return "Compiled Java (a class), for Java " + std::to_string(v - 44) + " or newer";
        return "A program for macOS for " + std::to_string(be32(b, 4)) + " kinds of machine";
    }
    if (head.starts_with(std::string_view("\0asm", 4))) return le32(b, 4) == 1 ? "WebAssembly: a program for browsers, version 1" : "WebAssembly";
    struct Sign { std::string_view start, what; };
    static constexpr std::array kSigns{
        Sign{"SQLite format 3", "An SQLite database"}, Sign{"\x89PNG", "A PNG picture"}, Sign{"\xff\xd8\xff", "A JPEG picture"}, Sign{"GIF8", "A GIF picture"}, Sign{"%PDF", "A PDF document"},
        Sign{"PK\x03\x04", "A ZIP archive"}, Sign{"\x1f\x8b", "Packed with gzip"}, Sign{"BZh", "Packed with bzip2"}, Sign{"\xfd" "7zXZ", "Packed with xz"}, Sign{"\x28\xb5\x2f\xfd", "Packed with zstd"},
        Sign{"7z\xbc\xaf\x27\x1c", "A 7z archive"}, Sign{"Rar!", "A RAR archive"}, Sign{"!<arch>\n", "An archive of compiled code"}, Sign{"\xd0\xcf\x11\xe0", "An old Microsoft Office document"},
        Sign{"OggS", "Ogg sound or film"}, Sign{"fLaC", "FLAC sound"}, Sign{"ID3", "MP3 sound"}, Sign{"wOFF", "A font (WOFF)"}, Sign{"wOF2", "A font (WOFF2)"}, Sign{"GGUF", "A language model (GGUF)"},
        Sign{"\x93NUMPY", "Numbers saved by NumPy"}, Sign{"\x89HDF", "An HDF5 data file"}, Sign{"PAR1", "A Parquet table"}, Sign{"BC\xc0\xde", "LLVM bitcode"},
        Sign{"\xde\x12\x04\x95", "Translations (gettext)"}, Sign{"\x95\x04\x12\xde", "Translations (gettext)"}, Sign{"glTF", "A 3D model (glTF)"}, Sign{"\0\0\1\0", "An icon"},
    };
    for (const auto& s : kSigns) if (!s.start.empty() && head.starts_with(s.start)) return std::string(s.what);
    return {};
}

/// "7f 45 4c", or with 0x, or as one word; "" when `s` isn't that.
[[nodiscard]] std::string from_hex(std::string_view s) {
    std::string digits, out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '0' && i + 1 < s.size() && (s[i + 1] == 'x' || s[i + 1] == 'X')) { ++i; continue; }
        if (s[i] == ' ' || s[i] == ',') { if (digits.size() % 2 != 0) digits.insert(digits.size() - 1, 1, '0'); continue; }
        if (std::string_view("0123456789abcdefABCDEF").find(s[i]) == std::string_view::npos) return {};
        digits += s[i];
    }
    if (digits.size() % 2 != 0) digits.insert(digits.size() - 1, 1, '0');
    const auto v = [](char c) { return c <= '9' ? c - '0' : (c | 32) - 'a' + 10; };
    for (std::size_t i = 0; i + 1 < digits.size(); i += 2) out += static_cast<char>(v(digits[i]) << 4 | v(digits[i + 1]));
    return out;
}

} // namespace

std::string bytes_shown(const std::string& file, std::uint64_t at, std::size_t n) {
    const Open f(file);
    std::string out = std::to_string(f.size()) + "\t" + kind(f.read(0, 4096)) + "\n";
    at = at / 16 * 16;
    const std::string s = f.read(at, std::min<std::size_t>(n, 1u << 20));
    const int wide = f.size() > 0xffffffff ? 12 : 8;
    out.reserve(out.size() + s.size() * 5 + 100);
    static constexpr char kHex[] = "0123456789abcdef";
    for (std::size_t i = 0; i < s.size(); i += 16) {
        char head[24];
        std::snprintf(head, sizeof head, "%0*llx  ", wide, static_cast<unsigned long long>(at + i));
        out += head;
        const std::size_t end = std::min(s.size(), i + 16);
        for (std::size_t j = i; j < i + 16; ++j) {
            const auto c = j < end ? static_cast<unsigned char>(s[j]) : 0;
            if (j < end) out += kHex[c >> 4], out += kHex[c & 15]; else out += "  ";
            out += j % 16 == 7 ? "  " : " ";
        }
        out += ' ';
        for (std::size_t j = i; j < end; ++j) out += s[j] >= 32 && s[j] < 127 ? s[j] : '.';
        out += '\n';
    }
    return out;
}

std::string bytes_found(const std::string& file, const std::string& what, bool hex, std::uint64_t from, bool back) {
    const std::string w = hex ? from_hex(what) : what;
    if (w.empty()) throw Trouble(hex ? "Bytes are written like 7f 45 4c 46." : "There is nothing to look for.");
    if (w.size() > 4096) throw Trouble("That is too long to look for.");
    const Open f(file);
    constexpr std::size_t kPiece = 4u << 20;
    if (!back) {
        for (std::uint64_t at = from; at < f.size(); at += kPiece)
            if (const auto s = f.read(at, kPiece + w.size() - 1); true) if (const auto i = s.find(w); i != s.npos) return std::to_string(at + i);
    } else {
        for (std::uint64_t end = std::min(from, f.size()); end > 0;) {   // one that starts before `from`
            const std::uint64_t at = end > kPiece ? end - kPiece : 0;
            const auto s = f.read(at, static_cast<std::size_t>(end - at) + w.size() - 1);
            if (const auto i = s.rfind(w); i != s.npos) return std::to_string(at + i);
            end = at;
        }
    }
    return {};
}

} // namespace eemacs::office
