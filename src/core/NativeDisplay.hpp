#pragma once
#include <SFML/Window/WindowBase.hpp>
#include <SFML/System/Vector2.hpp>

namespace gality {

struct DisplayInfo {
    int originX = 0;
    int originY = 0;
    unsigned int width = 0;
    unsigned int height = 0;
    bool valid = false;
};

// Returns display geometry in the platform's window-point coordinate space
// for the display currently containing the window, or the main display when
// nativeHandle is null.
DisplayInfo displayInfoForWindow(sf::WindowHandle nativeHandle);

// Places a borderless window over the full display frame. Returns false when
// the platform has no native implementation.
bool applyBorderlessFullscreen(sf::WindowHandle nativeHandle, const DisplayInfo& display);

} // namespace gality
