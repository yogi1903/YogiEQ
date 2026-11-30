#include "VolumeKeyBackend.hpp"
#include <QCoreApplication>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QSocketNotifier>
#include <xcb/xcb.h>
#include <array>
#include <cstdlib>
#include <memory>
#include <vector>

namespace volumekeys {
namespace {
// Standard XF86 multimedia keysyms. XCB returns server-specific keycodes.
constexpr std::array<xcb_keysym_t, 3> symbols{0x1008ff13, 0x1008ff11, 0x1008ff12};
constexpr std::array<Key, 3> actions{Key::Up, Key::Down, Key::Mute};

class LinuxKeys final : public QObject, public Backend {
  public:
    explicit LinuxKeys(Handler handle) : handle_(std::move(handle)) {}
    bool start(QString& description) override {
        stop();
        auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance());
        if (!app) {
            description = tr("Volume keys need a desktop session.");
            return false;
        }
        if (QGuiApplication::platformName() == "xcb" && grabX11()) {
            description = tr("Global X11 volume keys are active.");
            return true;
        }
        releaseX11();
        app->installEventFilter(this);
        description = tr("Volume keys work while YogiEQ has focus. System-wide bindings are controlled "
                         "by the desktop session.");
        return true;
    }
    void stop() override {
        releaseX11();
        if (auto* app = QCoreApplication::instance())
            app->removeEventFilter(this);
    }

  private:
    bool grabX11() {
        connection_ = xcb_connect(nullptr, nullptr);
        if (!connection_ || xcb_connection_has_error(connection_))
            return false;
        auto setup = xcb_get_setup(connection_);
        const auto count = setup->max_keycode - setup->min_keycode + 1;
        auto cookie = xcb_get_keyboard_mapping(connection_, setup->min_keycode, count);
        std::unique_ptr<xcb_get_keyboard_mapping_reply_t, decltype(&std::free)> mapping(
            xcb_get_keyboard_mapping_reply(connection_, cookie, nullptr), std::free);
        if (!mapping)
            return false;
        const auto* syms = xcb_get_keyboard_mapping_keysyms(mapping.get());
        for (int i = 0; i < count; ++i) {
            for (int j = 0; j < mapping->keysyms_per_keycode; ++j) {
                auto sym = syms[i * mapping->keysyms_per_keycode + j];
                for (size_t action = 0; action < symbols.size(); ++action)
                    if (sym == symbols[action])
                        codes_[action] = setup->min_keycode + i;
            }
        }
        for (auto code : codes_)
            if (!code)
                return false;
        for (auto it = xcb_setup_roots_iterator(setup); it.rem; xcb_screen_next(&it)) {
            for (auto code : codes_) {
                auto grab = xcb_grab_key_checked(connection_, 0, it.data->root, XCB_MOD_MASK_ANY, code,
                                                 XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC);
                if (auto* error = xcb_request_check(connection_, grab)) {
                    std::free(error);
                    return false;
                }
            }
        }
        notifier_ = std::make_unique<QSocketNotifier>(xcb_get_file_descriptor(connection_),
                                                      QSocketNotifier::Read);
        connect(notifier_.get(), &QSocketNotifier::activated, this, [this] {
            while (auto* event = xcb_poll_for_event(connection_)) {
                if ((event->response_type & 0x7f) == XCB_KEY_PRESS) {
                    auto* key = reinterpret_cast<xcb_key_press_event_t*>(event);
                    for (size_t i = 0; i < codes_.size(); ++i) {
                        if (key->detail != codes_[i])
                            continue;
                        if (actions[i] != Key::Mute || !lastMute_ || key->time - lastMute_ > 400)
                            handle_(actions[i]);
                        if (actions[i] == Key::Mute)
                            lastMute_ = key->time;
                    }
                }
                std::free(event);
            }
            if (xcb_connection_has_error(connection_))
                notifier_->setEnabled(false);
        });
        return true;
    }
    void releaseX11() {
        notifier_.reset();
        if (connection_)
            xcb_disconnect(connection_); // Releases every grab, including partial sets.
        connection_ = nullptr;
        codes_.fill(0);
        lastMute_ = 0;
    }
    bool eventFilter(QObject*, QEvent* event) override {
        if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease)
            return false;
        auto* key = static_cast<QKeyEvent*>(event);
        Key action;
        switch (key->key()) {
        case Qt::Key_VolumeUp:
            action = Key::Up;
            break;
        case Qt::Key_VolumeDown:
            action = Key::Down;
            break;
        case Qt::Key_VolumeMute:
            action = Key::Mute;
            break;
        default:
            return false;
        }
        if (event->type() == QEvent::KeyPress && (action != Key::Mute || !key->isAutoRepeat()))
            handle_(action);
        return true;
    }
    Handler handle_;
    std::unique_ptr<QSocketNotifier> notifier_;
    xcb_connection_t* connection_{};
    std::array<xcb_keycode_t, 3> codes_{};
    uint32_t lastMute_{};
};
} // namespace

std::unique_ptr<Backend> makeBackend(Handler handler) {
    return std::make_unique<LinuxKeys>(std::move(handler));
}
void configureOverlay(std::uintptr_t) {}
} // namespace volumekeys
