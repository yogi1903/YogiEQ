#include "VolumeKeyBackend.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <QAbstractNativeEventFilter>
#include <QByteArray>
#include <QCoreApplication>
#include <QString>
#include <array>

namespace volumekeys {
namespace {
// Register only the three consumer volume controls. The OS delivers their
// WM_HOTKEY messages on Qt's GUI message loop.
constexpr std::array<UINT, 3> keys{VK_VOLUME_UP, VK_VOLUME_DOWN, VK_VOLUME_MUTE};
constexpr std::array<Key, 3> actions{Key::Up, Key::Down, Key::Mute};
constexpr int firstId = 0x5170;

class WindowsKeys final : public QAbstractNativeEventFilter, public Backend {
public:
    explicit WindowsKeys(Handler handler) : handle(std::move(handler)) {}

    bool start(QString& description) override {
        if (!QCoreApplication::instance()) {
            description = QStringLiteral("Volume keys need a desktop session.");
            return false;
        }
        for (int i = 0; i < int(keys.size()); ++i) {
            const UINT modifiers = keys[i] == VK_VOLUME_MUTE ? MOD_NOREPEAT : 0;
            if (!RegisterHotKey(nullptr, firstId + i, modifiers, keys[i])) {
                const auto error = GetLastError();
                stop();
                description = error == ERROR_HOTKEY_ALREADY_REGISTERED
                    ? QStringLiteral("Another program is using the volume keys. Release its shortcut and enable volume keys again.")
                    : QStringLiteral("Windows could not register the volume keys (error %1).").arg(error);
                return false;
            }
            ++registered;
        }
        QCoreApplication::instance()->installNativeEventFilter(this);
        description = QStringLiteral("System volume keys adjust YogiEQ.");
        return true;
    }

    void stop() override {
        if (auto* app = QCoreApplication::instance()) app->removeNativeEventFilter(this);
        while (registered > 0) UnregisterHotKey(nullptr, firstId + --registered);
    }

    bool nativeEventFilter(const QByteArray&, void* raw, qintptr* result) override {
        auto* message = static_cast<MSG*>(raw);
        if (message->message != WM_HOTKEY || message->wParam < firstId || message->wParam >= firstId + registered) return false;
        const auto index = int(message->wParam - firstId);
        if (HIWORD(message->lParam) != keys[index]) return false;
        handle(actions[index]);
        if (result) *result = 0;
        return true;
    }
private:
    Handler handle;
    int registered = 0;
};
}

std::unique_ptr<Backend> makeBackend(Handler handle) { return std::make_unique<WindowsKeys>(std::move(handle)); }
void configureOverlay(std::uintptr_t nativeId) {
    auto native = reinterpret_cast<HWND>(nativeId);
    const auto style = GetWindowLongPtrW(native, GWL_EXSTYLE);
    SetWindowLongPtrW(native, GWL_EXSTYLE, style | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT);
    SetWindowPos(native, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
}
}
