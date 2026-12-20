#include "GameSimulation.h"
#include "ProfileScope.h"

#include "UnitySpace.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace StageTwo {
namespace {
using namespace StageAsset;

glm::vec3 WorldVector(const Json& value)
{
    return UnitySpace::ConvertVector(Vec3(value));
}

float StepAxis(float current, float requested, float delta)
{
    if (current * requested < 0) {
        current = 0;
    }
    const float distance = requested - current;
    return current + std::clamp(distance, -3.0f * delta, 3.0f * delta);
}
}

using namespace StageAsset;

Game::Game(const std::filesystem::path& root, const Json& scene, std::uint32_t seed, EventSink report)
    : Game(ContentSource(root), scene, seed, std::move(report))
{
}

Game::Game(const ContentSource& content, const Json& scene, std::uint32_t seed, EventSink report)
    : scene(scene), report(std::move(report)), runtime(scene, seed, this->report),
      world(std::make_unique<PhysicsWorld>(content, scene, this->report, seed)),
      motor(MakeMotor(WorldVector(scene.at("spawn")))), cameraRotation(Rotation(scene.at("cameraRotation"))),
      cameraOffset(WorldVector(scene.at("cameraOffset"))), cameraPosition(motor.GetPosition() + cameraOffset),
      smoothSeconds(scene.at("cameraSmooth"))
{
}

PlayerMotor Game::MakeMotor(glm::vec3 position) const
{
    return PlayerMotor(position, UnitySpace::ConvertRotation(Rotation(scene.at("playerRotation"))),
        scene.at("playerGravity"), scene.at("terminalSpeed"), scene.at("rotateSpeed"));
}

void Game::Emit(std::string_view event, std::size_t value) const
{
    if (report) {
        report(event, value);
    }
}

void Game::PlacePlayer(glm::vec3 position)
{
    world->PlacePlayer(position);
    motor = MakeMotor(position);
    cameraPosition = position + cameraOffset;
    cameraVelocity = glm::vec3(0);
}

void Game::PlaceAtScale()
{
    const auto center = WorldVector(scene.at("scaleTrigger").at("boundsCenter"));
    PlacePlayer(center + glm::vec3(0, 4, 0));
}

void Game::Restart(std::uint32_t seed)
{
    world->Restart(seed);
    const ProfileScope profile(ProfilePhase::SessionReset);
    runtime.Restart(seed);
    inputAxes = glm::vec2(0);
    fixedSteps = 0;
    PlacePlayer(WorldVector(scene.at("spawn")));
}

void Game::UpdateCamera(float seconds)
{
    const auto destination = world->PlayerPosition() + cameraOffset;
    const auto change = cameraPosition - destination;
    const float omega = 2.0f / std::max(0.0001f, smoothSeconds);
    const float x = omega * seconds;
    const float decay = 1 / (1 + x + 0.48f * x * x + 0.235f * x * x * x);
    const auto temporary = (cameraVelocity + omega * change) * seconds;
    cameraVelocity = (cameraVelocity - omega * temporary) * decay;
    cameraPosition = destination + (change + temporary) * decay;
}

void Game::SetPaused(bool value)
{
    runtime.SetPaused(value);
}

void Game::Advance(double seconds, const Input& input, bool suspendTimer)
{
    runtime.Advance(seconds, input, suspendTimer, [&](const FrameEvent& frame, bool playing) {
        const float delta = static_cast<float>(frame.deltaSeconds);
        switch (frame.phase) {
        case FramePhase::FixedUpdate: {
            const ProfileScope profile(ProfilePhase::PhysicsPrepare);
            const CpuWorkScope cpuWork("cpu_physics_prepare");
            world->PreparePhysics(delta);
            break;
        }
        case FramePhase::Physics: {
            const ProfileScope profile(ProfilePhase::PhysicsStep);
            const CpuWorkScope cpuWork("cpu_physics_step");
            world->Simulate(delta);
            AddCpuWorkCount(CpuWorkCounter::FixedSteps);
            ++fixedSteps;
            break;
        }
        case FramePhase::PhysicsEvents: {
            const ProfileScope profile(ProfilePhase::PhysicsContacts);
            const CpuWorkScope cpuWork("cpu_physics_contacts");
            world->DispatchContacts(delta, motor.GetRotation(), GetSession());
            break;
        }
        case FramePhase::Update:
            if (playing) {
                {
                    const ProfileScope profile(ProfilePhase::GameMap);
                    world->AdvanceMap(delta);
                }
                inputAxes = {StepAxis(inputAxes.x, input.axes.x, delta), StepAxis(inputAxes.y, input.axes.y, delta)};
                const auto before = motor.GetMode();
                const auto& status = GetSession().GetState();
                motor.Update(delta, {inputAxes, input.jump}, cameraRotation, status.moveSpeed, status.jumpForce,
                    [&](glm::vec3 displacement) { return world->MovePlayer(displacement, delta); });
                if (before != motor.GetMode()) {
                    constexpr std::array<std::string_view, 3> events{"Idle", "Move", "Jump"};
                    Emit(events.at(static_cast<std::size_t>(motor.GetMode())));
                }
            }
            break;
        case FramePhase::LateUpdate:
            UpdateCamera(delta);
            break;
        case FramePhase::Ui:
        case FramePhase::Input:
            break;
        }
    }, [&](const Status& status) {
        world->SetPlayerScale(status.modelScale);
        world->SetScaleDepth(status.scaleDepth);
    });
}
}
