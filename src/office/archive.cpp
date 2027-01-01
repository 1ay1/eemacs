// eemacs::office — archives: what is in them, and taking it out. ZIP is read
// here; the others by the system's libarchive, when it is there, but for discs
// written as UDF (Windows, films): 7-Zip has to be there for those.
//
// What an archive says is where a file goes is never believed: every name ends
// up inside the folder given, files are written before any link exists, and a
// link may only lead to somewhere in that folder.

#include "library.hpp"
#include "program.hpp"
#include "words.hpp"
#include "xml.hpp"

#include <cerrno>
#include <cstdio>
#include <ctime>
#include <functional>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

struct archive;         // (libarchive's own names)
struct archive_entry;

namespace eemacs::office {

namespace {

constexpr std::size_t   kMostItems = 300'000;
constexpr std::uint64_t kMostOpened = std::uint64_t{2} << 30, kMostTakenOut = std::uint64_t{100} << 30, kKeptFree = std::uint64_t{300} << 20;

/// One file of it can't be read; the others may be.
struct Damaged : Trouble { using Trouble::Trouble; };

struct Item {
    std::string   name;       // inside the archive, and inside any folder: no "..", no leading "/"
    std::string   to;         // where a link leads
    std::string   when;       // "2024-05-01 12:30"
    std::uint64_t size = 0;
    char          kind = 'f';   // f a file, d a folder, l a link, h another name of a file before it
    bool          locked = false, runs = false;
};
using Sink = std::function<void(std::string_view)>;
using Body = std::function<void(const Sink&)>;
using See = std::function<bool(const Item&, const Body&)>;   // false: that was enough

[[nodiscard]] bool is_utf8(std::string_view s) {
    int more = 0;
    for (const char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        if (more > 0) { if ((c & 0xc0) != 0x80) return false; --more; }
        else if (c >= 0x80) { if (c < 0xc2 || c > 0xf4) return false; more = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3; }
    }
    return more == 0;
}
/// UTF-8 on one line, whatever it was (old ZIP programs wrote names in the character set of DOS).
[[nodiscard]] std::string shown(std::string_view s) {
    std::string out = is_utf8(s) ? std::string(s) : xml::from_charset(s, "cp437");
    for (char& c : out) if (static_cast<unsigned char>(c) < 32 || c == 127) c = '?';
    return out;
}
/// A name as it is listed and asked for.
[[nodiscard]] std::string tidy(std::string_view name) { return beside("", shown(name)); }

[[nodiscard]] std::string dos_date(std::uint32_t when) {
    const std::uint32_t d = when >> 16, t = when & 0xffff;
    if (d == 0) return {};
    char s[40];
    std::snprintf(s, sizeof s, "%04u-%02u-%02u %02u:%02u", 1980 + (d >> 9), d >> 5 & 15, d & 31, t >> 11, t >> 5 & 63);
    return s;
}
[[nodiscard]] std::string date(std::time_t when) {
    std::tm t{};
    char s[40];
    if (when <= 0 || ::localtime_r(&when, &t) == nullptr || t.tm_year > 8000) return {};
    return {s, std::strftime(s, sizeof s, "%Y-%m-%d %H:%M", &t)};
}

// ── ZIP ───────────────────────────────────────────────────────────────────

[[nodiscard]] bool own_can_read(const Zip& z) {
    std::uint64_t all = 0;
    for (const auto& e : z.entries()) {
        if ((e.method != 0 && e.method != 8) || e.size > Zip::kMost) return false;
        all += e.size;
    }
    return all < std::uint64_t{1} << 30;
}

void own_each(const Zip& z, const See& see) {
    for (const auto& e : z.entries()) {
        Item i{.name = tidy(e.name), .to = {}, .when = dos_date(e.when), .size = e.size, .kind = e.folder() ? 'd' : 'f', .locked = e.locked};
        if (i.name.empty()) continue;
        if (!see(i, [&](const Sink& sink) {
                if (e.locked) throw Trouble("This file is locked with a password.");
                const std::string s = z.read(e);
                if (s.size() != e.size) throw Damaged("This archive is damaged: a file in it can't be read to its end.");
                sink(s);
            })) return;
    }
}

// ── The others ────────────────────────────────────────────────────────────

struct System {
    ::archive* (*make)() = nullptr;
    int (*close)(::archive*) = nullptr;
    int (*open_file)(::archive*, const char*, std::size_t) = nullptr;
    int (*open_bytes)(::archive*, const void*, std::size_t) = nullptr;
    int (*next)(::archive*, ::archive_entry**) = nullptr;
    ssize_t (*data)(::archive*, void*, std::size_t) = nullptr;
    const char* (*name)(::archive_entry*) = nullptr;
    const char* (*name_utf8)(::archive_entry*) = nullptr;
    const char* (*link)(::archive_entry*) = nullptr;
    const char* (*hard)(::archive_entry*) = nullptr;
    std::int64_t (*size)(::archive_entry*) = nullptr;
    std::time_t (*when)(::archive_entry*) = nullptr;
    mode_t (*type)(::archive_entry*) = nullptr;
    mode_t (*perm)(::archive_entry*) = nullptr;
    int (*locked)(::archive_entry*) = nullptr;
    std::vector<int (*)(::archive*)> kinds;
    bool there = false;

