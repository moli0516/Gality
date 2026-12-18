#pragma once
#include <SFML/Graphics.hpp>
#include <SFML/Audio.hpp>
#include <string>
#include <vector>
#include <sstream>
#include <memory>
#include <algorithm>
#include <unordered_set>
#include <functional>
#include <cmath>
#include <cstdlib>
#include "UITheme.hpp"
#include "NineSliceSprite.hpp"
#include "../core/ConfigManager.hpp"
#include "../core/AssetPack.hpp"
#include "../core/FontManager.hpp"
#include "../core/InputBinding.hpp"

// ============================================================================
// 排版與富文字標籤資料結構
// ============================================================================
struct GlyphStyle {
    sf::Color color = sf::Color::White;
    bool isShaking = false;
    bool isGlitching = false;
    bool isWaving = false;
    bool isRainbow = false;
    float customSpeed = -1.0f;
};

struct FormattedGlyph {
    char32_t codepoint = 0;
    sf::Vector2f position{0.0f, 0.0f};
    float advance = 0.0f;
    GlyphStyle style;
    float pauseDuration = 0.0f;
    float glitchSeed = 0.0f;
};

// ============================================================================
// DialogueBox
// ============================================================================
class DialogueBox {
public:
    enum class ButtonAction {
        None,
        Auto,
        Skip,
        Backlog,
        Save,
        Load,
        Hide,
        Menu
    };

private:
    // ===== 對話框本體 =====
    sf::RectangleShape boxShape;
    sf::RectangleShape nameBoxShape;

    // ⚠️ 改為指標，由 FontManager 持有
    const sf::Font* fontPtr = nullptr;

    sf::Text nameText;

    // 九宮格
    NineSliceSprite boxNineSlice;
    NineSliceSprite nameBoxNineSlice;
    std::shared_ptr<sf::Texture> boxTexture;
    std::shared_ptr<sf::Texture> nameBoxTexture;
    std::shared_ptr<sf::Texture> buttonNormalTexture;
    std::shared_ptr<sf::Texture> buttonHoverTexture;

    std::vector<std::uint8_t> soundDataBuffer;

    std::vector<FormattedGlyph> glyphs;
    size_t totalCharCount = 0;
    size_t visibleCharCount = 0;

    sf::Clock timer;
    sf::Clock glitchClock;
    sf::Clock animationClock;
    float currentPauseRemaining = 0.0f;
    bool isCompleted = false;

    sf::SoundBuffer typeBuffer;
    std::unique_ptr<sf::Sound> typeSound;
    bool hasSound = false;

    DialogueBoxStyle style;

    // ===== 功能按鈕 =====
    struct FunctionButton {
        sf::RectangleShape shape;
        std::unique_ptr<sf::Text> text;
        NineSliceSprite normalNine;
        NineSliceSprite hoverNine;
        std::string id;
        ButtonAction action = ButtonAction::None;
        bool isHovered = false;
        bool isActive = false;
    };
    std::vector<FunctionButton> functionButtons;
    DialogueButtonsStyle buttonsStyle;
    bool buttonsEnabled = false;

    // ===== 原始文字快取（用於設定變更時重新排版） =====
    std::string rawSpeakerText;
    std::string rawBodyText;

    // ===== 模式狀態 =====
    bool autoMode = false;
    float autoDelay = 1.5f;
    float autoTimer = 0.0f;

    bool skipHeld = false;
    float skipTimer = 0.0f;
    float skipInterval = 0.05f;
    float skipWarmup = 0.0f;
    const float skipWarmupDuration = 0.15f;

    bool hiddenMode = false;

    // ⚠️ 強制觀看
    bool isForcedRead = false;
    float forcedWaitRemaining = 0.0f;

    // ===== 回呼 =====
    std::function<void()> onBacklogCallback;
    std::function<void()> onSaveCallback;
    std::function<void()> onLoadCallback;
    std::function<void()> onMenuCallback;
    std::function<void()> onAdvanceCallback;
    std::function<void(const std::string&)> onSFXCallback;

        std::unordered_set<std::string> readNodes;
    std::string currentReadKey;

    // ⚠️ 新增：行距（從 ConfigManager 讀）
    float currentLineSpacing = 1.4f;

    // ⚠️ 新增：設定變更時重建
    float lastAppliedFontSize = 0.0f;
    float lastAppliedLineSpacing = 0.0f;
    bool  lastAppliedTextShadow = false;
    bool  lastAppliedTextOutline = false;
    float lastAppliedTextBgOpacity = 0.0f;

    // ------------------------------------------------------------------------
    // 取得目前字型（安全 fallback）
    // ------------------------------------------------------------------------
    const sf::Font& getFont() const {
        if (fontPtr) return *fontPtr;
        return FontManager::instance().getFont();
    }

    // ------------------------------------------------------------------------
    // 載入紋理
    // ------------------------------------------------------------------------
    std::shared_ptr<sf::Texture> loadTexture(const std::string& path) {
        auto tex = std::make_shared<sf::Texture>();
        std::vector<std::uint8_t> bytes;
        if (AssetPack::readFileFromPak(path, bytes, "data.pak") && !bytes.empty()) {
            if (tex->loadFromMemory(bytes.data(), bytes.size())) {
                tex->setSmooth(true);
                return tex;
            }
        }
        if (tex->loadFromFile(path)) {
            tex->setSmooth(true);
            return tex;
        }
        std::cerr << "[DialogueBox] Failed to load texture: " << path << std::endl;
        return nullptr;
    }

    // ------------------------------------------------------------------------
    // CJK 避頭尾禁則
    // ------------------------------------------------------------------------
    static bool isProhibitedAtLineStart(char32_t cp) {
        static const std::unordered_set<char32_t> prohibited = {
            U'，', U'。', U'！', U'？', U'：', U'；', U'、', U'）', U'」', U'』',
            U'”', U'’', U'>', U'·', U'…', U'—', U'~', U'～',
            U',', U'.', U'!', U'?', U':', U';', U')', U']', U'}'
        };
        return prohibited.find(cp) != prohibited.end();
    }

    static bool isProhibitedAtLineEnd(char32_t cp) {
        static const std::unordered_set<char32_t> prohibited = {
            U'（', U'「', U'『', U'“', U'‘', U'《', U'<', U'(', U'[', U'{'
        };
        return prohibited.find(cp) != prohibited.end();
    }

