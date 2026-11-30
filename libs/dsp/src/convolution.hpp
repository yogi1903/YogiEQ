#pragma once
#include <memory>

namespace eq {
struct Impulse;
namespace detail {

class Convolver {
public:
    Convolver(const Impulse* impulse, bool swap);
    ~Convolver();
    Convolver(Convolver&&) noexcept;
    Convolver& operator=(Convolver&&) noexcept;
    void process(double& left, double& right) noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
}