    System() {
        const Library l{"libarchive.so.13", "libarchive.so", "libarchive.13.dylib", "libarchive.dylib", "/opt/homebrew/opt/libarchive/lib/libarchive.13.dylib"};
        there = l.find(make, "archive_read_new") && l.find(close, "archive_read_free") && l.find(open_file, "archive_read_open_filename") && l.find(open_bytes, "archive_read_open_memory")
             && l.find(next, "archive_read_next_header") && l.find(data, "archive_read_data") && l.find(name, "archive_entry_pathname") && l.find(name_utf8, "archive_entry_pathname_utf8")
             && l.find(link, "archive_entry_symlink") && l.find(hard, "archive_entry_hardlink") && l.find(size, "archive_entry_size") && l.find(when, "archive_entry_mtime")
             && l.find(type, "archive_entry_filetype") && l.find(perm, "archive_entry_perm");
        (void)l.find(locked, "archive_entry_is_encrypted");
        // one by one: "all" has kinds that read other files of this disk, or start programs
        for (const char* k : {"format_tar", "format_gnutar", "format_zip", "format_7zip", "format_rar", "format_rar5", "format_iso9660", "format_ar", "format_cpio", "format_cab", "format_lha", "format_xar",
                              "filter_gzip", "filter_bzip2", "filter_xz", "filter_lzma", "filter_lzip", "filter_zstd", "filter_lz4", "filter_compress", "filter_rpm"}) {
            int (*f)(::archive*) = nullptr;
            if (l.find(f, (std::string("archive_read_support_") + k).c_str())) kinds.push_back(f);
        }
    }
};
[[nodiscard]] const System& sys() {
    static const System s;
    return s;
}

constexpr int kEnd = 1, kWarn = -20;   // ARCHIVE_EOF, ARCHIVE_WARN

/// Every file of an archive libarchive reads: `file`, or `bytes` when that is "".
bool system_each(const std::string& file, std::string_view bytes, const std::string& under, const See& see) {
    const System& s = sys();
    if (!s.there) throw Trouble("Archives of this kind need a library this system doesn't have. Install libarchive to look into them.");
    ::archive* const a = s.make();
    if (a == nullptr) throw std::bad_alloc();
    struct Done { const System& s; ::archive* a; ~Done() { s.close(a); } } done{s, a};
    for (const auto k : s.kinds) k(a);
    if ((file.empty() ? s.open_bytes(a, bytes.data(), bytes.size()) : s.open_file(a, file.c_str(), 1u << 18)) < kWarn) throw Trouble("This isn't an archive of a kind that can be read, or it is damaged.");
    const bool package = file.ends_with(".deb") || file.ends_with(".udeb") || file.ends_with(".ddeb");
    bool any = false;
    for (;;) {
        ::archive_entry* e = nullptr;
        const int r = s.next(a, &e);
        if (r == kEnd) return true;
        if (r < kWarn || e == nullptr) throw Trouble(any ? "This archive is damaged: the rest of it can't be read." : "This isn't an archive of a kind that can be read, or it is damaged or locked with a password.");
        const char* n = s.name_utf8(e);
        if (n == nullptr) n = s.name(e);
        Item i;
        i.name = n == nullptr ? std::string("no name") : tidy(n);
        const bool first = !any;
        any = true;
        const auto body = [&](const Sink& sink) {
            std::string buffer(1u << 18, '\0');
            for (;;) {
                const ssize_t got = s.data(a, buffer.data(), buffer.size());
                if (got == 0) return;
                if (got < 0) throw Damaged(i.locked ? "This file is locked with a password." : "This archive is damaged, or a file in it is packed in a way that can't be read.");
                sink({buffer.data(), static_cast<std::size_t>(got)});
            }
        };
        if (package && (i.name.starts_with("control.tar") || i.name.starts_with("data.tar"))) {   // its files are in two archives inside
            std::string inner;
            body([&](std::string_view p) { if (inner.size() + p.size() > kMostOpened) throw Trouble("This package is too large to look into."); inner += p; });
            if (!system_each("", inner, i.name.starts_with("control") ? "about this package/" : "", see)) return false;
            continue;
        }
        if (i.name.empty() || (package && first)) continue;
        i.name = under + i.name;
        const mode_t type = s.type(e);
        i.kind = type == S_IFDIR ? 'd' : type == S_IFLNK ? 'l' : 'f';
        if (i.kind == 'l') { const char* t = s.link(e); i.to = t == nullptr ? "" : t; }
        else if (const char* h = s.hard(e); h != nullptr) i.kind = 'h', i.to = under + tidy(h);
        else if (type != S_IFREG && type != S_IFDIR && type != 0) continue;   // a device, a pipe
        i.size = static_cast<std::uint64_t>(std::max<std::int64_t>(0, s.size(e)));
        i.when = date(s.when(e));
        i.runs = (s.perm(e) & 0100) != 0;
        i.locked = s.locked != nullptr && s.locked(e) > 0;
        if (!see(i, body)) return false;
    }
}

// ── Discs ─────────────────────────────────────────────────────────────────

/// Is there UDF on this disc? What libarchive finds on it (ISO 9660) may then
/// be no more than a note that the files are elsewhere.
[[nodiscard]] bool has_udf(std::FILE* f) {
    char s[6];
    for (long at = 16; at < 80; ++at) {   // what is on it is said from its 16th sector on
        if (std::fseek(f, at * 2048, SEEK_SET) != 0 || std::fread(s, 1, sizeof s, f) != sizeof s) return false;
        const std::string_view what(s + 1, 5);
        if (what == "NSR02" || what == "NSR03") return true;
        if (what != "CD001" && what != "BEA01" && what != "BOOT2" && what != "CDW02") return false;
    }
    return false;
}

struct OnDisc { Item item; std::string name; };   // and what 7-Zip calls it

/// Every file 7-Zip finds in UDF, in its order; none when `program` isn't there (`there` is
/// then left as it is) or can't read it.
[[nodiscard]] std::vector<OnDisc> on_disc(const std::string& program, const std::string& file, bool& there) {
    std::vector<OnDisc> all;
    Program p({program, "l", "-slt", "-ba", "-tudf", "-sccUTF-8", "--", file});
    std::string text(1u << 16, '\0'), rest;
    while (const std::size_t n = p.read(text.data(), text.size())) {
        rest.append(text, 0, n);
        std::size_t at = 0;
        for (std::size_t e; (e = rest.find('\n', at)) != rest.npos; at = e + 1) {
            const auto line = std::string_view(rest).substr(at, e - at);
            const auto is = line.find(" = ");
            if (is == line.npos) continue;
            const auto what = line.substr(0, is), value = line.substr(is + 3);
            if (what == "Path") all.push_back({{.name = tidy(value), .to = {}, .when = {}}, std::string(value)});
            else if (all.empty()) continue;
            else if (what == "Folder") all.back().item.kind = value == "+" ? 'd' : 'f';
            else if (what == "Size") all.back().item.size = std::strtoull(std::string(value).c_str(), nullptr, 10);
            else if (what == "Modified") all.back().item.when = value.substr(0, 16);
        }
        rest.erase(0, at);
        if (all.size() > kMostItems) return there = true, all;
    }
    if (!p.ended_well()) all.clear();
    there |= !p.missing();
    return all;
}

enum class For { names, one, all };

/// False when 7-Zip isn't `there`, or finds nothing.
bool disc_each(const std::string& file, For what, const See& see, bool& there) {
    std::vector<OnDisc> all;
    std::string program;
    for (const char* p : {"7z", "7zz"}) if (all = on_disc(p, file, there); !all.empty()) { program = p; break; }
    std::optional<Program> every;   // the files one after another: starting it anew for each would take minutes
    if (what == For::all && !all.empty()) every.emplace(std::vector<std::string>{program, "x", "-so", "-tudf", "--", file});
    const auto part = [](const Program& p, std::uint64_t size, const Sink& sink) {
        std::string buffer(1u << 18, '\0');
        while (size > 0) {
            const auto n = p.read(buffer.data(), static_cast<std::size_t>(std::min<std::uint64_t>(size, buffer.size())));
            if (n == 0) throw Trouble("This disc is damaged: a file on it can't be read to its end.");
            sink({buffer.data(), n});
            size -= n;
        }
    };
    for (const auto& [item, name] : all) {
        bool read = false;
        const auto body = [&](const Sink& sink) {
            read = true;
            if (every) return part(*every, item.size, sink);
            part(Program({program, "x", "-so", "-tudf", "-spd", "--", file, name}), item.size, sink);
        };
        if (!item.name.empty() && !see(item, body)) return true;
        if (every && item.kind == 'f' && !read) part(*every, item.size, [](std::string_view) {});   // (the next one's bytes come after it)
    }
    // (more, or a failure: then what was taken for one file may be of another)
    if (char more; every && (every->read(&more, 1) != 0 || !every->ended_well())) throw Trouble("This disc is damaged: files taken out of it may be wrong.");
    return !all.empty();
}

/// Gives a sentence when there may be more in it than it has shown, or "".
std::string each(const std::string& file, For what, const See& see) {
    std::string head(2, '\0');
    bool udf = false;
    if (std::FILE* const f = std::fopen(file.c_str(), "rb"); f != nullptr) { head.resize(std::fread(head.data(), 1, 2, f)); udf = has_udf(f); std::fclose(f); }
    else throw Trouble("This file can't be opened.");
    if (head.empty()) throw Trouble("This file is empty.");
    if (udf) {
        bool any = false, there = false;
        if (disc_each(file, what, see, there)) return {};
        try { system_each(file, {}, "", [&](const Item& i, const Body& b) { any = true; return see(i, b); }); } catch (const Trouble&) { if (any) throw; }
        if (!any) throw Trouble(there ? "This disc is damaged: what is on it can't be read." : "What is on this disc can't be shown without 7-Zip. Install it (7z) to look into it.");
        return there ? "This may be only a part of what is on this disc: the rest can't be read." : "This may be only a part of what is on this disc. Install 7-Zip (7z) to see all of it.";
    }
    if (head == "PK") {   // (only a ZIP is mapped whole: a disc may be larger than this process may be)
        const File f(file);
        const Bytes b = f.all();
        const Zip z(b);
        // (libarchive knows a ZIP's links, and which files are programs)
        if (what == For::names || !sys().there || (what == For::one && own_can_read(z))) {
            if (z.entries().empty() && !text(b).starts_with("PK\x05\x06")) throw Trouble("This archive is damaged: it ends early, or its files can't be found.");
            own_each(z, see);
            return {};
        }
    }
    system_each(file, {}, "", see);
    return {};
}

// ── Taking files out ──────────────────────────────────────────────────────

class Folder {
  public:
    explicit Folder(std::string root) : root_(std::move(root)) {
        struct statvfs v{};
        if (::statvfs(root_.c_str(), &v) != 0) throw Trouble("The folder to put the files in isn't there.");
        const std::uint64_t free = static_cast<std::uint64_t>(v.f_bavail) * v.f_frsize;
        left_ = std::min(kMostTakenOut, free > kKeptFree ? free - kKeptFree : 0);
        masked_ = ::umask(0);
        ::umask(masked_);
    }
    [[nodiscard]] std::string path(const std::string& name) const { return root_ + "/" + name; }
    void at_most(std::uint64_t n) { left_ = std::min(left_, n); }

