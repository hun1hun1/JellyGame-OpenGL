
#include "SessionInput.h"

#include <stdexcept>
#include <utility>

namespace JellyCore {

SessionInput::SessionInput(std::string matchId)
    : matchId(std::move(matchId))
{
    if (this->matchId.empty()) {
        throw std::invalid_argument(
            "Invalid input match identity");
    }
}

void SessionInput::Sample(
    glm::vec2 axes,
    bool jumpHeld)
{
    this->axes = axes;

    if (jumpHeld && !previousJumpHeld) {
        pendingJump = true;
    }

    previousJumpHeld = jumpHeld;
}

PlayerInput SessionInput::Build()
{
    const bool jumpPressed =
        std::exchange(pendingJump, false);

    if (jumpPressed) {
        ++jumpId;
    }

    return {
        matchId,
        ++sequence,
        jumpId,
        axes,
        jumpPressed
    };
}

}