    sf::Color hexToColor(const std::string& hexStr) {
        std::string hex = hexStr;
        if (!hex.empty() && hex[0] == '#') hex = hex.substr(1);
        if (hex.size() != 6) return sf::Color::White;

        unsigned int r = 255, g = 255, b = 255;
        std::stringstream ssR(hex.substr(0, 2));
        std::stringstream ssG(hex.substr(2, 2));
        std::stringstream ssB(hex.substr(4, 2));

        ssR >> std::hex >> r;
        ssG >> std::hex >> g;
        ssB >> std::hex >> b;

        return sf::Color(
            static_cast<std::uint8_t>(r),
            static_cast<std::uint8_t>(g),
            static_cast<std::uint8_t>(b)
        );
    }

    // ------------------------------------------------------------------------
    // 解析行內標籤
    // ------------------------------------------------------------------------
    struct ParsedChar {
        char32_t codepoint;
        GlyphStyle style;
        float pause = 0.0f;
    };

    std::vector<ParsedChar> parseInlineTags(const std::string& rawText) {
        std::vector<ParsedChar> result;
        sf::String sfRaw = sf::String::fromUtf8(rawText.begin(), rawText.end());
        std::u32string u32Str = sfRaw.toUtf32();

        std::vector<sf::Color> colorStack = { style.text.color };
        std::vector<bool> shakeStack = { false };
        std::vector<bool> glitchStack = { false };
        std::vector<float> speedStack = { -1.0f };
        std::vector<bool> waveStack = { false };
        std::vector<bool> rainbowStack = { false };

        size_t idx = 0;
        size_t length = u32Str.size();

        while (idx < length) {
            if (u32Str[idx] == U'<') {
                size_t tagEnd = u32Str.find(U'>', idx);
                if (tagEnd != std::u32string::npos) {
                    std::string tag;
                    tag.reserve(tagEnd - idx - 1);
                    for (size_t t = idx + 1; t < tagEnd; ++t) {
                        if (u32Str[t] < 128) tag += static_cast<char>(u32Str[t]);
                    }

                    if (tag.rfind("color=", 0) == 0) {
                        colorStack.push_back(hexToColor(tag.substr(6)));
                        idx = tagEnd + 1; continue;
                    } else if (tag == "/color") {
                        if (colorStack.size() > 1) colorStack.pop_back();
                        idx = tagEnd + 1; continue;
                    } else if (tag == "shake") {
                        shakeStack.push_back(true);
                        idx = tagEnd + 1; continue;
                    } else if (tag == "/shake") {
                        if (shakeStack.size() > 1) shakeStack.pop_back();
                        idx = tagEnd + 1; continue;
                    } else if (tag == "glitch") {
                        glitchStack.push_back(true);
                        idx = tagEnd + 1; continue;
                    } else if (tag == "/glitch") {
                        if (glitchStack.size() > 1) glitchStack.pop_back();
                        idx = tagEnd + 1; continue;
                    } else if (tag == "wave") {
                        waveStack.push_back(true);
                        idx = tagEnd + 1; continue;
                    } else if (tag == "/wave") {
                        if (waveStack.size() > 1) waveStack.pop_back();
                        idx = tagEnd + 1; continue;
                    } else if (tag == "rainbow") {
                        rainbowStack.push_back(true);
                        idx = tagEnd + 1; continue;
                    } else if (tag == "/rainbow") {
                        if (rainbowStack.size() > 1) rainbowStack.pop_back();
                        idx = tagEnd + 1; continue;
                    } else if (tag.rfind("speed=", 0) == 0) {
                        try { speedStack.push_back(std::stof(tag.substr(6))); } catch (...) {}
                        idx = tagEnd + 1; continue;
                    } else if (tag == "/speed") {
                        if (speedStack.size() > 1) speedStack.pop_back();
                        idx = tagEnd + 1; continue;
                    } else if (tag.rfind("w=", 0) == 0) {
                        float pauseSec = 0.0f;
                        try { pauseSec = std::stof(tag.substr(2)); } catch (...) {}

                        if (!result.empty()) {
                            result.back().pause += pauseSec;
                        } else {
                            ParsedChar placeholder;
                            placeholder.codepoint = U' ';
                            placeholder.style.color = sf::Color::Transparent;
                            placeholder.pause = pauseSec;
                            result.push_back(placeholder);
                        }
                        idx = tagEnd + 1; continue;
                    }
                }
            }

            ParsedChar pc;
            pc.codepoint = u32Str[idx];
            pc.style.color = colorStack.back();
            pc.style.isShaking = shakeStack.back();
            pc.style.isGlitching = glitchStack.back();
            pc.style.isWaving = waveStack.back();
            pc.style.isRainbow = rainbowStack.back();
            pc.style.customSpeed = speedStack.back();
            result.push_back(pc);
            idx++;
        }
        return result;
    }

    // ------------------------------------------------------------------------
    // 排版
    // ------------------------------------------------------------------------
    void buildLayout(const std::vector<ParsedChar>& parsedList) {
        glyphs.clear();
        totalCharCount = parsedList.size();
        visibleCharCount = 0;
        isCompleted = false;
        autoTimer = 0.0f;

        const sf::Font& font = getFont();

        const auto& pad = style.text.padding;
        float startX = style.posX + pad.left;
        float startY = style.posY + pad.top;
        float maxX = style.posX + style.width - pad.right;
        if (maxX < startX + 1.0f) maxX = startX + 1.0f;

        float lineSpacing = style.text.lineSpacingFromTheme
                                ? style.text.lineSpacing
                                : ConfigManager::config.text.lineSpacing;
        if (style.text.lineSpacingFromTheme) {
            if (lineSpacing < 0.1f) lineSpacing = 0.1f;
        } else {
            if (lineSpacing < 0.8f) lineSpacing = 0.8f;
            if (lineSpacing > 3.0f) lineSpacing = 3.0f;
        }
        float lineHeight = style.dialogueFontSize * lineSpacing;
        currentLineSpacing = lineSpacing;

        float currX = startX;
        float currY = startY;

        for (size_t i = 0; i < parsedList.size(); ++i) {
            const auto& item = parsedList[i];
            char32_t cp = item.codepoint;

            if (cp == U'\n') {
                currX = startX;
                currY += lineHeight;
                continue;
            }

            const auto& glyph = font.getGlyph(cp, style.dialogueFontSize, false);
            float advanceX = glyph.advance;
            if (advanceX <= 0.0f) {
                advanceX = static_cast<float>(style.dialogueFontSize);
            }

            bool shouldWrap = false;

            if (currX + advanceX > maxX) {
                shouldWrap = true;
            } else if (i + 1 < parsedList.size()) {
                char32_t nextCp = parsedList[i + 1].codepoint;
                if (isProhibitedAtLineStart(nextCp)) {
                    const auto& nextGlyph = font.getGlyph(nextCp, style.dialogueFontSize, false);
                    float nextAdvance = (nextGlyph.advance > 0.0f)
                        ? nextGlyph.advance
                        : static_cast<float>(style.dialogueFontSize);
                    if (currX + advanceX + nextAdvance > maxX) {
                        shouldWrap = true;
                    }
                }
            }

            if (!shouldWrap && isProhibitedAtLineEnd(cp)) {
                if (currX + advanceX * 2.0f > maxX) {
                    shouldWrap = true;
                }
            }

            if (shouldWrap) {
                currX = startX;
                currY += lineHeight;
            }

            FormattedGlyph fg;
            fg.codepoint = cp;
            fg.position = sf::Vector2f(currX, currY);
            fg.advance = advanceX;
            fg.style = item.style;
            fg.pauseDuration = item.pause;

            if (item.style.isGlitching) {
                fg.glitchSeed = static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
            }

            glyphs.push_back(fg);
            currX += advanceX;
        }

        totalCharCount = glyphs.size();
    }

