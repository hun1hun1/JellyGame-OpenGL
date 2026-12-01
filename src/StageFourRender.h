#pragma once

#include "StageRenderer.h"

namespace StageFour {
struct Item {
    const StageRender::Draw* draw;
    const StageAsset::Json* source;
    const StageRender::MeshBuffer* mesh;
    glm::mat4 model;
    bool player = false;
};

struct Frame {
    glm::mat4 view, projection;
    glm::vec3 camera, player;
    glm::quat rotation;
    glm::vec3 playerColor;
    float time, delta;
    bool orthographic, comparison, originalColors, previewLens;
};

class Passes {
public:
    Passes(const std::filesystem::path& root, const StageAsset::Json& visual, IWICImagingFactory* images);
    ~Passes();
    void Render(const std::vector<Item>& items, const Frame& frame, int width, int height);
    void CaptureMinimap(const std::filesystem::path& path);
    void ResetCamera();

private:
    class State;
    std::unique_ptr<State> state;
};
}
