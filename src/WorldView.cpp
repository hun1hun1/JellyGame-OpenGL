#include "WorldView.h"
#include "UnitySpace.h"

#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <stdexcept>

namespace StageFive {
using namespace StageAsset;

void WorldView::ReadLocal(const StageTwo::Game& game, glm::vec3 cameraPosition)
{
    if (!local && (!jellies.empty() || !tiles.empty())) {
        *this = WorldView{};
    }
    local = &game.GetPhysics();
    player = JellyCore::ReadPlayer(game);
    others.clear();
    tick = game.GetFixedSteps();
    paused = game.IsPaused();
    camera = cameraPosition;
    cameraRotation = game.GetCameraRotation();
    goalColors = game.GetSession().GetRules().goalColors;
}

void WorldView::ReadSnapshot(const JellyCore::WorldSnapshot& snapshot, const std::string& localId,
    const Json& data)
{
    WorldView next;
    next.tick = snapshot.tick;
    next.mode = snapshot.mode;
    next.elapsedMs = snapshot.elapsedMs;
    next.tiles = snapshot.tiles;
    next.result = snapshot.result;
    for (const auto& state : snapshot.players) {
        if (state.id == localId) {
            next.player = state;
        } else {
            next.others.push_back(state);
        }
    }
    if (next.player.id.empty()) {
        throw std::invalid_argument("Missing local player in snapshot");
    }
    next.camera = next.player.position + UnitySpace::ConvertVector(Vec3(data.at("cameraOffset")));
    if (!next.tiles.empty()) {
        // Keep the survival arena in view when the player jumps or falls through a tile.
        next.camera.y += next.tiles.front().position.y - next.player.position.y;
    }
    next.cameraRotation = Rotation(data.at("cameraRotation"));
    for (const auto& entry : data.at("colorRules")) {
        next.goalColors.at(entry.at("type").get<std::size_t>()) =
            glm::ivec3(glm::round(glm::vec3(Color(entry.at("color"))) * 255.0f));
    }
    // Authored draws use scene indices. Absent IDs in a full frame stay hidden.
    std::map<std::string, std::size_t> indices;
    for (const auto& source : data.at("jellies")) {
        indices.emplace(source.at("id").get<std::string>(), next.jellies.size());
        next.jellies.emplace_back().consumed = true;
    }
    for (const auto& state : snapshot.jellies) {
        if (state.visualTemplate >= 0) {
            data.at("map").at("templates").at(static_cast<std::size_t>(state.visualTemplate));
        }
        auto& jelly = state.visualTemplate < 0 ? next.jellies.at(indices.at(state.id)) : next.jellies.emplace_back();
        if (state.tint) {
            next.tints[state.id] = glm::vec3(*state.tint) / 255.0f;
        }
        jelly.id = state.id;
        jelly.targetPlayerId = state.targetPlayerId;
        jelly.consumed = false;
        jelly.visualTemplate = state.visualTemplate;
        jelly.type = state.type;
        jelly.position = state.position;
        jelly.rotation = state.rotation;
        jelly.walkTime = state.walkTime;
        jelly.walking = state.walking;
        jelly.absorbing = state.absorbing;
    }
    next.bodies = snapshot.bodies;
    next.rotors = snapshot.rotors;
    next.pudding = snapshot.pudding;
    next.hidden = snapshot.hidden;
    *this = std::move(next);
}

const std::vector<StageTwo::Jelly>& WorldView::Jellies() const
{
    return local ? local->GetJellies() : jellies;
}

glm::mat4 WorldView::JellyModel(const glm::mat4& pose, glm::vec3 start, const glm::mat4& drawModel,
    glm::vec3 meshMin, glm::vec3 meshMax) const
{
    auto model = pose * glm::translate(glm::mat4(1), -start) * drawModel;
    if (mode == "survival") {
        // A pickup's Y tracks its feet, including during a fall. Project the rotated
        // mesh bounds onto world Y because the exported bear stands along local Z.
        const glm::vec3 vertical(model[0].y, model[1].y, model[2].y);
        const auto bottom = glm::min(vertical * meshMin, vertical * meshMax);
        model[3].y = pose[3].y - (bottom.x + bottom.y + bottom.z);
    }
    return model;
}

float WorldView::CameraSize() const
{
    // The web survival camera zooms out with growth independently of the classic camera.
    return tiles.empty() ? player.status.cameraSize : 11.5f + 1.1f * std::max(0, player.status.level - 1);
}

bool WorldView::RendererHidden(const std::string& id) const
{
    return local ? local->RendererHidden(id) : hidden.count(id) != 0;
}

glm::mat4 WorldView::BodyTransform(const std::string& id) const
{
    if (local) {
        return local->BodyTransform(id);
    }
    const auto found = bodies.find(id);
    return found == bodies.end() ? glm::mat4(1) : found->second;
}

glm::mat4 WorldView::RotorTransform(const std::string& id) const
{
    if (local) {
        return local->RotorTransform(id);
    }
    const auto found = rotors.find(id);
    return found == rotors.end() ? glm::mat4(1) : found->second;
}

std::optional<float> WorldView::PuddingTime(const std::string& id) const
{
    if (local) {
        return local->PuddingTime(id);
    }
    const auto found = pudding.find(id);
    return found == pudding.end() ? std::nullopt : std::optional<float>(found->second);
}

TileVisual::TileVisual(const ContentSource& content, const Json& scene)
{
    const auto& world = scene.at("world");
    while (index < world.size() && world.at(index).at("draw").at("name").get<std::string>().find("cookie_high") != 0) {
        ++index;
    }
    if (index == world.size()) {
        throw std::runtime_error("Missing survival platform mesh");
    }
    const auto& draw = world.at(index).at("draw");
    const auto mesh = content.LoadGeometry(std::filesystem::u8path(draw.at("meshFile").get<std::string>()), draw.at("id"));
    // The cookie lies flat in mesh space. The classic map turns this instance on its side.
    glm::vec3 low(1e9f), high(-1e9f);
    for (const auto& v : mesh.vertices) {
        low = glm::min(low, v.position);
        high = glm::max(high, v.position);
    }
    const auto center = glm::vec3((low.x + high.x) / 2, high.y, (low.z + high.z) / 2);
    model = glm::scale(glm::mat4(1), glm::vec3(10, 1.6f, 10) / glm::max(high - low, glm::vec3(0.001f))) *
        glm::translate(glm::mat4(1), -center);
}

std::optional<TileVisual::Instance> TileVisual::Sample(const JellyCore::TileState& tile, JellyCore::Counter elapsedMs) const
{
    if (tile.phase == "gone") {
        return std::nullopt;
    }
    auto position = tile.position;
    std::optional<glm::vec3> tint;
    if (tile.phase == "blinking") {
        // Use match time so playback and both clients show the same warning before a tile drops.
        const float time = elapsedMs * 0.001f;
        const float pulse = 0.5f + 0.5f * std::sin(time * 24.0f + tile.id * 0.6f);
        tint = glm::mix(glm::vec3(1), glm::vec3(1, 0.14f, 0.16f), 0.25f + 0.65f * pulse);
        position.x += 0.14f * std::sin(time * 48.0f + tile.id);
        position.z += 0.14f * std::cos(time * 44.0f + tile.id);
    }
    return Instance{glm::translate(glm::mat4(1), position) * model, tint};
}

SnapshotPlayback::SnapshotPlayback(const Json& recording, const Json& scene)
    : scene(scene), localId(recording.at("localPlayerId").get<std::string>()),
      fixedSeconds(recording.at("fixedSeconds").get<double>())
{
    const auto& snapshots = recording.at("snapshots");
    if (recording.at("version") != 1 || !snapshots.is_array() || snapshots.empty() ||
        !std::isfinite(fixedSeconds) || fixedSeconds <= 0) {
        throw std::invalid_argument("Invalid snapshot recording");
    }
    JellyCore::ReceiveHistory history(recording.at("matchId").get<std::string>());
    for (const auto& data : snapshots) {
        auto frame = JellyCore::ReadSnapshot(data);
        if (!history.Accept(frame)) {
            throw std::invalid_argument("Wrong match or non-increasing snapshot tick");
        }
        frames.push_back(std::move(frame));
    }
    Restart();
}

void SnapshotPlayback::Restart()
{
    index = 0;
    elapsed = 0;
    view.ReadSnapshot(frames.front(), localId, scene);
}

void SnapshotPlayback::Advance(double seconds)
{
    elapsed += std::max(0.0, seconds);
    auto next = index;
    while (next + 1 < frames.size() &&
        (frames[next + 1].tick - frames.front().tick) * fixedSeconds <= elapsed) {
        ++next;
    }
    if (next != index) {
        view.ReadSnapshot(frames[next], localId, scene);
        index = next;
    }
}
}
