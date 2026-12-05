#pragma once

#include "RuntimeSession.h"
#include "StageTwoPhysics.h"

namespace StageTwo {
class Game {
public:
    Game(const std::filesystem::path& root, const StageAsset::Json& scene, std::uint32_t seed, EventSink report = {});
    Game(const StageAsset::ContentSource& content, const StageAsset::Json& scene, std::uint32_t seed, EventSink report = {});
    void Restart(std::uint32_t seed);
    void Advance(double seconds, const Input& input, bool suspendTimer = false);
    void SetPaused(bool value);
    void PlacePlayer(glm::vec3 position);
    void PlaceAtScale();

    Session& GetSession() { return runtime.RulesSession(); }
    const Session& GetSession() const { return runtime.RulesSession(); }
    PhysicsWorld& GetPhysics() { return *world; }
    const PhysicsWorld& GetPhysics() const { return *world; }
    const PlayerMotor& GetPlayer() const { return motor; }
    glm::vec3 GetCameraPosition() const { return cameraPosition; }
    glm::quat GetCameraRotation() const { return cameraRotation; }
    bool IsPaused() const { return runtime.IsPaused(); }
    std::size_t GetFixedSteps() const { return fixedSteps; }

private:
    PlayerMotor MakeMotor(glm::vec3 position) const;
    void UpdateCamera(float seconds);
    void Emit(std::string_view event, std::size_t value = 0) const;

    StageAsset::ContentSource content;
    const StageAsset::Json& scene;
    EventSink report;
    RuntimeSession runtime;
    std::unique_ptr<PhysicsWorld> world;
    PlayerMotor motor;
    glm::quat cameraRotation;
    glm::vec3 cameraOffset, cameraPosition{}, cameraVelocity{};
    glm::vec2 inputAxes{};
    std::size_t fixedSteps = 0;
    float smoothSeconds;
};

std::string_view ColorName(ColorType type);
void VerifyPlay(const std::filesystem::path& root, const StageAsset::Json& scene, EventSink report = {});
void VerifyGrownScale(const std::filesystem::path& root, const StageAsset::Json& scene, EventSink report = {});
}
