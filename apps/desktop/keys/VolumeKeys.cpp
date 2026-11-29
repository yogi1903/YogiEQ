#include "VolumeKeys.hpp"
#include "VolumeKeyBackend.hpp"

#include <QCursor>
#include <QFont>
#include <QGuiApplication>
#include <QPainter>
#include <QPaintEvent>
#include <QRasterWindow>
#include <QScreen>
#include <QSurfaceFormat>
#include <QTimer>
#include <algorithm>
#include <cmath>

namespace {
class Hud final : public QRasterWindow {
public:
    Hud() {
        setFlags(Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                 Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput);
        QSurfaceFormat format;
        format.setAlphaBufferSize(8);
        setFormat(format);
        resize(289, 47);
        timeout.setSingleShot(true);
        QObject::connect(&timeout, &QTimer::timeout, this, &QWindow::hide);
    }

    void present(double decibels, bool isMuted) {
        level = decibels;
        muted = isMuted;
        QWindow* activeWindow = QGuiApplication::focusWindow();
        QScreen* screen = activeWindow ? activeWindow->screen() : QGuiApplication::screenAt(QCursor::pos());
        if (!screen) screen = QGuiApplication::primaryScreen();
        if (!screen) return;
        setScreen(screen);
        const QRect usable = screen->availableGeometry();
        setPosition(usable.center().x() - width() / 2, usable.bottom() - height() - 38);
        create();
        volumekeys::configureOverlay(winId());
        show();
        update();
        timeout.start(1150);
    }

private:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(QRect(QPoint(), size()), Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.setBrush(QColor(24, 29, 34, 245));
        p.setPen(QColor(71, 78, 86));
        p.drawRoundedRect(QRectF(0.5, 0.5, width() - 1, height() - 1), 8, 8);
        const QColor gold(240, 199, 102);
        const int illuminated = muted ? 0 : qRound(std::clamp((level + 90.0) / 90.0, 0.0, 1.0) * 24.0);
        p.setPen(Qt::NoPen);
        for (int i = 0; i != 24; ++i) {
            p.setBrush(i < illuminated ? gold : QColor(54, 61, 68));
            p.drawRoundedRect(QRectF(17 + i * 6.6, 19, 5.5, 9), 1.3, 1.3);
        }
        QFont font = QGuiApplication::font();
        font.setPixelSize(15);
        font.setWeight(QFont::DemiBold);
        p.setFont(font);
        p.setPen(QColor(237, 239, 241));
        const QString text = muted ? QStringLiteral("Muted") : QString::number(level, 'f', 1) + QStringLiteral(" dB");
        p.drawText(QRect(181, 0, 91, height()), Qt::AlignVCenter | Qt::AlignRight, text);
    }

    QTimer timeout;
    double level = 0;
    bool muted = false;
};
}

struct VolumeKeys::State {
    std::unique_ptr<volumekeys::Backend> backend;
    std::unique_ptr<Hud> hud;
    bool requested = false;
    bool active = false;
    QString description;
    double step = 0.5;
};

VolumeKeys::VolumeKeys(QObject* parent) : QObject(parent), state(std::make_unique<State>()) {
    state->backend = volumekeys::makeBackend([this](volumekeys::Key key) {
        if (!state->active) return;
        if (key == volumekeys::Key::Mute) emit muteRequested();
        else emit adjustRequested(key == volumekeys::Key::Up ? state->step : -state->step);
    });
}

VolumeKeys::~VolumeKeys() { state->backend->stop(); }

void VolumeKeys::setEnabled(bool enabled) {
    if (state->requested == enabled) return;
    state->requested = enabled;
    state->active = false;
    if (enabled) {
        state->active = state->backend->start(state->description);
    } else {
        state->backend->stop();
        if (state->hud) state->hud->hide();
        state->description.clear();
    }
    emit statusChanged();
}

void VolumeKeys::setStep(double decibels) {
    if (std::isfinite(decibels) && decibels > 0.0) state->step = decibels;
}

void VolumeKeys::showLevel(double decibels, bool muted) {
    if (!state->active || !std::isfinite(decibels) || !qobject_cast<QGuiApplication*>(QCoreApplication::instance())) return;
    if (!state->hud) state->hud = std::make_unique<Hud>();
    state->hud->present(decibels, muted);
}

bool VolumeKeys::active() const { return state->active; }
QString VolumeKeys::status() const { return state->description; }