    // ------------------------------------------------------------------------
    // 按鈕建立
    // ------------------------------------------------------------------------
    static ButtonAction stringToAction(const std::string& id) {
        if (id == "auto") return ButtonAction::Auto;
        if (id == "skip") return ButtonAction::Skip;
        if (id == "backlog") return ButtonAction::Backlog;
        if (id == "save") return ButtonAction::Save;
        if (id == "load") return ButtonAction::Load;
        if (id == "hide") return ButtonAction::Hide;
        if (id == "menu") return ButtonAction::Menu;
        return ButtonAction::None;
    }

    void buildFunctionButtons() {
        functionButtons.clear();
        if (!buttonsEnabled) return;

        float panelRight = style.posX + style.width;
        float panelBottom = style.posY;

        float baseX = panelRight;
        float baseY = panelBottom - buttonsStyle.buttonHeight - 8.0f;

        if (buttonsStyle.position == "top-right") {
            baseY = style.posY + 8.0f;
        } else if (buttonsStyle.position == "bottom-left") {
            baseX = style.posX + 8.0f;
        } else if (buttonsStyle.position == "top-left") {
            baseX = style.posX + 8.0f;
            baseY = style.posY + 8.0f;
        }

        size_t enabledCount = 0;
        for (const auto& cfg : buttonsStyle.buttons) {
            if (cfg.enabled) enabledCount++;
        }
        if (enabledCount == 0) return;

        float totalWidth = enabledCount * buttonsStyle.buttonWidth
                         + (enabledCount - 1) * buttonsStyle.spacing;

        float startX = baseX - totalWidth - 8.0f;
        float startY = baseY;

        for (const auto& cfg : buttonsStyle.buttons) {
            if (!cfg.enabled) continue;

            FunctionButton btn;
            btn.id = cfg.id;
            btn.action = stringToAction(cfg.id);

            btn.shape.setSize(sf::Vector2f(buttonsStyle.buttonWidth, buttonsStyle.buttonHeight));
            btn.shape.setPosition(sf::Vector2f(startX, startY));
            btn.shape.setFillColor(buttonsStyle.normalBgColor);
            btn.shape.setOutlineThickness(1.5f);
            btn.shape.setOutlineColor(buttonsStyle.outlineColor);

            btn.text = std::make_unique<sf::Text>(getFont());
            btn.text->setString(sf::String::fromUtf8(cfg.text.begin(), cfg.text.end()));
            btn.text->setCharacterSize(buttonsStyle.fontSize);
            btn.text->setFillColor(buttonsStyle.textColor);

            sf::FloatRect tb = btn.text->getLocalBounds();
            btn.text->setPosition(sf::Vector2f(
                startX + (buttonsStyle.buttonWidth - tb.size.x) * 0.5f,
                startY + (buttonsStyle.buttonHeight - tb.size.y) * 0.5f - 4.0f
            ));

            if (buttonsStyle.normalImage.enabled && buttonNormalTexture) {
                btn.normalNine.setTexture(
                    buttonNormalTexture,
                    buttonsStyle.normalImage.left,
                    buttonsStyle.normalImage.right,
                    buttonsStyle.normalImage.top,
                    buttonsStyle.normalImage.bottom,
                    buttonsStyle.normalImage.texturePath
                );
                btn.normalNine.setOptions(
                    buttonsStyle.normalImage.edgeMode,
                    buttonsStyle.normalImage.centerMode,
                    buttonsStyle.normalImage.pixelSnap,
                    buttonsStyle.normalImage.pixelScale
                );
                btn.normalNine.setSize(buttonsStyle.buttonWidth, buttonsStyle.buttonHeight);
                btn.normalNine.setPosition(startX, startY);
            }
            if (buttonsStyle.hoverImage.enabled && buttonHoverTexture) {
                btn.hoverNine.setTexture(
                    buttonHoverTexture,
                    buttonsStyle.hoverImage.left,
                    buttonsStyle.hoverImage.right,
                    buttonsStyle.hoverImage.top,
                    buttonsStyle.hoverImage.bottom,
                    buttonsStyle.hoverImage.texturePath
                );
                btn.hoverNine.setOptions(
                    buttonsStyle.hoverImage.edgeMode,
                    buttonsStyle.hoverImage.centerMode,
                    buttonsStyle.hoverImage.pixelSnap,
                    buttonsStyle.hoverImage.pixelScale
                );
                btn.hoverNine.setSize(buttonsStyle.buttonWidth, buttonsStyle.buttonHeight);
                btn.hoverNine.setPosition(startX, startY);
            }

            functionButtons.push_back(std::move(btn));
            startX += buttonsStyle.buttonWidth + buttonsStyle.spacing;
        }
    }

public:
    DialogueBox() : nameText(FontManager::instance().getFont()) {}

    // ========================================================================
    // 字型設定
    // ========================================================================
    void setFont(const std::string& fontName) {
        fontPtr = &FontManager::instance().getFont(fontName);
        nameText.setFont(*fontPtr);
        for (auto& btn : functionButtons) {
            if (btn.text) btn.text->setFont(*fontPtr);
        }
    }

