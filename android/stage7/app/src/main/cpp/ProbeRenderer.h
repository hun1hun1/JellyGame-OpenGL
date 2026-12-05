#pragma once

#include "PlatformFrame.h"
#include "StageAsset.h"
#include "StageTenDraw.h"

#include <memory>

struct SDL_Window;
namespace StageTwo { class Game; }

class ProbeRenderer {
public:
    ProbeRenderer();
    ~ProbeRenderer();
    ProbeRenderer(const ProbeRenderer&) = delete;
    ProbeRenderer& operator=(const ProbeRenderer&) = delete;

    void Initialize(SDL_Window* window, const StageAsset::ContentSource& content,
        const StageAsset::Json& play, const StageAsset::Json& presentation);
    void ReleasePresentationSurface();
    glm::mat4 ViewProjection(const StageTwo::Game& game) const;
    bool Render(const StageTwo::Game& game, const std::vector<StageTen::Sprite>& sprites,
        const CanvasViewport& canvas, glm::vec2 logicalSize, bool showWorld, bool showMinimap, float frameSeconds);
    void RequestCapture(std::filesystem::path path);

private:
    class State;
    std::unique_ptr<State> state;
};
