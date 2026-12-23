#pragma once

#include <string>
#include <vector>

namespace StageFive {
struct OnlineHud {
    bool showClassicGoal = false, showMinimap = false;
    std::string heading, objective, stats, rank;
};

// UI writes one released button. The game thread owns the displayed state.
struct OnlinePanel {
    struct Button {
        std::string action, label;
        bool selected = false;
    };
    bool active = false, playing = false, loading = false;
    OnlineHud hud;
    std::string action, title, detail, notice;
    std::vector<Button> buttons;
};
}