    bool loadTypeSound(const std::string& soundPath) {
        soundDataBuffer.clear();
        if (AssetPack::readFileFromPak(soundPath, soundDataBuffer, "data.pak") && !soundDataBuffer.empty()) {
            if (typeBuffer.loadFromMemory(soundDataBuffer.data(), soundDataBuffer.size())) {
                typeSound = std::make_unique<sf::Sound>(typeBuffer);
                hasSound = true;
            }
            return true;
        }

        if (typeBuffer.loadFromFile(soundPath)) {
            typeSound = std::make_unique<sf::Sound>(typeBuffer);
            hasSound = true;
        }
        return false;
    }

    void setSFXCallback(std::function<void(const std::string&)> cb) {
        onSFXCallback = cb;
    }

    sf::FloatRect getDialogueTextRect() const {
        const auto& pad = style.text.padding;
        const float w = std::max(0.0f, style.width - pad.left - pad.right);
        const float h = std::max(0.0f, style.height - pad.top - pad.bottom);
        return sf::FloatRect(sf::Vector2f(style.posX + pad.left, style.posY + pad.top),
                             sf::Vector2f(w, h));
    }

    sf::FloatRect getNameBoxTextRect() const {
        const auto& pad = style.nameBoxText.padding;
        const float w = std::max(0.0f, style.nameBoxWidth - pad.left - pad.right);
        const float h = std::max(0.0f, style.nameBoxHeight - pad.top - pad.bottom);
        return sf::FloatRect(sf::Vector2f(style.nameBoxPosX + pad.left, style.nameBoxPosY + pad.top),
                             sf::Vector2f(w, h));
    }

    const std::vector<FormattedGlyph>& getGlyphs() const { return glyphs; }
    const DialogueBoxStyle& getStyle() const { return style; }

    bool isDialogueGlyphClipped(const FormattedGlyph& fg) const {
        const sf::FloatRect r = getDialogueTextRect();
        if (!(r.size.x > 0.0f) || !(r.size.y > 0.0f)) return true;
        const float lineHeight = style.dialogueFontSize * std::max(0.1f, currentLineSpacing);
        if (fg.position.x < r.position.x - 0.5f) return true;
        if (fg.position.x + fg.advance > r.position.x + r.size.x + 0.5f) return true;
        if (fg.position.y < r.position.y - 0.5f) return true;
        if (fg.position.y + lineHeight > r.position.y + r.size.y + 0.5f) return true;
        return false;
    }

    void layoutNameText() {
        const sf::FloatRect r = getNameBoxTextRect();
        nameText.setCharacterSize(style.nameFontSize);
        nameText.setFillColor(style.nameBoxText.color);
        if (style.nameBoxText.align == "center") {
            const sf::FloatRect b = nameText.getLocalBounds();
            nameText.setPosition(sf::Vector2f(
                r.position.x + (r.size.x - b.size.x) * 0.5f,
                r.position.y + (r.size.y - b.size.y) * 0.5f));
        } else {
            nameText.setPosition(r.position);
        }
    }

    std::vector<sf::String> wrapNameLines(const sf::Font& font, const std::string& text,
                                          float maxWidth) const {
        std::vector<sf::String> lines;
        sf::String sfText = sf::String::fromUtf8(text.begin(), text.end());
        const std::u32string u32 = sfText.toUtf32();
        if (u32.empty()) return lines;

        std::u32string current;
        float currentWidth = 0.0f;
        for (char32_t cp : u32) {
            if (cp == U'\n') {
                lines.emplace_back(current);
                current.clear();
                currentWidth = 0.0f;
                continue;
            }
            const auto& glyph = font.getGlyph(cp, style.nameFontSize, false);
            float advance = glyph.advance;
            if (advance <= 0.0f) advance = static_cast<float>(style.nameFontSize);
            if (!current.empty() && currentWidth + advance > maxWidth + 0.5f) {
                lines.emplace_back(current);
                current.clear();
                currentWidth = 0.0f;
            }
            current.push_back(cp);
            currentWidth += advance;
        }
        if (!current.empty()) lines.emplace_back(current);
        return lines;
    }

    void drawNameText(sf::RenderTarget& target) {
        if (nameText.getString().isEmpty()) return;
        const sf::FloatRect rect = getNameBoxTextRect();
        if (!(rect.size.x > 0.0f) || !(rect.size.y > 0.0f)) return;

        const sf::Font& font = getFont();
        const bool effects = style.nameBoxText.outlineEnabled || style.nameBoxText.shadowEnabled;
        std::vector<sf::String> lines = wrapNameLines(font, rawSpeakerText, rect.size.x);
        if (lines.empty()) return;

        if (!effects && lines.size() == 1) {
            layoutNameText();
            target.draw(nameText);
            return;
        }

        const float lineHeight = static_cast<float>(style.nameFontSize) * 1.2f;
        float startY = rect.position.y;
        if (style.nameBoxText.align == "center") {
            const float totalHeight = static_cast<float>(lines.size()) * lineHeight;
            startY += std::max(0.0f, (rect.size.y - totalHeight) * 0.5f);
        }

        for (size_t i = 0; i < lines.size(); ++i) {
            if (lines[i].isEmpty()) continue;
            const float y = startY + static_cast<float>(i) * lineHeight;
            if (y < rect.position.y - 0.5f) continue;
            if (y + lineHeight > rect.position.y + rect.size.y + 0.5f) break;

            sf::Text lineText(font, lines[i], style.nameFontSize);
            const sf::FloatRect lb = lineText.getLocalBounds();
            if (lb.size.x > rect.size.x + 1.0f) continue;
            float x = rect.position.x;
            if (style.nameBoxText.align == "center") {
                x += (rect.size.x - lb.size.x) * 0.5f;
            }
            lineText.setPosition(sf::Vector2f(x, y));

            if (style.nameBoxText.shadowEnabled) {
                sf::Text shadow = lineText;
                shadow.setFillColor(style.nameBoxText.shadowColor);
                shadow.setPosition(sf::Vector2f(
                    x + style.nameBoxText.shadowOffsetX,
                    y + style.nameBoxText.shadowOffsetY));
                target.draw(shadow);
            }
            if (style.nameBoxText.outlineEnabled) {
                const float t = style.nameBoxText.outlineThickness;
                const float offsets[8][2] = {
                    {-t, -t}, {0, -t}, {t, -t},
                    {-t,  0},          {t,  0},
                    {-t,  t}, {0,  t}, {t,  t}
                };
                for (const auto& [dx, dy] : offsets) {
                    sf::Text outline = lineText;
                    outline.setFillColor(style.nameBoxText.outlineColor);
                    outline.setPosition(sf::Vector2f(x + dx, y + dy));
                    target.draw(outline);
                }
            }
            lineText.setFillColor(style.nameBoxText.color);
            target.draw(lineText);
        }
    }

