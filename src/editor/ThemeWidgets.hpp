#pragma once

#include <SFML/Graphics.hpp>
#include "../render/LogicalView.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace editorui {

inline sf::String toSfString(const std::string& text) {
    return sf::String::fromUtf8(text.begin(), text.end());
}

inline sf::FloatRect makeRect(float x, float y, float w, float h) {
    return sf::FloatRect(sf::Vector2f(x, y), sf::Vector2f(w, h));
}

inline bool contains(const sf::FloatRect& r, sf::Vector2f p) {
    return r.contains(p);
}

// Converts editor logical panel coordinates to the 1920x1080 preview canvas.
inline sf::Vector2f mapPreviewPanelToDesign(sf::Vector2f panelPoint,
                                            const sf::FloatRect& displayRect) {
    if (displayRect.size.x <= 0.0f || displayRect.size.y <= 0.0f) {
        return sf::Vector2f(0.0f, 0.0f);
    }
    const float sx = gality::kLogicalWidthF / displayRect.size.x;
    const float sy = gality::kLogicalHeightF / displayRect.size.y;
    return sf::Vector2f((panelPoint.x - displayRect.position.x) * sx,
                        (panelPoint.y - displayRect.position.y) * sy);
}

// Inverse of mapPreviewPanelToDesign, used to draw design-space handles.
inline sf::Vector2f mapPreviewDesignToPanel(sf::Vector2f designPoint,
                                            const sf::FloatRect& displayRect) {
    if (displayRect.size.x <= 0.0f || displayRect.size.y <= 0.0f) {
        return sf::Vector2f(0.0f, 0.0f);
    }
    const float sx = displayRect.size.x / gality::kLogicalWidthF;
    const float sy = displayRect.size.y / gality::kLogicalHeightF;
    return sf::Vector2f(displayRect.position.x + designPoint.x * sx,
                        displayRect.position.y + designPoint.y * sy);
}

inline sf::FloatRect mapPreviewDesignRectToPanel(const sf::FloatRect& designRect,
                                                 const sf::FloatRect& displayRect) {
    sf::Vector2f topLeft = mapPreviewDesignToPanel(designRect.position, displayRect);
    sf::Vector2f size(designRect.size.x * displayRect.size.x / gality::kLogicalWidthF,
                      designRect.size.y * displayRect.size.y / gality::kLogicalHeightF);
    return sf::FloatRect(topLeft, size);
}

inline void drawRect(sf::RenderTarget& target, const sf::FloatRect& rect,
                     sf::Color fill,
                     sf::Color outline = sf::Color::Transparent,
                     float outlineThickness = 0.0f) {
    sf::RectangleShape shape(rect.size);
    shape.setPosition(rect.position);
    shape.setFillColor(fill);
    if (outlineThickness > 0.0f) {
        shape.setOutlineThickness(outlineThickness);
        shape.setOutlineColor(outline);
    }
    target.draw(shape);
}

inline void drawText(sf::RenderTarget& target, const sf::Font& font,
                     const std::string& text, sf::Vector2f pos,
                     unsigned int size, sf::Color color) {
    sf::Text t(font, toSfString(text), size);
    t.setFillColor(color);
    t.setPosition(pos);
    target.draw(t);
}

inline sf::Vector2f measureText(const sf::Font& font, const std::string& text,
                                unsigned int size) {
    sf::Text t(font, toSfString(text), size);
    auto bounds = t.getLocalBounds();
    return sf::Vector2f(bounds.size.x, bounds.size.y);
}

inline std::string colorToHex(const std::array<int, 4>& c) {
    std::ostringstream ss;
    ss << '#';
    for (int i = 0; i < 4; ++i) {
        ss << std::uppercase << std::hex << std::setw(2) << std::setfill('0')
           << std::clamp(c[i], 0, 255);
    }
    return ss.str();
}

inline int hexNibble(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

inline bool hexToColor(const std::string& input, std::array<int, 4>& out, bool& hasAlpha) {
    std::string s = input;
    if (!s.empty() && s[0] == '#') s.erase(s.begin());
    if (s.size() != 6 && s.size() != 8) return false;
    std::array<int, 4> c = {0, 0, 0, 255};
    for (std::size_t i = 0; i < s.size(); i += 2) {
        int hi = hexNibble(s[i]);
        int lo = hexNibble(s[i + 1]);
        if (hi < 0 || lo < 0) return false;
        c[i / 2] = hi * 16 + lo;
    }
    hasAlpha = (s.size() == 8);
    out = c;
    return true;
}

inline bool parseNumber(const std::string& input, double& out) {
    if (input.empty()) return false;
    try {
        std::size_t consumed = 0;
        double value = std::stod(input, &consumed);
        if (consumed != input.size() || !std::isfinite(value)) return false;
        out = value;
        return true;
    } catch (...) {
        return false;
    }
}

inline std::string formatNumber(double value, bool integerOnly) {
    if (integerOnly) {
        return std::to_string(static_cast<long long>(std::llround(value)));
    }
    double rounded = std::round(value * 100.0) / 100.0;
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2) << rounded;
    std::string s = ss.str();
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    if (s == "-0") s = "0";
    return s;
}

