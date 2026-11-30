#pragma once

#include <cstdint>
#include <functional>
#include <memory>

class QString;

namespace volumekeys {
enum class Key { Up, Down, Mute };
using Handler = std::function<void(Key)>;

class Backend {
public:
    virtual ~Backend() = default;
    virtual bool start(QString& description) = 0;
    virtual void stop() = 0;
};

std::unique_ptr<Backend> makeBackend(Handler handler);
void configureOverlay(std::uintptr_t nativeId);
}