    // ========================================================================
    // 套用主題
    // ========================================================================
    void applyTheme(const DialogueBoxStyle& st, const DialogueButtonsStyle& btnStyle,
                    bool applyOverrides = true) {
        style = st;
        buttonsStyle = btnStyle;
        buttonsEnabled = btnStyle.enabled;

        skipInterval = btnStyle.skipInterval;
        if (skipInterval <= 0.0f) skipInterval = 0.05f;

        // 從 FontManager 取得字型
        if (!st.dialogueFont.empty()) {
            fontPtr = &FontManager::instance().getFont(st.dialogueFont);
            nameText.setFont(*fontPtr);
        }

        // 對話框本體
        if (style.backgroundImage.enabled) {
            boxTexture = loadTexture(style.backgroundImage.texturePath);
            if (boxTexture) {
                boxNineSlice.setTexture(
                    boxTexture,
                    style.backgroundImage.left,
                    style.backgroundImage.right,
                    style.backgroundImage.top,
                    style.backgroundImage.bottom,
                    style.backgroundImage.texturePath
                );
                boxNineSlice.setOptions(
                    style.backgroundImage.edgeMode,
                    style.backgroundImage.centerMode,
                    style.backgroundImage.pixelSnap,
                    style.backgroundImage.pixelScale
                );
                boxNineSlice.setSize(sf::Vector2f(style.width, style.height));
                boxNineSlice.setPosition(sf::Vector2f(style.posX, style.posY));
            } else {
                style.backgroundImage.enabled = false;
            }
        }

        if (!style.backgroundImage.enabled) {
            boxShape.setSize(sf::Vector2f(style.width, style.height));
            boxShape.setFillColor(style.bgColor);
            boxShape.setOutlineThickness(2.f);
            boxShape.setOutlineColor(style.borderColor);
            boxShape.setPosition(sf::Vector2f(style.posX, style.posY));
        }

        // 名字框
        if (style.nameBoxImage.enabled) {
            nameBoxTexture = loadTexture(style.nameBoxImage.texturePath);
            if (nameBoxTexture) {
                nameBoxNineSlice.setTexture(
                    nameBoxTexture,
                    style.nameBoxImage.left,
                    style.nameBoxImage.right,
                    style.nameBoxImage.top,
                    style.nameBoxImage.bottom,
                    style.nameBoxImage.texturePath
                );
                nameBoxNineSlice.setOptions(
                    style.nameBoxImage.edgeMode,
                    style.nameBoxImage.centerMode,
                    style.nameBoxImage.pixelSnap,
                    style.nameBoxImage.pixelScale
                );
                nameBoxNineSlice.setSize(sf::Vector2f(style.nameBoxWidth, style.nameBoxHeight));
                nameBoxNineSlice.setPosition(sf::Vector2f(style.nameBoxPosX, style.nameBoxPosY));
            } else {
                style.nameBoxImage.enabled = false;
            }
        }

        if (!style.nameBoxImage.enabled) {
            nameBoxShape.setSize(sf::Vector2f(style.nameBoxWidth, style.nameBoxHeight));
            nameBoxShape.setFillColor(style.nameBoxBgColor);
            nameBoxShape.setPosition(sf::Vector2f(style.nameBoxPosX, style.nameBoxPosY));
        }

        nameText.setCharacterSize(style.nameFontSize);
        nameText.setFillColor(style.nameBoxText.color);
        layoutNameText();

        buttonNormalTexture.reset();
        buttonHoverTexture.reset();
        if (buttonsStyle.normalImage.enabled && !buttonsStyle.normalImage.texturePath.empty()) {
            buttonNormalTexture = loadTexture(buttonsStyle.normalImage.texturePath);
        }
        if (buttonsStyle.hoverImage.enabled && !buttonsStyle.hoverImage.texturePath.empty()) {
            buttonHoverTexture = loadTexture(buttonsStyle.hoverImage.texturePath);
        }

        buildFunctionButtons();
        if (applyOverrides) {
            applyConfigOverrides();
        }

        if (!rawBodyText.empty()) {
            const size_t previousVisible = visibleCharCount;
            const bool wasCompleted = isCompleted;
            auto parsedList = parseInlineTags(rawBodyText);
            buildLayout(parsedList);
            visibleCharCount = std::min(previousVisible, totalCharCount);
            isCompleted = wasCompleted || (visibleCharCount >= totalCharCount);
        }
    }

    void applyConfigOverrides() {
        // 字型大小（theme 的 dialogueBox.text.fontSize 有指定時優先）
        if (!style.text.fontSizeFromTheme) {
            float cfgFontSize = ConfigManager::config.text.fontSize;
            if (cfgFontSize > 0.0f && cfgFontSize != static_cast<float>(style.dialogueFontSize)) {
                style.dialogueFontSize = static_cast<unsigned int>(cfgFontSize);
                style.text.fontSize = style.dialogueFontSize;
            }
        }

        // 文字陰影 / 描邊（theme 新 keys 有指定時不覆蓋）
        if (!style.text.shadowFromTheme) {
            style.textShadow.enabled = ConfigManager::config.text.enableTextShadow;
        }
        if (!style.text.outlineFromTheme) {
            style.textOutline.enabled = ConfigManager::config.text.enableTextOutline;
        }

        // 對話框背景透明度
        float bgOpacity = ConfigManager::config.text.dialogueBoxOpacity;
        if (bgOpacity >= 0.0f && bgOpacity <= 255.0f) {
            style.bgColor.a = static_cast<std::uint8_t>(bgOpacity);
            nameBoxShape.setFillColor(sf::Color(
                style.nameBoxBgColor.r,
                style.nameBoxBgColor.g,
                style.nameBoxBgColor.b,
                static_cast<std::uint8_t>(ConfigManager::config.text.textBackgroundOpacity)
            ));
        }
    }

    // ========================================================================
    // 設定文字
    // ========================================================================
    void setText(const std::string& speaker, const std::string& text) {
        // ⚠️ 快取原始文字，供設定變更時重新排版
        rawSpeakerText = speaker;
        rawBodyText = text;

        nameText.setString(sf::String::fromUtf8(speaker.begin(), speaker.end()));
        layoutNameText();

        auto parsedList = parseInlineTags(text);
        buildLayout(parsedList);

        currentPauseRemaining = 0.0f;
        timer.restart();
        animationClock.restart();
    }