    /// The folder `name`, and those it is in. No link is ever gone through.
    bool folder(std::string_view name) const {
        for (std::size_t at = 0; at < name.size();) {
            const auto e = std::min(name.find('/', at), name.size());
            const std::string p = path(std::string(name.substr(0, e)));
            struct stat st{};
            if (::mkdir(p.c_str(), 0755) != 0 && (errno != EEXIST || ::lstat(p.c_str(), &st) != 0 || !S_ISDIR(st.st_mode))) return false;
            at = e + 1;
        }
        return true;
    }
    [[nodiscard]] static std::string_view above(std::string_view name) { return name.substr(0, name.rfind('/') == name.npos ? 0 : name.rfind('/')); }

    bool write(const std::string& name, mode_t mode, const Body& body) {
        if (!folder(above(name))) return false;
        const std::string p = path(name);
        ::unlink(p.c_str());   // (a file that is in it twice: the later one)
        const int fd = ::open(p.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (fd < 0) return false;
        struct Shut { int fd; ~Shut() { ::close(fd); } } shut{fd};
        try {
            body([&](std::string_view s) {
                if (s.size() > left_) throw Trouble("There isn't enough room for what is in this archive.");
                left_ -= s.size();
                while (!s.empty()) {
                    const ssize_t n = ::write(fd, s.data(), s.size());
                    if (n < 0 && errno == EINTR) continue;
                    if (n <= 0) throw Trouble("The files can't be written: is the disk full?");
                    s.remove_prefix(static_cast<std::size_t>(n));
                }
            });
        } catch (...) { ::unlink(p.c_str()); throw; }
        ::fchmod(fd, mode & ~masked_);
        return true;
    }

  private:
    std::string   root_;
    std::uint64_t left_ = 0;
    mode_t        masked_ = 0;
};

/// Does a link at `name` stay in the folder, whatever the other links are? Only
/// ".." at its start are counted: one after a name may be a step out of another link.
[[nodiscard]] bool stays(std::string_view name, std::string_view to) {
    if (to.empty() || to.starts_with('/')) return false;
    auto deep = std::ranges::count(name, '/');
    bool started = false;
    while (!to.empty()) {
        const auto e = std::min(to.find('/'), to.size());
        const auto p = to.substr(0, e);
        if (p == "..") { if (started || deep-- == 0) return false; }
        else if (!p.empty() && p != ".") started = true;
        to.remove_prefix(std::min(e + 1, to.size()));
    }
    return true;
}

[[nodiscard]] std::string counted(std::size_t n, std::string_view one, std::string_view many) { return std::to_string(n) + " " + std::string(n == 1 ? one : many); }

} // namespace

std::string archive(const std::string& file) {
    std::string out, note;
    std::size_t n = 0;
    try {
        bool more = false;
        note = each(file, For::names, [&](const Item& i, const Body&) {
            if (++n > kMostItems) { more = true; return false; }
            out += i.locked ? 'k' : i.kind == 'h' ? 'f' : i.kind;
            out += '\t' + std::to_string(i.size) + '\t' + i.when + '\t' + i.name;
            if (i.kind == 'l') out += '\t' + shown(i.to);
            out += '\n';
            return true;
        });
        if (more) note = "There is more in it than is listed here.";
    } catch (const Trouble& e) {
        if (n == 0) throw;
        note = e.what();   // what was read of it is still worth seeing
    }
    return note + "\n" + out;
}

std::string extract(const std::string& file, const std::string& folder, const std::string& name) {
    Folder to(folder);
    if (!name.empty()) {
        to.at_most(kMostOpened);
        bool found = false;
        std::string wanted = name;
        for (int again = 0; again < 2 && !found; ++again) {   // (another name of a file before it: that one, then)
            std::string other;
            each(file, For::one, [&](const Item& i, const Body& body) {
                if (i.name != wanted || i.kind == 'd') return true;
                if (i.kind == 'l') throw Trouble("This is only a link to another file.");
                if (i.size > kMostOpened) throw Trouble("This file is " + said_size(i.size) + ": too large to open from here. Extract it first.");
                if (i.kind == 'h') { other = i.to; return false; }
                found = to.write(name, 0400, body);
                if (!found) throw Trouble("This file can't be written where files from archives are kept.");
                return false;
            });
            if (other.empty()) break;
            wanted = other;
        }
        if (!found) throw Trouble("This file isn't in the archive any more.");
        return to.path(name);
    }
    struct Link { std::string name, to; };
    std::vector<Link> links, names;
    std::size_t files = 0, out = 0, failed = 0;
    std::string why;
    const std::string note = each(file, For::all, [&](const Item& i, const Body& body) {
        if (i.kind == 'd') { if (!to.folder(i.name)) ++failed; }
        else if (i.kind == 'l') links.push_back({i.name, i.to});
        else if (i.kind == 'h') names.push_back({i.name, i.to});
        else if (i.locked) ++failed, why = "locked with a password";
        else try { if (to.write(i.name, i.runs ? 0755 : 0644, body)) ++files; else ++failed; } catch (const Damaged&) { ++failed, why = "damaged, or packed in a way that can't be read"; }
        return true;
    });
    for (const auto& l : names) {   // before there are links
        struct stat st{};
        if (to.folder(Folder::above(l.name)) && ::lstat(to.path(l.to).c_str(), &st) == 0 && S_ISREG(st.st_mode) && ::link(to.path(l.to).c_str(), to.path(l.name).c_str()) == 0) ++files; else ++failed;
    }
    std::vector<Link> kept;
    for (auto& l : links) { if (!stays(l.name, l.to)) ++out; else if (to.folder(Folder::above(l.name))) kept.push_back(std::move(l)); else ++failed; }
    for (const auto& l : kept) if (::symlink(l.to.c_str(), to.path(l.name).c_str()) != 0) ++failed;
    std::string said = counted(files, "file", "files") + " extracted";
    if (out != 0) said += ", " + counted(out, "link that led out of the folder", "links that led out of the folder") + " left out";
    if (failed != 0) said += ", " + counted(failed, "file", "files") + " left out" + (why.empty() ? "" : " (" + why + ")");
    if (!note.empty()) said += ". " + note;
    return said;
}

} // namespace eemacs::office
