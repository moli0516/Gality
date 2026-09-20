#pragma once
#include <SFML/Graphics.hpp>
#include <vector>
#include <string>
#include <deque>
#include <functional>
#include <iostream>
#include <algorithm>
#include "../core/AssetPack.hpp"
#include "UITheme.hpp"

class NotificationUI {
public:
    enum class Type {
        Info,       // 藍色，一般資訊
        Success,    // 綠色，成就 / 解鎖
        Warning,    // 黃色，警告
        Error,      // 紅色，錯誤
        Chapter     // 金色，章節標題（全屏中央）
    };

    struct Notification {
        Type type = Type::Info;
        std::string title;
        std::string subtitle;
        float remainingTime = 3.0f;
        float totalTime = 3.0f;
        float slideProgress = 0.0f;   // 0.0 = 隱藏，1.0 = 完全顯示
    };

private:
    sf::Font font;
    bool hasFont = false;
    std::vector<std::uint8_t> fontDataBuffer;

    NotificationStyle style;

    std::deque<Notification> queue;
    std::vector<Notification> active;

    std::function<void(const std::string&)> onSFXCallback;

    static Type parseType(const std::string& str) {
        if (str == "success" || str == "achievement") return Type::Success;
        if (str == "warning")  return Type::Warning;
        if (str == "error")    return Type::Error;
        if (str == "chapter")  return Type::Chapter;
        return Type::Info;
    }

    sf::Color getAccentColor(Type type) const {
        switch (type) {
            case Type::Info:     return style.corner.infoAccentColor;
            case Type::Success:  return style.corner.successAccentColor;
            case Type::Warning:  return style.corner.warningAccentColor;
            case Type::Error:    return style.corner.errorAccentColor;
            case Type::Chapter:  return style.chapter.titleColor;
        }
        return sf::Color::White;
    }

    std::string getSFXKey(Type type) const {
        switch (type) {
            case Type::Info:     return style.sound.info;
            case Type::Success:  return style.sound.success;
            case Type::Warning:  return style.sound.warning;
            case Type::Error:    return style.sound.error;
            case Type::Chapter:  return style.sound.chapter;
        }
        return "click";
    }

    void drawCorner(sf::RenderTarget& target, const Notification& n,
                    float screenWidth, int index) {
        const auto& c = style.corner;

        float cardW = c.width;
        float cardH = n.subtitle.empty() ? c.height : c.heightWithSubtitle;

        float baseY = c.marginY + index * (cardH + c.padding);
        float targetX = screenWidth - cardW - c.marginX;

        float offsetX = (1.0f - n.slideProgress) * (cardW + c.marginX);
        float currentX = targetX + offsetX;

        // ===== 背景 =====
        sf::RectangleShape bg(sf::Vector2f(cardW, cardH));
        bg.setPosition(sf::Vector2f(currentX, baseY));
        sf::Color bgColor = c.bgColor;
        bgColor.a = static_cast<std::uint8_t>(bgColor.a * n.slideProgress);
        bg.setFillColor(bgColor);
        target.draw(bg);

        // ===== 左側強調條 =====
        sf::RectangleShape accent(sf::Vector2f(c.accentWidth, cardH));
        accent.setPosition(sf::Vector2f(currentX, baseY));
        sf::Color accentColor = getAccentColor(n.type);
        accentColor.a = static_cast<std::uint8_t>(accentColor.a * n.slideProgress);
        accent.setFillColor(accentColor);
        target.draw(accent);

        // ===== 標題 =====
        sf::Text title(font, sf::String::fromUtf8(n.title.begin(), n.title.end()), c.titleFontSize);
        sf::Color titleColor = c.titleColor;
        titleColor.a = static_cast<std::uint8_t>(titleColor.a * n.slideProgress);
        title.setFillColor(titleColor);
        title.setPosition(sf::Vector2f(currentX + c.titleOffsetX, baseY + c.titleOffsetY));
        target.draw(title);

        // ===== 副標題 =====
        if (!n.subtitle.empty()) {
            sf::Text subtitle(font, sf::String::fromUtf8(n.subtitle.begin(), n.subtitle.end()), c.subtitleFontSize);
            sf::Color subColor = c.subtitleColor;
            subColor.a = static_cast<std::uint8_t>(subColor.a * n.slideProgress);
            subtitle.setFillColor(subColor);
            subtitle.setPosition(sf::Vector2f(currentX + c.subtitleOffsetX, baseY + c.subtitleOffsetY));
            target.draw(subtitle);
        }
    }