    // ========================================================================
    // 強制觀看
    // ========================================================================
    void setForcedRead(bool enabled, float waitSeconds = 0.0f) {
        isForcedRead = enabled;
        forcedWaitRemaining = waitSeconds;
    }

    bool isForcedReadMode() const { return isForcedRead; }

    bool canAdvance() const {
        if (isForcedRead && !isCompleted) return false;
        if (forcedWaitRemaining > 0.0f) return false;
        return true;
    }

    // ========================================================================
    // 更新
    // ========================================================================
    void update() {
        syncConfigChanges();
        // Skip 在強制觀看時自動停止
        if (skipHeld && isForcedRead) {
            stopSkip();
        }

        if (skipHeld && !hiddenMode) {
            // ⚠️ 檢查：如果允許跳過未讀，或當前節點已讀，才能 Skip
            if (!canSkipCurrent()) {
                // 不能跳過未讀 → 停止 Skip
                stopSkip();
                return;
            }

            float dt = timer.getElapsedTime().asSeconds();
            timer.restart();

            visibleCharCount = totalCharCount;
            isCompleted = true;

            skipWarmup += dt;
            if (skipWarmup < skipWarmupDuration) return;

            skipTimer += dt;
            if (skipTimer >= skipInterval) {
                skipTimer = 0.0f;
                if (onAdvanceCallback) onAdvanceCallback();
            }
            return;
        }

        if (isCompleted) {
            // 強制等待倒數
            if (forcedWaitRemaining > 0.0f) {
                float dt = timer.getElapsedTime().asSeconds();
                timer.restart();
                forcedWaitRemaining -= dt;
                if (forcedWaitRemaining < 0.0f) forcedWaitRemaining = 0.0f;
            }

            if (autoMode && !hiddenMode) {
                autoTimer += timer.getElapsedTime().asSeconds();
                timer.restart();

                // ⚠️ 從設定讀取 autoSpeed
                float currentAutoSpeed = ConfigManager::config.text.autoSpeed;
                if (currentAutoSpeed < 0.1f) currentAutoSpeed = 0.1f;   // 防止無限快

                if (autoTimer >= currentAutoSpeed) {
                    autoTimer = 0.0f;
                    if (onAdvanceCallback) onAdvanceCallback();
                }
            }
            return;
        }

        float dt = timer.getElapsedTime().asSeconds();

        if (currentPauseRemaining > 0.0f) {
            currentPauseRemaining -= dt;
            timer.restart();
            return;
        }

        float stepInterval = ConfigManager::config.text.autoSpeed * 0.03f;
        if (stepInterval < 0.005f) stepInterval = 0.005f;
        if (stepInterval > 0.10f) stepInterval = 0.10f;

        if (visibleCharCount < totalCharCount &&
            glyphs[visibleCharCount].style.customSpeed >= 0.0f) {
            stepInterval = glyphs[visibleCharCount].style.customSpeed;
        }

        if (dt >= stepInterval) {
            timer.restart();
            if (visibleCharCount < totalCharCount) {
                if (glyphs[visibleCharCount].pauseDuration > 0.0f) {
                    currentPauseRemaining = glyphs[visibleCharCount].pauseDuration;
                }

                visibleCharCount++;

                if (hasSound && typeSound && visibleCharCount % 2 == 0) {
                    float finalSfxVol = 30.0f
                        * (ConfigManager::config.sfxVolume / 100.0f)
                        * (ConfigManager::config.masterVolume / 100.0f);
                    typeSound->setVolume(finalSfxVol);
                    typeSound->play();
                }
            } else {
                isCompleted = true;
                autoTimer = 0.0f;
            }
        }
    }

    void syncConfigChanges() {
        float cfgFontSize = ConfigManager::config.text.fontSize;
        float cfgLineSpacing = ConfigManager::config.text.lineSpacing;
        bool cfgTextShadow = ConfigManager::config.text.enableTextShadow;
        bool cfgTextOutline = ConfigManager::config.text.enableTextOutline;
        float cfgBgOpacity = ConfigManager::config.text.dialogueBoxOpacity;

        bool needRebuild = false;

        if (!style.text.fontSizeFromTheme &&
            std::abs(cfgFontSize - lastAppliedFontSize) > 0.5f) {
            style.dialogueFontSize = static_cast<unsigned int>(cfgFontSize);
            style.text.fontSize = style.dialogueFontSize;
            lastAppliedFontSize = cfgFontSize;
            needRebuild = true;
        }
        if (!style.text.lineSpacingFromTheme &&
            std::abs(cfgLineSpacing - lastAppliedLineSpacing) > 0.01f) {
            lastAppliedLineSpacing = cfgLineSpacing;
            needRebuild = true;
        }
        if (!style.text.shadowFromTheme && cfgTextShadow != lastAppliedTextShadow) {
            style.textShadow.enabled = cfgTextShadow;
            lastAppliedTextShadow = cfgTextShadow;
        }
        if (!style.text.outlineFromTheme && cfgTextOutline != lastAppliedTextOutline) {
            style.textOutline.enabled = cfgTextOutline;
            lastAppliedTextOutline = cfgTextOutline;
        }
        if (std::abs(cfgBgOpacity - lastAppliedTextBgOpacity) > 0.5f) {
            style.bgColor.a = static_cast<std::uint8_t>(cfgBgOpacity);
            lastAppliedTextBgOpacity = cfgBgOpacity;
        }

        if (needRebuild && !glyphs.empty()) {
            // ⚠️ 用快取的原始文字重新排版
            // 保留目前的打字機進度（避免使用者設定變更後文字瞬間全部彈出）
            size_t previousVisible = visibleCharCount;
            bool wasCompleted = isCompleted;

            auto parsedList = parseInlineTags(rawBodyText);
            buildLayout(parsedList);
            // buildLayout 內部會把 visibleCharCount 歸零、isCompleted 設為 false

            // 還原打字機進度
            visibleCharCount = std::min(previousVisible, totalCharCount);
            isCompleted = wasCompleted || (visibleCharCount >= totalCharCount);
        }
    }

