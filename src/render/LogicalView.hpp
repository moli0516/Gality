#pragma once
#include <SFML/Graphics.hpp>
#include <algorithm>

namespace gality {

inline constexpr unsigned int kLogicalWidth = 1920;
inline constexpr unsigned int kLogicalHeight = 1080;
inline constexpr float kLogicalWidthF = static_cast<float>(kLogicalWidth);
inline constexpr float kLogicalHeightF = static_cast<float>(kLogicalHeight);
inline constexpr float kLogicalCenterX = kLogicalWidthF * 0.5f;
inline constexpr float kLogicalCenterY = kLogicalHeightF * 0.5f;

inline sf::Vector2u logicalSize() {
    return sf::Vector2u(kLogicalWidth, kLogicalHeight);
}

inline sf::View calculateLetterboxView(sf::Vector2u windowSize) {
    float targetRatio = static_cast<float>(kLogicalWidth) / static_cast<float>(kLogicalHeight);

    sf::View view(sf::FloatRect(
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(static_cast<float>(kLogicalWidth), static_cast<float>(kLogicalHeight))
    ));

    if (windowSize.x == 0 || windowSize.y == 0) {
        return view;
    }

    float windowRatio = static_cast<float>(windowSize.x) / static_cast<float>(windowSize.y);

    if (windowRatio >= targetRatio) {
        float viewportWidth = targetRatio / windowRatio;
        float viewportX = (1.0f - viewportWidth) * 0.5f;
        view.setViewport(sf::FloatRect(sf::Vector2f(viewportX, 0.0f), sf::Vector2f(viewportWidth, 1.0f)));
    } else {
        float viewportHeight = windowRatio / targetRatio;
        float viewportY = (1.0f - viewportHeight) * 0.5f;
        view.setViewport(sf::FloatRect(sf::Vector2f(0.0f, viewportY), sf::Vector2f(1.0f, viewportHeight)));
    }

    return view;
}

} // namespace gality
