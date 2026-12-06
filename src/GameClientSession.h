#pragma once

#include "GameSimulation.h"
#include "ScreenFlow.h"

#include <optional>

namespace StageFive {
struct GameClientFrame {
    std::optional<int> resultStars;
    bool footsteps = false;
    bool steppingMilk = false;
};

class GameClientSession {
public:
    GameClientSession(StageTwo::Game& game, std::uint32_t seed);
    void Restart();
    void Advance(Screen screen, bool acceptsGameInput, bool advanceWorld, double seconds, StageTwo::Input input,
        bool subdivideFrame = false);
    GameClientFrame ReadFrame(Screen screen) const;
    std::uint32_t Seed() const { return seed; }

private:
    StageTwo::Game& game;
    std::uint32_t seed;
};
}