    bool onInteract() {
        if (skipHeld) return false;

        if (hiddenMode) {
            hiddenMode = false;
            return false;
        }

        // 強制觀看：打字機未完成時，忽略點擊
        if (isForcedRead && !isCompleted) {
            return false;
        }

        // 強制等待：倒數未結束，忽略點擊
        if (forcedWaitRemaining > 0.0f) {
            return false;
        }

        if (!isCompleted) {
            visibleCharCount = totalCharCount;
            currentPauseRemaining = 0.0f;
            isCompleted = true;
            return false;
        }
        return true;
    }

    // ========================================================================
    // 按鈕互動
    // ========================================================================
    void updateButtonHover(sf::Vector2f mousePosF) {
        if (!buttonsEnabled || hiddenMode) return;
        for (auto& btn : functionButtons) {
            bool wasHovered = btn.isHovered;
            btn.isHovered = btn.shape.getGlobalBounds().contains(mousePosF);

            // ⚠️ 只在「從未 hover → hover」時播放
            if (!wasHovered && btn.isHovered && onSFXCallback) {
                onSFXCallback("hover");
            }
        }
    }

    bool handleButtonPress(sf::Vector2f mousePosF) {
        if (!buttonsEnabled || hiddenMode) return false;

        for (auto& btn : functionButtons) {
            if (btn.shape.getGlobalBounds().contains(mousePosF)) {
                if (onSFXCallback) onSFXCallback("click");
                switch (btn.action) {
                    case ButtonAction::Auto:
                        autoMode = !autoMode;
                        btn.isActive = autoMode;
                        autoTimer = 0.0f;
                        break;
                    case ButtonAction::Skip:
                        skipHeld = true;
                        skipWarmup = 0.0f;
                        skipTimer = 0.0f;
                        btn.isActive = true;
                        break;
                    case ButtonAction::Backlog:
                        if (onBacklogCallback) onBacklogCallback();
                        break;
                    case ButtonAction::Save:
                        if (onSaveCallback) onSaveCallback();
                        break;
                    case ButtonAction::Load:
                        if (onLoadCallback) onLoadCallback();
                        break;
                    case ButtonAction::Hide:
                        hiddenMode = true;
                        break;
                    case ButtonAction::Menu:
                        if (onMenuCallback) onMenuCallback();
                        break;
                    default:
                        break;
                }
                return true;
            }
        }
        return false;
    }

    void handleButtonRelease() {
        if (skipHeld) {
            skipHeld = false;
            skipTimer = 0.0f;
            skipWarmup = 0.0f;
            for (auto& btn : functionButtons) {
                if (btn.action == ButtonAction::Skip) btn.isActive = false;
            }
        }
    }

    // ========================================================================
    // 回呼
    // ========================================================================
    void setBacklogCallback(std::function<void()> cb) { onBacklogCallback = cb; }
    void setSaveCallback(std::function<void()> cb) { onSaveCallback = cb; }
    void setLoadCallback(std::function<void()> cb) { onLoadCallback = cb; }
    void setMenuCallback(std::function<void()> cb) { onMenuCallback = cb; }
    void setAdvanceCallback(std::function<void()> cb) { onAdvanceCallback = cb; }

    // ========================================================================
    // 狀態
    // ========================================================================
    bool isAutoMode() const { return autoMode; }
    bool isSkipHeld() const { return skipHeld; }
    bool isHiddenMode() const { return hiddenMode; }
    bool isTyping() const { return !isCompleted; }

    void setAutoMode(bool enabled) { autoMode = enabled; }
    void setHiddenMode(bool enabled) { hiddenMode = enabled; }
    void setAutoDelay(float seconds) { autoDelay = seconds; }
    void setSkipInterval(float seconds) { skipInterval = std::max(0.01f, seconds); }

    void stopSkip() {
        skipHeld = false;
        skipTimer = 0.0f;
        skipWarmup = 0.0f;
        for (auto& btn : functionButtons) {
            if (btn.action == ButtonAction::Skip) btn.isActive = false;
        }
    }

    void resetModes() {
        autoMode = false;
        skipHeld = false;
        hiddenMode = false;
        autoTimer = 0.0f;
        skipTimer = 0.0f;
        skipWarmup = 0.0f;
        isForcedRead = false;
        forcedWaitRemaining = 0.0f;
        for (auto& btn : functionButtons) btn.isActive = false;
    }

