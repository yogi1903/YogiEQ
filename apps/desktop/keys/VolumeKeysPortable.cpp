#include "VolumeKeyBackend.hpp"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QObject>
#include <QString>

namespace volumekeys {
namespace {
class FocusedKeys final : public QObject, public Backend {
public:
    explicit FocusedKeys(Handler handler) : handle(std::move(handler)) {}

    bool start(QString& description) override {
        auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance());
        if (!app) {
            description = tr("Volume keys need a desktop session.");
            return false;
        }
        app->installEventFilter(this);
        description = tr("Volume keys work while YogiEQ has focus.");
        return true;
    }

    void stop() override {
        if (auto* app = QCoreApplication::instance()) app->removeEventFilter(this);
    }

    bool eventFilter(QObject*, QEvent* event) override {
        if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease) return false;
        const auto* key = static_cast<QKeyEvent*>(event);
        Key action;
        switch (key->key()) {
        case Qt::Key_VolumeUp: action = Key::Up; break;
        case Qt::Key_VolumeDown: action = Key::Down; break;
        case Qt::Key_VolumeMute: action = Key::Mute; break;
        default: return false;
        }
        if (event->type() == QEvent::KeyPress && (action != Key::Mute || !key->isAutoRepeat())) handle(action);
        return true;
    }
private:
    Handler handle;
};
}

std::unique_ptr<Backend> makeBackend(Handler handle) { return std::make_unique<FocusedKeys>(std::move(handle)); }
void configureOverlay(std::uintptr_t) {}
}
