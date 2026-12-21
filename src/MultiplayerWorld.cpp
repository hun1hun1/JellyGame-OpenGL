#include "MultiplayerWorld.h"

#include "UnitySpace.h"
#include "ModeRules.h"

#include <algorithm>

namespace JellyCore {
using namespace StageTwo;

MultiplayerWorld::MultiplayerWorld(const StageAsset::ContentSource& content, const StageAsset::Json& scene,
    std::uint32_t seed, EventSink report)
    : scene(scene), rules(ReadRules(scene)), cameraRotation(StageAsset::Rotation(scene.at("cameraRotation"))),
      seed(seed), physics(content, scene, std::move(report), seed)
{
}

bool MultiplayerWorld::AddPlayer(const std::string& id, EventSink report)
{
    if (id.empty() || players.count(id)) {
        return false;
    }
    const auto spawn = UnitySpace::ConvertVector(StageAsset::Vec3(scene.at("spawn")));
    players.emplace(id, Actor{report, MakeMotor(scene, spawn), Session(rules, seed, report)});
    try {
        if (physics.AddPlayer(id, std::move(report))) {
            return true;
        }
    } catch (...) {
        players.erase(id);
        throw;
    }
    players.erase(id);
    return false;
}

void MultiplayerWorld::RemovePlayer(const std::string& id)
{
    physics.RemovePlayer(id);
    players.erase(id);
    float depth = 0;
    for (const auto& [key, actor] : players) {
        depth = std::max(depth, actor.session.GetState().scaleDepth);
    }
    physics.SetScaleDepth(depth);
}

void MultiplayerWorld::Start(std::uint32_t seed, Goal goal)
{
    for (auto& [id, actor] : players) {
        actor.session.Restart(seed, goal);
    }
}

void MultiplayerWorld::ApplyMode(const ModeRules& mode, bool beforeMovement)
{
    modes = &mode;
    if (beforeMovement) {
        for (const auto& tile : mode.Tiles()) {
            physics.SetTile(tile.id, tile.position, tile.phase != "gone");
        }
    }
    for (auto& [id, actor] : players) {
        const auto& player = mode.Player(id);
        if (!mode.Active(id)) {
            if (actor.present) {
                physics.RemovePlayer(id);
                actor.present = false;
            }
            continue;
        }
        if (!actor.present) {
            actor.session.Respawn();
            physics.AddPlayer(id, actor.report);
            actor.present = true;
        }
        if (mode.Relocations().count(id)) {
            actor.motor = MakeMotor(scene, player.position);
            actor.axes = {};
            physics.PlacePlayer(id, player.position);
        }
        physics.SetPlayerScale(id, player.status.modelScale);
    }
}

void MultiplayerWorld::Move(const std::string& id, double seconds, const Input& input)
{
    auto& actor = players.at(id);
    const auto delta = static_cast<float>(seconds);
    const auto& status = modes->Player(id).status;
    if (actor.present) {
        AdvanceMotor(actor.motor, actor.axes, delta, input, cameraRotation, status, actor.report,
            [&](glm::vec3 displacement) { return physics.MovePlayer(id, displacement, delta); });
    }
}

void MultiplayerWorld::Step(double seconds)
{
    const auto delta = static_cast<float>(seconds);
    if (modes->UsesAbsorption()) {
        physics.ResolveAbsorptions();
    } else {
        physics.DiscardCandidates();
    }
    physics.AdvanceMap(delta);
    physics.PreparePhysics(delta);
    physics.Simulate(delta);
    physics.DispatchEnvironmentContacts();
    if (!modes->UsesAbsorption()) {
        return;
    }
    for (auto& [id, actor] : players) {
        if (actor.present) {
            physics.DispatchContacts(id, delta, actor.motor.GetRotation(), actor.session, modes->Mode() == "classic");
        }
    }
    float depth = 0;
    for (auto& [id, actor] : players) {
        if (!actor.present) {
            continue;
        }
        auto& session = actor.session;
        if (session.GetState().outcome == Outcome::Playing) {
            // Classic stars depend on the session's elapsed time even though the
            // host determines when the room ends.
            session.Update(seconds, {});
        }
        session.UpdateUnscaled(seconds);
        const auto& status = session.GetState();
        physics.SetPlayerScale(id, status.modelScale);
        depth = std::max(depth, status.scaleDepth);
    }
    physics.SetScaleDepth(depth);
}

const Session& MultiplayerWorld::GetSession(const std::string& id) const
{
    return players.at(id).session;
}

const PlayerMotor& MultiplayerWorld::GetPlayer(const std::string& id) const
{
    return players.at(id).motor;
}

bool MultiplayerWorld::IsSteppingMilk(const std::string& id) const
{
    return physics.IsSteppingMilk(id);
}
}