    // ========================================================================
    // 繪製
    // ========================================================================
    void draw(sf::RenderTarget& target) {
        if (hiddenMode) return;
        bool highContrast = ConfigManager::config.accessibility.highContrast;

        // 對話框背景
        if (style.backgroundImage.enabled && boxNineSlice.isInitialized() && !highContrast) {
            boxNineSlice.draw(target);
        } else {
            if (highContrast) {
                boxShape.setFillColor(sf::Color(0, 0, 0, 255));
                boxShape.setOutlineColor(sf::Color(255, 255, 255, 255));
                boxShape.setOutlineThickness(3.0f);
            }
            target.draw(boxShape);
        }

        // 名字框
        if (!nameText.getString().isEmpty()) {
            if (style.nameBoxImage.enabled && nameBoxNineSlice.isInitialized()) {
                nameBoxNineSlice.draw(target);
            } else {
                target.draw(nameBoxShape);
            }
            drawNameText(target);
        }

        const sf::Font& font = getFont();
        size_t charsToRender = std::min(visibleCharCount, totalCharCount);
        float animTime = animationClock.getElapsedTime().asSeconds();
        float glitchTime = glitchClock.getElapsedTime().asSeconds();

        // === 第一遍：陰影 ===
        if (style.textShadow.enabled) {
            for (size_t i = 0; i < charsToRender; ++i) {
                const auto& fg = glyphs[i];
                if (isDialogueGlyphClipped(fg)) continue;
                std::u32string singleCharStr(1, fg.codepoint);
                sf::String sfChar(singleCharStr);

                sf::Vector2f shadowPos = fg.position;
                if (fg.style.isWaving) {
                    shadowPos.y += std::sin(animTime * 3.0f + fg.position.x * 0.05f) * 5.0f;
                }
                shadowPos += sf::Vector2f(style.textShadow.offsetX, style.textShadow.offsetY);

                sf::Text shadowText(font, sfChar, style.dialogueFontSize);
                shadowText.setFillColor(style.textShadow.color);
                shadowText.setPosition(shadowPos);
                target.draw(shadowText);
            }
        }

        // === 第二遍：描邊 ===
        if (style.textOutline.enabled) {
            float t = style.textOutline.thickness;
            const float offsets[8][2] = {
                {-t, -t}, {0, -t}, {t, -t},
                {-t,  0},          {t,  0},
                {-t,  t}, {0,  t}, {t,  t}
            };

            for (size_t i = 0; i < charsToRender; ++i) {
                const auto& fg = glyphs[i];
                if (isDialogueGlyphClipped(fg)) continue;
                std::u32string singleCharStr(1, fg.codepoint);
                sf::String sfChar(singleCharStr);

                sf::Vector2f basePos = fg.position;
                if (fg.style.isWaving) {
                    basePos.y += std::sin(animTime * 3.0f + fg.position.x * 0.05f) * 5.0f;
                }

                for (const auto& [dx, dy] : offsets) {
                    sf::Text outlineText(font, sfChar, style.dialogueFontSize);
                    outlineText.setFillColor(style.textOutline.color);
                    outlineText.setPosition(basePos + sf::Vector2f(dx, dy));
                    target.draw(outlineText);
                }
            }
        }

        // === 第三遍：主文字 + 動畫 ===
        for (size_t i = 0; i < charsToRender; ++i) {
            const auto& fg = glyphs[i];
            if (isDialogueGlyphClipped(fg)) continue;
            std::u32string singleCharStr(1, fg.codepoint);
            sf::String sfChar(singleCharStr);

            sf::Vector2f drawPos = fg.position;

            // Wave
            if (fg.style.isWaving && !ConfigManager::config.accessibility.reduceMotion) {
                drawPos.y += std::sin(animTime * 3.0f + fg.position.x * 0.05f) * 5.0f;
            }

            // Shake
            if (fg.style.isShaking && !ConfigManager::config.accessibility.reduceMotion) {
                float ox = (-1.0f + static_cast<float>(rand()) / (RAND_MAX / 2.0f)) * 2.0f;
                float oy = (-1.0f + static_cast<float>(rand()) / (RAND_MAX / 2.0f)) * 2.0f;
                drawPos += sf::Vector2f(ox, oy);
            }

            sf::Text charText(font, sfChar, style.dialogueFontSize);

            // Rainbow
            if (fg.style.isRainbow) {
                float hue = std::fmod(animTime * 120.0f + fg.position.x * 2.0f, 360.0f);
                if (hue < 0.0f) hue += 360.0f;

                float c = 1.0f;
                float x = c * (1.0f - std::abs(std::fmod(hue / 60.0f, 2.0f) - 1.0f));
                float r = 0, g = 0, b = 0;

                if (hue < 60) { r = c; g = x; b = 0; }
                else if (hue < 120) { r = x; g = c; b = 0; }
                else if (hue < 180) { r = 0; g = c; b = x; }
                else if (hue < 240) { r = 0; g = x; b = c; }
                else if (hue < 300) { r = x; g = 0; b = c; }
                else { r = c; g = 0; b = x; }

                charText.setFillColor(sf::Color(
                    static_cast<std::uint8_t>(r * 255),
                    static_cast<std::uint8_t>(g * 255),
                    static_cast<std::uint8_t>(b * 255),
                    255
                ));
            } else {
                charText.setFillColor(fg.style.color);
            }

            // Glitch
            if (fg.style.isGlitching) {
                float gt = glitchTime * 10.0f + fg.glitchSeed * 100.0f;
                float trigger = std::sin(gt * 2.0f);

                if (trigger > 0.7f) {
                    drawPos.x += std::sin(gt * 50.0f) * 3.0f;
                    drawPos.y += std::cos(gt * 40.0f) * 2.0f;

                    sf::Text redText(font, sfChar, style.dialogueFontSize);
                    redText.setFillColor(sf::Color(255, 0, 0, 128));
                    redText.setPosition(drawPos + sf::Vector2f(-2.0f, 0.0f));
                    target.draw(redText);

                    sf::Text cyanText(font, sfChar, style.dialogueFontSize);
                    cyanText.setFillColor(sf::Color(0, 255, 255, 128));
                    cyanText.setPosition(drawPos + sf::Vector2f(2.0f, 0.0f));
                    target.draw(cyanText);
                }
            }

            charText.setPosition(drawPos);
            target.draw(charText);
        }

        // 強制觀看提示：右下角閃爍紅點
        if (isForcedRead && (!isCompleted || forcedWaitRemaining > 0.0f)) {
            sf::CircleShape dot(6.0f);
            dot.setFillColor(sf::Color(
                255, 100, 100,
                static_cast<std::uint8_t>(128 + 127 * std::sin(animTime * 5.0f))
            ));
            dot.setPosition(sf::Vector2f(
                style.posX + style.width - 30.0f,
                style.posY + style.height - 30.0f
            ));
            target.draw(dot);
        }

        drawFunctionButtons(target);
    }

    void drawFunctionButtons(sf::RenderTarget& target) {
        if (!buttonsEnabled) return;

        for (auto& btn : functionButtons) {
            if (btn.isActive) {
                btn.shape.setFillColor(buttonsStyle.activeBgColor);
                btn.shape.setOutlineColor(buttonsStyle.hoverOutlineColor);
            } else if (btn.isHovered) {
                btn.shape.setFillColor(buttonsStyle.hoverBgColor);
                btn.shape.setOutlineColor(buttonsStyle.hoverOutlineColor);
            } else {
                btn.shape.setFillColor(buttonsStyle.normalBgColor);
                btn.shape.setOutlineColor(buttonsStyle.outlineColor);
            }

            const bool hoverImageReady = buttonsStyle.hoverImage.enabled &&
                                         btn.hoverNine.isInitialized();
            const bool normalImageReady = buttonsStyle.normalImage.enabled &&
                                          btn.normalNine.isInitialized();
            if ((btn.isHovered || btn.isActive) && hoverImageReady) {
                btn.hoverNine.draw(target);
            } else if (normalImageReady) {
                btn.normalNine.draw(target);
            } else {
                target.draw(btn.shape);
            }
            if (btn.text) target.draw(*btn.text);
        }
    }

        void markAsRead(const std::string& nodeId) {
        readNodes.insert(nodeId);
    }

    bool isRead(const std::string& nodeId) const {
        return readNodes.find(nodeId) != readNodes.end();
    }

    void setCurrentNodeKey(const std::string& key) {
        currentReadKey = key;
    }

    // ⚠️ 新增：檢查是否可以跳過
    bool canSkipCurrent() const {
        if (!ConfigManager::config.text.skipUnread && !isRead(currentReadKey)) {
            return false;
        }
        if (isForcedRead) return false;
        return true;
    }
};