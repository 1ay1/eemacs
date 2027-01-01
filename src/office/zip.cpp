#include "zip.hpp"

#include <eemacs/pictures/inflate.hpp>

#include <algorithm>
#include <cctype>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace eemacs::office {

File::File(const std::string& name) {
    const int fd = ::open(name.c_str(), O_RDONLY | O_CLOEXEC);
    struct stat st{};
    if (fd < 0 || ::fstat(fd, &st) != 0) { if (fd >= 0) ::close(fd); throw Trouble("This file can't be opened."); }
    if (!S_ISREG(st.st_mode)) { ::close(fd); throw Trouble("This isn't a file that can be read."); }
    if (st.st_size > 0) {
        void* const p = ::mmap(nullptr, static_cast<std::size_t>(st.st_size), PROT_READ, MAP_PRIVATE, fd, 0);
        if (p != MAP_FAILED) all_ = {static_cast<const std::uint8_t*>(p), static_cast<std::size_t>(st.st_size)};
    }
    ::close(fd);
    if (st.st_size > 0 && all_.empty()) throw Trouble("This file can't be read.");
}

File::~File() {
    if (!all_.empty()) ::munmap(const_cast<std::uint8_t*>(all_.data()), all_.size());
}

Zip::Zip(Bytes b) : b_(b) {
    directory();
    if (entries_.empty()) walk();
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        std::ranges::replace(entries_[i].name, '\\', '/');
        by_name_.emplace(entries_[i].name, i);
    }
}

void Zip::directory() {
    if (b_.size() < 22) return;
    std::size_t end = b_.size() - 22;
    const std::size_t stop = end > 65535 ? end - 65535 : 0;
    while (le32(b_, end) != 0x06054b50) { if (end == stop) return; --end; }
    std::uint64_t at = le32(b_, end + 16), n = le16(b_, end + 10);
    if (end >= 20 && le32(b_, end - 20) == 0x07064b50) {   // the large kind
        const std::uint64_t z = le64(b_, end - 20 + 8);
        if (z < b_.size() && le32(b_, z) == 0x06064b50) n = le64(b_, z + 32), at = le64(b_, z + 48);
    } else if (const std::uint64_t size = le32(b_, end + 12); size <= end && end - size != at && le32(b_, end - size) == 0x02014b50) {
        at = end - size;   // something was put before the archive
    }
    const std::uint64_t moved = at >= le32(b_, end + 16) ? at - le32(b_, end + 16) : 0;
    for (std::uint64_t i = 0; i < n && at < b_.size() && b_.size() - at >= 46 && le32(b_, at) == 0x02014b50; ++i) {
        Entry e;
        e.locked = (le16(b_, at + 8) & 1) != 0;
        e.method = le16(b_, at + 10);
        e.when = le16(b_, at + 12) | le16(b_, at + 14) << 16;
        e.packed = le32(b_, at + 20);
        e.size = le32(b_, at + 24);
        e.at = le32(b_, at + 42);
        const std::size_t name = le16(b_, at + 28), more = le16(b_, at + 30), note = le16(b_, at + 32);
        e.name = text(part(b_, at + 46, name));
        for (std::size_t x = at + 46 + name, x_end = x + more; x + 4 <= x_end; x += 4 + le16(b_, x + 2)) {
            if (le16(b_, x) != 1) continue;
            std::size_t v = x + 4;
            for (std::uint64_t* f : {&e.size, &e.packed, &e.at}) if (*f == 0xffffffff) *f = le64(b_, v), v += 8;
        }
        if (e.at != 0xffffffff && moved != 0 && le32(b_, e.at) != 0x04034b50) e.at += moved;
        at += 46 + name + more + note;
        entries_.push_back(std::move(e));
    }
}

void Zip::walk() {
    for (std::size_t at = 0; at + 30 <= b_.size() && le32(b_, at) == 0x04034b50;) {
        Entry e;
        const std::uint32_t flags = le16(b_, at + 6);
        e.locked = (flags & 1) != 0;
        e.method = le16(b_, at + 8);
        e.when = le16(b_, at + 10) | le16(b_, at + 12) << 16;
        e.packed = le32(b_, at + 18);
        e.size = le32(b_, at + 22);
        e.at = at;
        const std::size_t name = le16(b_, at + 26), more = le16(b_, at + 28), data = at + 30 + name + more;
        e.name = text(part(b_, at + 30, name));
        std::size_t next = data + e.packed;
        if ((flags & 8) != 0 && e.packed == 0) {   // its size comes after it: up to the next header
            next = data;
            while (next + 4 <= b_.size() && le32(b_, next) != 0x04034b50 && le32(b_, next) != 0x02014b50) ++next;
            if (next + 4 > b_.size()) next = b_.size();
            e.packed = next > data ? next - data : 0;
            e.size = std::min<std::uint64_t>(e.packed * 1032, kMost);
        }
        entries_.push_back(std::move(e));
        at = next;
    }
}

const Zip::Entry* Zip::find(std::string_view name) const {
    while (name.starts_with('/')) name.remove_prefix(1);
    if (const auto it = by_name_.find(name); it != by_name_.end()) return &entries_[it->second];
    // some programs write [content_types].xml, or Word/Document.xml
    const auto same = [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); };
    if (entries_.size() > 20000) return nullptr;
    const auto it = std::ranges::find_if(entries_, [&](const Entry& e) { return std::ranges::equal(e.name, name, same); });
    return it == entries_.end() ? nullptr : &*it;
}

std::string Zip::read(const Entry& e, std::size_t most) const {
    if (e.locked || e.at >= b_.size() || le32(b_, e.at) != 0x04034b50) return {};
    const std::size_t data = e.at + 30 + le16(b_, e.at + 26) + le16(b_, e.at + 28);
    const Bytes in = part(b_, data, e.packed);
    std::string out;
    if (e.method == 0) out = text(in.first(std::min({in.size(), most, left_})));
    else if (e.method == 8) {
        // DEFLATE makes 1032 bytes of one at the very most: a size beyond that is a lie
        const std::uint64_t room = std::min<std::uint64_t>({e.size, most, left_, static_cast<std::uint64_t>(in.size()) * 1032 + 64});
        out.resize(room);
        // (inflate skips a zlib header: here the end of the name is where that would be)
        out.resize(pictures::inflate(part(b_, data - 2, in.size() + 2), {reinterpret_cast<std::uint8_t*>(out.data()), out.size()}));
    }
    left_ -= std::min(left_, out.size());
    return out;
}

std::string beside(std::string_view from, std::string_view target) {
    std::string whole;
    if (!target.starts_with('/')) whole = from.substr(0, from.rfind('/') == from.npos ? 0 : from.rfind('/') + 1);
    whole += target;
    std::vector<std::string_view> parts;
    for (std::string_view s = whole; !s.empty();) {
        const auto e = std::min(s.find('/'), s.size());
        const auto p = s.substr(0, e);
        if (p == "..") { if (!parts.empty()) parts.pop_back(); }
        else if (!p.empty() && p != ".") parts.push_back(p);
        s.remove_prefix(std::min(e + 1, s.size()));
    }
    std::string out;
    for (const auto p : parts) out += (out.empty() ? "" : "/"), out += p;
    return out;
}

} // namespace eemacs::office
