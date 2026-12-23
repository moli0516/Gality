#pragma once
#ifdef GALITY_DEV_BUILD

#include <memory>
#include <optional>
#include <utility>

#include "CharacterStageState.hpp"
#include "StoryExecutor.hpp"
#include "StoryNode.hpp"

namespace gality::debug {

inline void resetCharacterStageForJump(CharacterStageState& stage) {
    stage.restore({}, {}, std::nullopt);
}

template <typename ResetPresentation>
inline void jumpToNodeForDebug(CharacterStageState& stage,
                               StoryExecutor& executor,
                               const std::shared_ptr<StoryNode>& target,
                               ResetPresentation&& resetPresentation) {
    if (!target) return;
    resetCharacterStageForJump(stage);
    resetPresentation();
    executor.start(target);
}

} // namespace gality::debug

#endif
