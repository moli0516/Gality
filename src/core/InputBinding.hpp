#pragma once
#include <SFML/Window/Keyboard.hpp>
#include <string>
#include <unordered_map>
#include <iostream>
#include "ConfigManager.hpp"

// ============================================================================
// InputBinding — 按鍵綁定系統
// ============================================================================
class InputBinding {
public:
    // 預設鍵位表
    static void initializeDefaults() {
        auto& kb = ConfigManager::config.keyBindings;

        if (kb["quickSave"] == 0)    kb["quickSave"]    = static_cast<int>(sf::Keyboard::Key::F5);
        if (kb["quickLoad"] == 0)    kb["quickLoad"]    = static_cast<int>(sf::Keyboard::Key::F9);
        if (kb["screenshot"] == 0)   kb["screenshot"]   = static_cast<int>(sf::Keyboard::Key::F12);
        if (kb["debugOverlay"] == 0) kb["debugOverlay"] = static_cast<int>(sf::Keyboard::Key::F1);
        if (kb["nodeGraph"] == 0)    kb["nodeGraph"]    = static_cast<int>(sf::Keyboard::Key::F2);
        if (kb["backlog"] == 0)      kb["backlog"]      = static_cast<int>(sf::Keyboard::Key::Tab);
        if (kb["rollback"] == 0)     kb["rollback"]     = static_cast<int>(sf::Keyboard::Key::Backspace);
        if (kb["skip"] == 0)         kb["skip"]         = static_cast<int>(sf::Keyboard::Key::LControl);
        if (kb["auto"] == 0)         kb["auto"]         = static_cast<int>(sf::Keyboard::Key::A);
        if (kb["hide"] == 0)         kb["hide"]         = static_cast<int>(sf::Keyboard::Key::H);
    }

    // 查詢某個動作是否被指定按鍵觸發
    static bool matches(const std::string& action, sf::Keyboard::Key key) {
        auto it = ConfigManager::config.keyBindings.find(action);
        if (it == ConfigManager::config.keyBindings.end()) return false;
        return it->second == static_cast<int>(key);
    }

    // 取得動作目前的鍵位（用於顯示）
    static sf::Keyboard::Key getKey(const std::string& action) {
        auto it = ConfigManager::config.keyBindings.find(action);
        if (it == ConfigManager::config.keyBindings.end()) {
            return sf::Keyboard::Key::Unknown;
        }
        return static_cast<sf::Keyboard::Key>(it->second);
    }

    // 重新綁定
    static void rebind(const std::string& action, sf::Keyboard::Key key) {
        ConfigManager::config.keyBindings[action] = static_cast<int>(key);
    }

    // 把 sf::Keyboard::Key 轉成人類可讀字串
    static std::string keyToString(sf::Keyboard::Key key) {
        switch (key) {
            case sf::Keyboard::Key::A: return "A";
            case sf::Keyboard::Key::B: return "B";
            case sf::Keyboard::Key::C: return "C";
            case sf::Keyboard::Key::D: return "D";
            case sf::Keyboard::Key::E: return "E";
            case sf::Keyboard::Key::F: return "F";
            case sf::Keyboard::Key::G: return "G";
            case sf::Keyboard::Key::H: return "H";
            case sf::Keyboard::Key::I: return "I";
            case sf::Keyboard::Key::J: return "J";
            case sf::Keyboard::Key::K: return "K";
            case sf::Keyboard::Key::L: return "L";
            case sf::Keyboard::Key::M: return "M";
            case sf::Keyboard::Key::N: return "N";
            case sf::Keyboard::Key::O: return "O";
            case sf::Keyboard::Key::P: return "P";
            case sf::Keyboard::Key::Q: return "Q";
            case sf::Keyboard::Key::R: return "R";
            case sf::Keyboard::Key::S: return "S";
            case sf::Keyboard::Key::T: return "T";
            case sf::Keyboard::Key::U: return "U";
            case sf::Keyboard::Key::V: return "V";
            case sf::Keyboard::Key::W: return "W";
            case sf::Keyboard::Key::X: return "X";
            case sf::Keyboard::Key::Y: return "Y";
            case sf::Keyboard::Key::Z: return "Z";
            case sf::Keyboard::Key::Num0: return "Num0";
            case sf::Keyboard::Key::Num1: return "Num1";
            case sf::Keyboard::Key::Num2: return "Num2";
            case sf::Keyboard::Key::Num3: return "Num3";
            case sf::Keyboard::Key::Num4: return "Num4";
            case sf::Keyboard::Key::Num5: return "Num5";
            case sf::Keyboard::Key::Num6: return "Num6";
            case sf::Keyboard::Key::Num7: return "Num7";
            case sf::Keyboard::Key::Num8: return "Num8";
            case sf::Keyboard::Key::Num9: return "Num9";
            case sf::Keyboard::Key::F1:  return "F1";
            case sf::Keyboard::Key::F2:  return "F2";
            case sf::Keyboard::Key::F3:  return "F3";
            case sf::Keyboard::Key::F4:  return "F4";
            case sf::Keyboard::Key::F5:  return "F5";
            case sf::Keyboard::Key::F6:  return "F6";
            case sf::Keyboard::Key::F7:  return "F7";
            case sf::Keyboard::Key::F8:  return "F8";
            case sf::Keyboard::Key::F9:  return "F9";
            case sf::Keyboard::Key::F10: return "F10";
            case sf::Keyboard::Key::F11: return "F11";
            case sf::Keyboard::Key::F12: return "F12";
            case sf::Keyboard::Key::Tab:      return "Tab";
            case sf::Keyboard::Key::Backspace: return "Backspace";
            case sf::Keyboard::Key::Enter:    return "Enter";
            case sf::Keyboard::Key::Escape:   return "Escape";
            case sf::Keyboard::Key::Space:    return "Space";
            case sf::Keyboard::Key::LControl: return "L-Ctrl";
            case sf::Keyboard::Key::RControl: return "R-Ctrl";
            case sf::Keyboard::Key::LShift:   return "L-Shift";
            case sf::Keyboard::Key::RShift:   return "R-Shift";
            case sf::Keyboard::Key::LAlt:     return "L-Alt";
            case sf::Keyboard::Key::RAlt:     return "R-Alt";
            case sf::Keyboard::Key::Grave:    return "~";
            default: return "?";
        }
    }
};