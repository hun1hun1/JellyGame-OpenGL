#include "MobilePresentation.h"

#include <utility>

namespace {
StageTen::Sprite Control(StageTen::Primitive primitive, glm::vec2 center, glm::vec2 radius, glm::vec4 tint)
{
    return {{}, center - radius, radius * 2.0f, tint, primitive};
}
}

MobilePresentation::MobilePresentation(const StageAsset::Json& presentation, const StageAsset::Json&,
    StageFive::Audio& audio, const UserFiles& userFiles, StageTwo::EventSink report)
    : ui(presentation, audio, std::move(report), userFiles, true)
{
}

StageFive::Command MobilePresentation::Update(const ScreenInput& input, double seconds, bool blockGameActions)
{
    auto actions = input;
    // The settings and result screens use Back to reach the menu that Tab opens on desktop.
    if (actions.backPressed && (GetScreen() == StageFive::Screen::Settings || GetScreen() == StageFive::Screen::Result)) {
        actions.backPressed = false;
        actions.menuPressed = true;
    }
    return ui.Update(actions, seconds, blockGameActions);
}

std::vector<StageTen::Sprite> MobilePresentation::Draw(const StageTwo::Status& status, glm::vec2 axes, bool jumpDown,
    bool goalReached, const glm::mat4& viewProjection, const glm::vec3& player) const
{
    using namespace StageTen;
    std::vector<Sprite> controls;
    if (PlaysGame()) {
        constexpr glm::vec4 background{0.025f, 0.032f, 0.047f, 0.54f};
        constexpr glm::vec4 rim{0.83f, 0.9f, 1.0f, 0.78f};
        constexpr glm::vec4 held{0.60f, 0.82f, 1.0f, 0.82f};
        const auto knobCenter = moveCenter + axes * moveRadius * 0.57f;
        controls = {
            Control(Primitive::Circle, moveCenter, moveRadius, background),
            Control(Primitive::Ring, moveCenter, moveRadius, rim),
            Control(Primitive::Circle, knobCenter, moveRadius * 0.38f, rim),
            Control(Primitive::Circle, jumpCenter, jumpRadius, jumpDown ? held : background),
            Control(Primitive::Ring, jumpCenter, jumpRadius, rim),
            Control(Primitive::Arrow, jumpCenter, jumpRadius * 0.52f, jumpDown ? background : rim),
        };
    }
    return ui.Draw(status, goalReached, viewProjection, player, glm::vec2(1), controls);
}
