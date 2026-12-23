#pragma once

#include "GameCore.h"

namespace StageFive {
// Borrow local dynamic objects for one frame. Playback owns its detached copy.
class WorldView {
public:
    void ReadLocal(const StageTwo::Game& game, glm::vec3 cameraPosition);
    void ReadSnapshot(const JellyCore::WorldSnapshot& snapshot, const std::string& localId,
        const StageAsset::Json& scene);

    const std::vector<StageTwo::Jelly>& Jellies() const;
    glm::mat4 JellyModel(const glm::mat4& pose, glm::vec3 start, const glm::mat4& drawModel,
        glm::vec3 meshMin, glm::vec3 meshMax) const;
    float CameraSize() const;
    bool RendererHidden(const std::string& id) const;
    glm::mat4 BodyTransform(const std::string& id) const;
    glm::mat4 RotorTransform(const std::string& id) const;
    std::optional<float> PuddingTime(const std::string& id) const;

    std::string mode = "classic";
    JellyCore::Counter elapsedMs = 0;
    std::vector<JellyCore::TileState> tiles;
    std::map<std::string, glm::vec3> tints;
    std::optional<JellyCore::MatchResult> result;
    JellyCore::PlayerState player;
    std::vector<JellyCore::PlayerState> others;
    glm::vec3 camera{};
    glm::quat cameraRotation{1, 0, 0, 0};
    std::array<glm::ivec3, 6> goalColors{};
    JellyCore::Counter tick = 0;
    bool paused = false;

private:
    const StageTwo::PhysicsWorld* local = nullptr;
    std::vector<StageTwo::Jelly> jellies;
    std::map<std::string, glm::mat4> bodies, rotors;
    std::map<std::string, float> pudding;
    std::set<std::string> hidden;
};

// Fit the exported cookie mesh to the collision box without modifying the source asset.
class TileVisual {
public:
    struct Instance {
        glm::mat4 model;
        std::optional<glm::vec3> tint;
    };

    TileVisual(const StageAsset::ContentSource& content, const StageAsset::Json& scene);
    std::optional<Instance> Sample(const JellyCore::TileState& tile, JellyCore::Counter elapsedMs) const;
    static constexpr glm::vec4 milkColor{0.99f, 0.97f, 0.94f, 1.0f};
    std::size_t index = 0;

private:
    glm::mat4 model{1};
};

class SnapshotPlayback {
public:
    SnapshotPlayback(const StageAsset::Json& recording, const StageAsset::Json& scene);
    void Restart();
    void Advance(double seconds);
    const WorldView& View() const { return view; }

private:
    const StageAsset::Json& scene;
    std::string localId;
    double fixedSeconds, elapsed = 0;
    std::vector<JellyCore::WorldSnapshot> frames;
    std::size_t index = 0;
    WorldView view;
};
}
