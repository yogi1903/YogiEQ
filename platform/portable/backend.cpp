#include "device.hpp"
#include <stdexcept>
namespace eq::io {
class PortableBackend final : public DeviceBackend {
public:
    std::vector<Device> devices() override { return {}; }
    void start(const RouteConfig&,Render,void*) override { throw std::runtime_error(status()); }
    void stop() noexcept override {}
    std::string status() override { return "Offline editor · native audio devices require Windows or macOS"; }
};
std::unique_ptr<DeviceBackend> makeBackend() {return std::make_unique<PortableBackend>();}
}

