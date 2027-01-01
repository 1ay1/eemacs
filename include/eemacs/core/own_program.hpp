#pragma once
// eemacs::core — this program's own file: eemacs starts itself again to read a
// document or open a window. (media, which knows no core, has its own.)

#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace eemacs::core {

[[nodiscard]] inline std::string own_program() {
#if defined(__APPLE__)
    char b[4096];
    std::uint32_t n = sizeof b;
    return ::_NSGetExecutablePath(b, &n) == 0 ? std::string(b) : std::string();
#else
    std::error_code ec;
    const auto p = std::filesystem::read_symlink("/proc/self/exe", ec);
    return !ec && std::filesystem::exists(p, ec) ? p.string() : "/proc/self/exe";   // (a new version took its place: this one still runs)
#endif
}

} // namespace eemacs::core