    void drawChapter(sf::RenderTarget& target, const Notification& n,
                     float screenWidth, float screenHeight) {
        const auto& ch = style.chapter;

        // ===== 全屏半透明遮罩 =====
        sf::RectangleShape overlay(sf::Vector2f(screenWidth, screenHeight));
        sf::Color overlayColor = ch.overlayColor;
        overlayColor.a = static_cast<std::uint8_t>(overlayColor.a * n.slideProgress);
        overlay.setFillColor(overlayColor);
        target.draw(overlay);

        // ===== 裝飾線（標題上方） =====
        sf::RectangleShape line(sf::Vector2f(ch.lineWidth, ch.lineHeight));
        line.setPosition(sf::Vector2f(
            (screenWidth - ch.lineWidth) * 0.5f,
            screenHeight * ch.titleCenterY + ch.lineOffsetY
        ));
        sf::Color lineColor = ch.lineColor;
        lineColor.a = static_cast<std::uint8_t>(lineColor.a * n.slideProgress);
        line.setFillColor(lineColor);
        target.draw(line);

        // ===== 標題 =====
        sf::Text title(font, sf::String::fromUtf8(n.title.begin(), n.title.end()), ch.titleFontSize);
        sf::Color titleColor = ch.titleColor;
        titleColor.a = static_cast<std::uint8_t>(titleColor.a * n.slideProgress);
        title.setFillColor(titleColor);
        sf::FloatRect tb = title.getLocalBounds();
        title.setPosition(sf::Vector2f(
            (screenWidth - tb.size.x) * 0.5f,
            screenHeight * ch.titleCenterY
        ));
        target.draw(title);

        // ===== 副標題 =====
        if (!n.subtitle.empty()) {
            sf::Text subtitle(font, sf::String::fromUtf8(n.subtitle.begin(), n.subtitle.end()), ch.subtitleFontSize);
            sf::Color subColor = ch.subtitleColor;
            subColor.a = static_cast<std::uint8_t>(subColor.a * n.slideProgress);
            subtitle.setFillColor(subColor);
            sf::FloatRect sb = subtitle.getLocalBounds();
            subtitle.setPosition(sf::Vector2f(
                (screenWidth - sb.size.x) * 0.5f,
                screenHeight * ch.titleCenterY + ch.subtitleOffsetY
            ));
            target.draw(subtitle);
        }
    }

public:
    NotificationUI() = default;

    bool loadFont(const std::string& fontPath) {
        fontDataBuffer.clear();
        hasFont = false;

        if (AssetPack::readFileFromPak(fontPath, fontDataBuffer, "data.pak") && !fontDataBuffer.empty()) {
            if (font.openFromMemory(fontDataBuffer.data(), fontDataBuffer.size())) {
                hasFont = true;
            }
        } else if (font.openFromFile(fontPath)) {
            hasFont = true;
        }

        if (!hasFont) {
            std::cerr << "[NotificationUI] Failed to load font: " << fontPath << std::endl;
        }
        return hasFont;
    }

    void setStyle(const NotificationStyle& s) {
        style = s;
    }

    void setSFXCallback(std::function<void(const std::string&)> cb) {
        onSFXCallback = cb;
    }

    // ⚠️ 主要入口：發送通知
    void show(Type type, const std::string& title, const std::string& subtitle = "") {
        if (!style.enabled) return;

        Notification n;
        n.type = type;
        n.title = title;
        n.subtitle = subtitle;
        n.totalTime = (type == Type::Chapter) ? style.chapterDuration : style.infoDuration;
        n.remainingTime = n.totalTime;
        n.slideProgress = 0.0f;

        queue.push_back(std::move(n));

        if (onSFXCallback) {
            onSFXCallback(getSFXKey(type));
        }
    }

    // ⚠️ 便捷方法：從字串解析類型
    void show(const std::string& typeStr, const std::string& title, const std::string& subtitle = "") {
        show(parseType(typeStr), title, subtitle);
    }

    void clear() {
        queue.clear();
        active.clear();
    }

    bool hasActive() const {
        return !active.empty() || !queue.empty();
    }

    void update(float dt) {
        if (!style.enabled) return;

        // ===== 從 queue 移動到 active =====
        while (active.size() < static_cast<size_t>(style.maxActive) && !queue.empty()) {
            active.push_back(std::move(queue.front()));
            queue.pop_front();
        }

        // ===== 更新每個 active 通知 =====
        for (auto it = active.begin(); it != active.end(); ) {
            // 滑入
            if (it->slideProgress < 1.0f && it->remainingTime > 0.0f) {
                it->slideProgress += dt / style.slideDuration;
                it->slideProgress = std::min(it->slideProgress, 1.0f);
            }

            // 倒數
            if (it->remainingTime > 0.0f) {
                it->remainingTime -= dt;
            } else {
                // 滑出
                it->slideProgress -= dt / style.slideDuration;
                if (it->slideProgress <= 0.0f) {
                    it = active.erase(it);
                    continue;
                }
            }
            ++it;
        }
    }

    void draw(sf::RenderTarget& target) {
        if (!hasFont || !style.enabled) return;

        float screenWidth = static_cast<float>(target.getSize().x);
        float screenHeight = static_cast<float>(target.getSize().y);

        for (size_t i = 0; i < active.size(); ++i) {
            const auto& n = active[i];

            if (n.type == Type::Chapter) {
                drawChapter(target, n, screenWidth, screenHeight);
            } else {
                drawCorner(target, n, screenWidth, static_cast<int>(i));
            }
        }
    }
};