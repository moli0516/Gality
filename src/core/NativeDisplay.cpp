#include "NativeDisplay.hpp"

#if !defined(__APPLE__) || defined(__EMSCRIPTEN__)
namespace gality {

DisplayInfo displayInfoForWindow(sf::WindowHandle /*nativeHandle*/) {
    return {};
}

bool applyBorderlessFullscreen(sf::WindowHandle /*nativeHandle*/, const DisplayInfo& /*display*/) {
    return false;
}

} // namespace gality
#endif
