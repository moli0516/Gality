#include "NativeDisplay.hpp"

#if defined(__APPLE__)
#import <AppKit/AppKit.h>
#include <algorithm>
#include <cmath>

namespace gality {

namespace {

NSWindow* windowFromHandle(sf::WindowHandle nativeHandle) {
    if (!nativeHandle) {
        return nil;
    }
    id object = (__bridge id)nativeHandle;
    if ([object isKindOfClass:[NSWindow class]]) {
        return static_cast<NSWindow*>(object);
    }
    if ([object isKindOfClass:[NSView class]]) {
        return [static_cast<NSView*>(object) window];
    }
    return nil;
}

} // namespace

DisplayInfo displayInfoForWindow(sf::WindowHandle nativeHandle) {
    @autoreleasepool {
        NSWindow* window = windowFromHandle(nativeHandle);
        NSScreen* screen = window ? [window screen] : nil;
        if (!screen) {
            screen = [NSScreen mainScreen];
        }
        if (!screen) {
            return {};
        }

        const NSRect frame = [screen frame];
        DisplayInfo info;
        info.originX = static_cast<int>(std::lround(frame.origin.x));
        info.originY = static_cast<int>(std::lround(frame.origin.y));
        info.width = static_cast<unsigned int>(std::max(0.0, std::round(frame.size.width)));
        info.height = static_cast<unsigned int>(std::max(0.0, std::round(frame.size.height)));
        info.valid = info.width > 0 && info.height > 0;
        return info;
    }
}

bool applyBorderlessFullscreen(sf::WindowHandle nativeHandle, const DisplayInfo& display) {
    if (!display.valid) {
        return false;
    }

    @autoreleasepool {
        NSWindow* window = windowFromHandle(nativeHandle);
        if (!window) {
            return false;
        }

        const NSRect frame = NSMakeRect(
            static_cast<CGFloat>(display.originX),
            static_cast<CGFloat>(display.originY),
            static_cast<CGFloat>(display.width),
            static_cast<CGFloat>(display.height)
        );
        [window setLevel:NSMainMenuWindowLevel + 1];
        [window setHidesOnDeactivate:YES];
        [window setFrame:frame display:YES];
        return true;
    }
}

} // namespace gality
#endif