inline void drawSlider(sf::RenderTarget& target, const sf::Font& /*font*/,
                       const sf::FloatRect& trackRect, float ratio,
                       sf::Color fillColor) {
    ratio = std::clamp(ratio, 0.0f, 1.0f);
    drawRect(target, trackRect, sf::Color(45, 50, 64, 255), sf::Color(80, 90, 110, 255), 1.0f);
    sf::FloatRect fillRect = trackRect;
    fillRect.size.x *= ratio;
    drawRect(target, fillRect, fillColor);
    float knobW = 10.0f;
    float knobX = trackRect.position.x + ratio * std::max(0.0f, trackRect.size.x - knobW);
    drawRect(target, makeRect(knobX, trackRect.position.y - 2.0f, knobW, trackRect.size.y + 4.0f),
             sf::Color(220, 226, 240, 255), sf::Color(90, 100, 125, 255), 1.0f);
}

inline void drawCheckbox(sf::RenderTarget& target, const sf::FloatRect& box, bool checked) {
    drawRect(target, box, checked ? sf::Color(80, 130, 220, 255) : sf::Color(30, 34, 44, 255),
             sf::Color(120, 132, 158, 255), 1.5f);
    if (checked) {
        sf::FloatRect inner = box;
        inner.position.x += 4.0f;
        inner.position.y += 4.0f;
        inner.size.x -= 8.0f;
        inner.size.y -= 8.0f;
        drawRect(target, inner, sf::Color(240, 246, 255, 255));
    }
}

inline void drawTextField(sf::RenderTarget& target, const sf::Font& font,
                          const sf::FloatRect& rect, const std::string& text,
                          bool focused, unsigned int fontSize = 15) {
    drawRect(target, rect, focused ? sf::Color(28, 34, 48, 255) : sf::Color(22, 25, 34, 255),
             focused ? sf::Color(120, 175, 255, 255) : sf::Color(75, 84, 104, 255),
             focused ? 2.0f : 1.0f);
    drawText(target, font, text, sf::Vector2f(rect.position.x + 6.0f, rect.position.y + 4.0f),
             fontSize, sf::Color(230, 235, 245, 255));
    if (focused) {
        sf::Vector2f textSize = measureText(font, text, fontSize);
        float cx = rect.position.x + 8.0f + textSize.x;
        drawRect(target, makeRect(cx, rect.position.y + 4.0f, 1.5f, rect.size.y - 8.0f),
                 sf::Color(220, 235, 255, 255));
    }
}

inline void drawDropdownBox(sf::RenderTarget& target, const sf::Font& font,
                            const sf::FloatRect& rect, const std::string& value,
                            bool open, unsigned int fontSize = 15) {
    drawRect(target, rect, sf::Color(22, 25, 34, 255),
             open ? sf::Color(120, 175, 255, 255) : sf::Color(75, 84, 104, 255),
             open ? 2.0f : 1.0f);
    drawText(target, font, value, sf::Vector2f(rect.position.x + 6.0f, rect.position.y + 4.0f),
             fontSize, sf::Color(230, 235, 245, 255));
    float ax = rect.position.x + rect.size.x - 18.0f;
    float ay = rect.position.y + rect.size.y * 0.5f - 3.0f;
    drawRect(target, makeRect(ax, ay, 10.0f, 2.0f), sf::Color(180, 190, 210, 255));
    drawRect(target, makeRect(ax + 2.0f, ay + 3.0f, 6.0f, 2.0f), sf::Color(180, 190, 210, 255));
}

inline void drawButton(sf::RenderTarget& target, const sf::Font& font,
                       const sf::FloatRect& rect, const std::string& label,
                       bool hovered = false, bool enabled = true,
                       unsigned int fontSize = 15) {
    sf::Color fill = enabled ? (hovered ? sf::Color(72, 92, 138, 255) : sf::Color(46, 56, 78, 255))
                             : sf::Color(38, 40, 46, 255);
    sf::Color outline = enabled ? (hovered ? sf::Color(140, 180, 255, 255) : sf::Color(85, 96, 120, 255))
                                : sf::Color(70, 72, 78, 255);
    drawRect(target, rect, fill, outline, 1.5f);
    sf::Vector2f textSize = measureText(font, label, fontSize);
    drawText(target, font, label,
             sf::Vector2f(rect.position.x + (rect.size.x - textSize.x) * 0.5f,
                          rect.position.y + (rect.size.y - textSize.y) * 0.5f - 2.0f),
             fontSize, enabled ? sf::Color(235, 240, 250, 255) : sf::Color(135, 140, 150, 255));
}

inline void drawPanel(sf::RenderTarget& target, const sf::FloatRect& rect,
                      sf::Color fill = sf::Color(16, 18, 24, 245),
                      sf::Color outline = sf::Color(70, 80, 102, 220)) {
    drawRect(target, rect, fill, outline, 1.5f);
}

} // namespace editorui
