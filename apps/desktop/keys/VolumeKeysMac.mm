#include "VolumeKeyBackend.hpp"

#import <AppKit/AppKit.h>
#import <ApplicationServices/ApplicationServices.h>
#import <IOKit/hidsystem/ev_keymap.h>
#import <IOKit/hidsystem/IOLLEvent.h>
#include <QString>
#include <QObject>

namespace volumekeys {
namespace {
class MacKeys final : public Backend {
public:
    explicit MacKeys(Handler handler) : handle(std::move(handler)) {}

    bool start(QString& description) override {
        NSDictionary* options = @{(__bridge NSString*)kAXTrustedCheckOptionPrompt : @YES};
        if (!AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef)options)) {
            description = QStringLiteral("Allow YogiEQ in Privacy & Security → Accessibility, then enable volume keys again.");
            return false;
        }
        const CGEventMask mask = CGEventMaskBit(static_cast<CGEventType>(NSEventTypeSystemDefined));
        tap = CGEventTapCreate(kCGSessionEventTap, kCGHeadInsertEventTap, kCGEventTapOptionDefault,
                               mask, &MacKeys::event, this);
        if (!tap) {
            description = QStringLiteral("macOS declined the media-key event tap. Review Accessibility permissions and enable volume keys again.");
            return false;
        }
        source = CFMachPortCreateRunLoopSource(kCFAllocatorDefault, tap, 0);
        if (!source) {
            stop();
            description = QStringLiteral("Could not connect the macOS media-key event tap.");
            return false;
        }
        CFRunLoopAddSource(CFRunLoopGetMain(), source, kCFRunLoopCommonModes);
        CGEventTapEnable(tap, true);
        description = QStringLiteral("System volume keys adjust YogiEQ.");
        return true;
    }

    void stop() override {
        if (tap) CGEventTapEnable(tap, false);
        if (source) {
            CFRunLoopRemoveSource(CFRunLoopGetMain(), source, kCFRunLoopCommonModes);
            CFRelease(source);
            source = nullptr;
        }
        if (tap) {
            CFMachPortInvalidate(tap);
            CFRelease(tap);
            tap = nullptr;
        }
    }

private:
    static CGEventRef event(CGEventTapProxy, CGEventType type, CGEventRef raw, void* ctx) {
        auto& self = *static_cast<MacKeys*>(ctx);
        if (type == kCGEventTapDisabledByTimeout || type == kCGEventTapDisabledByUserInput) {
            if (self.tap) CGEventTapEnable(self.tap, true);
            return raw;
        }
        if (type != static_cast<CGEventType>(NSEventTypeSystemDefined)) return raw;
        NSEvent* native = [NSEvent eventWithCGEvent:raw];
        if (!native || [native subtype] != NX_SUBTYPE_AUX_CONTROL_BUTTONS) return raw;
        const auto data = static_cast<unsigned long>([native data1]);
        Key action;
        switch ((data >> 16) & 0xffff) {
        case NX_KEYTYPE_SOUND_UP: action = Key::Up; break;
        case NX_KEYTYPE_SOUND_DOWN: action = Key::Down; break;
        case NX_KEYTYPE_MUTE: action = Key::Mute; break;
        default: return raw;
        }
        const bool pressed = ((data >> 8) & 0xff) == NX_KEYDOWN;
        const bool repeat = (data & 1) != 0;
        if (pressed && (action != Key::Mute || !repeat)) {
            // Return immediately to the event tap; DSP commands run on the next GUI turn.
            QMetaObject::invokeMethod(&self.relay, [owner = &self, action] {
                if (owner->tap) owner->handle(action);
            }, Qt::QueuedConnection);
        }
        return nullptr;
    }

    Handler handle;
    QObject relay;
    CFMachPortRef tap = nullptr;
    CFRunLoopSourceRef source = nullptr;
};
}

std::unique_ptr<Backend> makeBackend(Handler handle) { return std::make_unique<MacKeys>(std::move(handle)); }
void configureOverlay(std::uintptr_t nativeId) {
    NSView* view = reinterpret_cast<NSView*>(nativeId);
    NSWindow* native = [view window];
    if (!native) return;
    [native setCollectionBehavior:NSWindowCollectionBehaviorCanJoinAllSpaces |
                                  NSWindowCollectionBehaviorFullScreenAuxiliary |
                                  NSWindowCollectionBehaviorStationary |
                                  NSWindowCollectionBehaviorIgnoresCycle];
    [native setLevel:NSStatusWindowLevel];
    [native setIgnoresMouseEvents:YES];
}
}
