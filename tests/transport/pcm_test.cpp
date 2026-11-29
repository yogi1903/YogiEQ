#include "pcm.hpp"
#include <array>
#include <cstdio>
#define CHECK(expr)                                                                                      \
    do {                                                                                                 \
        if (!(expr)) {                                                                                   \
            std::fputs(#expr "\n", stderr);                                                              \
            return 1;                                                                                    \
        }                                                                                                \
    } while (false)
#include <cmath>
#include <cstring>
using namespace eq::io;
int main() {
    for (auto f :
         {Format{48000, 16, 16, false}, Format{44100, 24, 24, false}, Format{48000, 32, 24, false},
          Format{48000, 32, 32, false}, Format{48000, 32, 32, true}, Format{48000, 64, 64, true}}) {
        std::array<std::byte, 32> raw{};
        std::array<double, 4> in{-1, -0.5, 0, 0.75}, back{};
        encode(in, raw.data(), f);
        decode(raw.data(), back, f);
        CHECK(in == back);
    }
    Format padded{48000, 32, 24, false};
    std::uint32_t word = 0xfffffe00U;
    double decoded = 0;
    decode(&word, {&decoded, 1}, padded);
    CHECK(decoded == -2.0 / 8388608);
    double hot = 1.3;
    encode({&hot, 1}, &word, padded);
    CHECK(word == 0x7fffff00U);
    return 0;
}
