#include "device.hpp"
#include <chrono>
#include <cstdio>
#include <thread>

int main() {
    using namespace std::chrono_literals;
    auto backend = eq::io::makeBackend();
    eq::io::RouteConfig route;
    // A clean test runner has no WaveRT bridge. Tone should still reach WASAPI
    // endpoint resolution, where this deliberately missing endpoint fails.
    route.device = "{0.0.0.00000000}.{ffffffff-ffff-ffff-ffff-ffffffffffff}";
    route.toneActive = true;
    backend->start(route, [](void*, const eq::io::AudioBlock&) noexcept {}, nullptr);
    const auto deadline = std::chrono::steady_clock::now() + 4s;
    do {
        if (backend->status().starts_with("Selected DAC is disconnected"))
            return 0;
        std::this_thread::sleep_for(20ms);
    } while (std::chrono::steady_clock::now() < deadline);
    std::fprintf(stderr, "Tone did not attempt to open the selected endpoint: %s\n",
                 backend->status().c_str());
    return 1;
}
