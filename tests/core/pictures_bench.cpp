// eemacs-pictures-bench FILE... — what a picture costs: its own size, then as
// small as a pane shows it (1000 wide), then a thumbnail. The best of five.

#include <eemacs/pictures/pictures.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

int main(int argc, char** argv) {
    namespace pics = eemacs::pictures;
    for (int i = 1; i < argc; ++i) {
        std::ifstream f(argv[i], std::ios::binary);
        const std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(f), {}};
        const auto size = pics::size(b);
        if (!size) { std::printf("%s: not shown\n", argv[i]); continue; }
        std::printf("%s: %s %dx%d", argv[i], pics::name(pics::format(b)).data(), size->first, size->second);
        for (const int w : {0, 1000, 200}) {
            const int h = static_cast<int>(static_cast<long long>(w) * size->second / size->first);
            double best = 1e9;
            int got = 0;
            for (int n = 0; n < 5; ++n) {
                const auto t = std::chrono::steady_clock::now();
                got = pics::decode(b, w, h).w;
                best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
            }
            std::printf("  %d wide %.1f ms", got, best);
        }
        std::printf("\n");
    }
}
