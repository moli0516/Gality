#pragma once
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <functional>
#include <optional>
#include <algorithm>
#include <cctype>

#include "../fx/FXParams.hpp"

class Blackboard;

enum class CharSlot {
    Left,
    Center,
    Right
};

enum class CharPersistenceMode {
    Persist,
    Legacy
};

inline const char* charPersistenceModeName(CharPersistenceMode mode) {
    return mode == CharPersistenceMode::Legacy ? "legacy" : "persist";
}

inline CharPersistenceMode parseCharPersistenceMode(const std::string& value,
                                                    CharPersistenceMode fallback = CharPersistenceMode::Persist) {
    std::string lowered = value;
    std::transform(lowered.begin(), lowered.end(), lowered.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (lowered == "legacy") return CharPersistenceMode::Legacy;
    if (lowered == "persist") return CharPersistenceMode::Persist;
    return fallback;
}

// Parse a slot directive value (`left` / `center` / `right`).
// Case-insensitive and whitespace-trimmed; empty or unknown values yield
// std::nullopt, which callers treat as `none`.
inline std::optional<CharSlot> parseSlotDirective(const std::string& value) {
    const size_t start = value.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return std::nullopt;
    const size_t end = value.find_last_not_of(" \t\r\n");
    std::string trimmed = value.substr(start, end - start + 1);
    std::transform(trimmed.begin(), trimmed.end(), trimmed.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (trimmed == "left") return CharSlot::Left;
    if (trimmed == "center") return CharSlot::Center;
    if (trimmed == "right") return CharSlot::Right;
    return std::nullopt;
}

enum class NodeType {
    Dialogue,
    Choice,
    Action,
    Condition
};

enum class CharacterPartKind {
    Overlay,
    Mouth,
    Blink
};

struct CharacterParts {
    std::string blink;
    std::string mouth;
    std::string overlay;

    bool empty() const {
        return blink.empty() && mouth.empty() && overlay.empty();
    }

    std::string& field(CharacterPartKind kind) {
        switch (kind) {
            case CharacterPartKind::Overlay: return overlay;
            case CharacterPartKind::Mouth:   return mouth;
            case CharacterPartKind::Blink:   return blink;
        }
        return overlay;
    }

    const std::string& field(CharacterPartKind kind) const {
        switch (kind) {
            case CharacterPartKind::Overlay: return overlay;
            case CharacterPartKind::Mouth:   return mouth;
            case CharacterPartKind::Blink:   return blink;
        }
        return overlay;
    }

    bool operator==(const CharacterParts& other) const {
        return blink == other.blink && mouth == other.mouth && overlay == other.overlay;
    }

    bool operator!=(const CharacterParts& other) const {
        return !(*this == other);
    }
};

struct CharacterPartDirectives {
    std::optional<std::string> blink;
    std::optional<std::string> mouth;
    std::optional<std::string> overlay;
};

struct VariableMutation {
    std::string variable;
    std::string op;
    int value = 0;
};

class StoryNode;
struct ChoiceOption {
    std::string text;
    std::string targetNodeId;
    std::string conditionVar;
    int conditionValue = 0;
    std::shared_ptr<StoryNode> nextNode = nullptr;
};

class StoryNode {
public:
    std::string id;
    NodeType type = NodeType::Dialogue;

    std::string speaker;
    std::string text;

    std::string bg;
    std::string cg;
    std::string bgm;
    std::string cv;
    std::string bgImagePath;
    std::string cgImagePath;
        // ⚠️ 新增：通知
    std::string notifyType;
    std::string notifyTitle;
    std::string notifySubtitle;
    std::string bgmPath;
    std::string voicePath;
    std::string characterSpritePath;

    std::string weather = "none";
    float shake = 0.0f;

    // FX Registry directive (`fx:`); applies to the persistent FX chain.
    FXDirective fx;

    std::string transitionMask = "";
    float transitionDuration = 1.0f;

    std::map<CharSlot, std::string> slotTextures;
    std::map<CharSlot, std::string> slotBaseDirectives;
    std::map<CharSlot, CharacterParts> slotParts;
    std::map<CharSlot, CharacterPartDirectives> slotPartDirectives;
    std::optional<CharSlot> activeSlot = CharSlot::Center;
    bool activeSlotSpecified = false;

    // Per-node `speaking_char` directive: mouth animation only, node-scoped.
    // `speakingCharSpecified` distinguishes "not declared" (the mouth follows
    // the active slot) from an explicit `none` (`speakingChar == std::nullopt`,
    // mouth stays closed). Never persisted or copied between nodes.
    std::optional<CharSlot> speakingChar;
    bool speakingCharSpecified = false;

    std::vector<ChoiceOption> choices;

    std::vector<VariableMutation> mutations;
    std::function<void(Blackboard&)> actionFunc = nullptr;

    std::string thenNodeId;
    std::string elseNodeId;
    std::function<std::shared_ptr<StoryNode>(Blackboard&)> conditionFunc = nullptr;

    std::string nextNodeId;
    std::shared_ptr<StoryNode> defaultNext = nullptr;
    std::shared_ptr<StoryNode> nextNode = nullptr;

    // ⚠️ 新增：強制觀看
    bool noSkip = false;
    float noSkipWait = 0.0f;

    StoryNode() = default;
    StoryNode(const std::string& nodeId, NodeType nodeType)
        : id(nodeId), type(nodeType) {}
};