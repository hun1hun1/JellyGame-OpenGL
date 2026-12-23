#pragma once

#include <string>
#include <vector>

namespace StageFive {
// UI writes one released button. The game thread owns the displayed state.
struct OnlinePanel {
    struct Button {
        std::string action, label;
        bool selected = false;
    };
    bool active = false, playing = false, loading = false;
    bool showClassicGoal = true;
    std::string action, title, detail, notice, hud;
    std::vector<Button> buttons;
};
}
