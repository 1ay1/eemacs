#pragma once
// eemacs::core — one long piece of work done as a few at the same time.

#include <algorithm>
#include <cstddef>
#include <thread>
#include <vector>

namespace eemacs::core {

/// How many pieces a work of `size` is worth cutting into, none smaller than `least`.
[[nodiscard]] inline std::size_t pieces_of(std::size_t size, std::size_t least) {
    return std::clamp<std::size_t>(size / least, 1, std::clamp(std::thread::hardware_concurrency(), 1u, 8u));
}

/// f(0) ... f(n - 1) at the same time; back when all of them are done.
template <class F>
void at_once(std::size_t n, F&& f) {
    std::vector<std::jthread> others;
    for (std::size_t i = 1; i < n; ++i) others.emplace_back([&f, i] { f(i); });
    f(std::size_t{0});
}

} // namespace eemacs::core
