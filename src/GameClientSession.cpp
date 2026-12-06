#include "GameClientSession.h"

namespace StageFive {
using namespace StageTwo;

GameClientSession::GameClientSession(Game& game, std::uint32_t seed)
    : game(game), seed(seed)
{
}

void GameClientSession::Restart()
{
    game.Restart(++seed);
}

void GameClientSession::Advance(Screen screen, bool acceptsGameInput, bool advanceWorld, double seconds, Input input,
    bool subdivideFrame)
{
    const bool helpOpen = screen == Screen::Help;
    // The world keeps updating behind Help while the HUD timer is suspended.
    game.SetPaused(screen != Screen::Game && !helpOpen);
    if (!advanceWorld) {
        return;
    }
    input = acceptsGameInput ? input : Input{};
    input.togglePause = false;
    if (!subdivideFrame || game.IsPaused() || seconds <= 0) {
        game.Advance(seconds, input, helpOpen);
        return;
    }
    // A 30 FPS render frame can drive two updates with the same held input. Edges belong to the first update.
    game.Advance(seconds * 0.5, input, helpOpen);
    input.jump = false;
    input.commands = {};
    game.Advance(seconds * 0.5, input, helpOpen);
}

GameClientFrame GameClientSession::ReadFrame(Screen screen) const
{
    GameClientFrame frame;
    const auto& status = game.GetSession().GetState();
    if ((screen == Screen::Game || screen == Screen::Help) &&
        (status.outcome == Outcome::Success || status.outcome == Outcome::Failure)) {
        frame.resultStars = status.stars;
    }
    frame.footsteps = screen == Screen::Game && status.outcome == Outcome::Playing &&
        game.GetPlayer().GetMode() == MoveMode::Move;
    frame.steppingMilk = game.GetPhysics().IsSteppingMilk();
    return frame;
}
}
