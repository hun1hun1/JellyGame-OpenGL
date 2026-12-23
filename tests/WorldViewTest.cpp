#include "WorldView.h"
#include "HostSession.h"
#include "GuestSession.h"
#include "UnitySpace.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace StageFive;
using StageAsset::Json;

void Require(bool condition, const char* reason)
{
    if (!condition) {
        throw std::runtime_error(reason);
    }
}

void Verify(const Json& scene, Json recording)
{
    SnapshotPlayback playback(recording, scene);
    const auto& view = playback.View();
    const auto first = JellyCore::ReadSnapshot(recording.at("snapshots").front());
    Require(view.tick == 0 && view.player.id == "me" && view.others.size() == 1 &&
        view.others.front().id == "other", "Player selection depends on input order");
    const auto initialCamera = view.camera;
    const auto& authored = scene.at("jellies");
    const auto index = [&](const std::string& id) {
        const auto found = std::find_if(authored.begin(), authored.end(),
            [&](const auto& entry) { return entry.at("id") == id; });
        return static_cast<std::size_t>(found - authored.begin());
    };
    const auto removed = index(first.jellies.at(0).id);
    const auto kept = index(first.jellies.at(1).id);
    Require(!view.Jellies().at(removed).IsConsumed() && !view.Jellies().at(kept).IsConsumed(), "Missing jelly");
    playback.Advance(0.5);
    Require(view.tick == 0, "Advanced too soon");
    playback.Advance(0.5);
    Require(view.tick == 50 && view.player.id == "me" && view.camera != initialCamera &&
        view.player.status.renderedColor == glm::ivec3(255, 84, 61) &&
        view.others.at(0).status.renderedColor == glm::ivec3(60, 135, 245), "Lost camera or player tint");
    Require(view.Jellies().at(removed).IsConsumed() && !view.Jellies().at(kept).IsConsumed(), "Shifted jelly ID");
    playback.Advance(10);
    Require(view.tick == 100 && view.others.empty(), "Stale remote player");
    playback.Restart();
    Require(view.tick == 0 && view.camera == initialCamera && !view.Jellies().at(removed).IsConsumed(),
        "Restart did not restore view");

    auto frame = first;
    frame.mode = "color_paint";
    frame.elapsedMs = 2000;
    frame.tick = 100;
    frame.result = JellyCore::MatchResult{frame.matchId, "timeout", frame.tick,
        {{"me", 100, 1}, {"other", 0, 2}}, "me"};
    frame.jellies.front().ownerId = "me";
    frame.jellies.front().tint = glm::ivec3(255, 0, 0);
    for (auto& player : frame.players) {
        player.paintCount = player.id == "me" ? 1 : 0;
        player.status.score = player.paintCount * 100;
    }
    glm::mat4 transform(1);
    transform[3][0] = 2;
    frame.rotors["candy"] = transform;
    frame.bodies["scale"] = transform;
    frame.hidden.insert("draw");
    frame.pudding["spring"] = 0.5f;
    WorldView detached;
    detached.ReadSnapshot(JellyCore::ReadSnapshot(JellyCore::Encode(frame)), "me", scene);
    Require(detached.result && detached.result->winnerId == "me" && detached.elapsedMs == 2000 &&
        detached.player.paintCount == 1 && detached.player.status.score == 100 &&
        detached.tints.at(frame.jellies.front().id) == glm::vec3(1, 0, 0), "Lost paint or result");
    Require(detached.RotorTransform("candy") == transform && detached.BodyTransform("scale") == transform &&
        detached.RendererHidden("draw") && detached.PuddingTime("spring") == 0.5f, "Dynamic state lost");
    frame.jellies.front().ownerId = "other";
    frame.jellies.front().tint = glm::ivec3(0, 0, 255);
    detached.ReadSnapshot(JellyCore::ReadSnapshot(JellyCore::Encode(frame)), "me", scene);
    Require(detached.tints.size() == 1 && detached.tints.at(frame.jellies.front().id) == glm::vec3(0, 0, 1),
        "Repaint did not replace the old owner's tint");
    detached.ReadSnapshot(first, "me", scene);
    Require(!detached.result && detached.tints.empty() && !detached.elapsedMs, "Stale mode data");
    Require(detached.RotorTransform("candy") == glm::mat4(1) && !detached.RendererHidden("draw") &&
        !detached.PuddingTime("spring"), "Stale dynamic state");

    recording.at("snapshots").at(1)["tick"] = 0;
    try {
        SnapshotPlayback invalid(recording, scene);
    } catch (const std::invalid_argument&) {
        return;
    }
    throw std::runtime_error("Duplicate tick accepted");
}


void VerifyPickupPlacement(const StageAsset::ContentSource& content, const Json& scene, const WorldView& survival)
{
    WorldView paint;
    paint.mode = "color_paint";
    const auto& templates = scene.at("map").at("templates");
    for (std::size_t index = 0; index < 6; ++index) {
        const auto& source = templates.at(index);
        const auto& draw = source.at("draw");
        const auto mesh = content.LoadGeometry(std::filesystem::u8path(draw.at("meshFile").get<std::string>()), draw.at("id"));
        const auto start = UnitySpace::ConvertVector(StageAsset::Vec3(source.at("position")));
        const auto original = StageAsset::ModelMatrix(draw.at("localToWorld"));
        Require(!mesh.vertices.empty(), "Missing pickup geometry");
        auto low = mesh.vertices.front().position, high = low;
        for (const auto& vertex : mesh.vertices) {
            low = glm::min(low, vertex.position);
            high = glm::max(high, vertex.position);
        }

        const auto pose = UnitySpace::MakeTransform({3, 0.1f, -2}, glm::angleAxis(0.7f, glm::vec3(0, 1, 0)), glm::vec3(1));
        const auto model = survival.JellyModel(pose, start, original, low, high);
        float feet = (model * glm::vec4(mesh.vertices.front().position, 1)).y;
        for (const auto& vertex : mesh.vertices) {
            feet = std::min(feet, (model * glm::vec4(vertex.position, 1)).y);
        }
        // The transformed bounds can extend slightly beyond the actual toes.
        Require(feet >= 0.099f && feet < 0.13f, "Pickup clipped into the biscuit or floated above it");
        auto falling = pose;
        falling[3].y -= 4;
        const auto dropped = survival.JellyModel(falling, start, original, low, high);
        Require(std::abs(model[3].y - dropped[3].y - 4) < 0.001f, "Pickup did not follow the falling snapshot");
        Require(paint.JellyModel(pose, start, original, low, high) ==
            pose * glm::translate(glm::mat4(1), -start) * original, "Survival offset leaked into paint");
    }
}

void VerifySurvival(const StageAsset::ContentSource& content, const Json& recording)
{
    const auto scene = content.ReadJson("play.json");
    const TileVisual tiles(content, scene);
    JellyCore::TileState tile{12, {0, 0, 0}, "normal", 0};
    const auto normal = tiles.Sample(tile, 0);
    Require(normal && !normal->tint && normal->model[1][1] > 0 && normal->model[2][2] > 0 &&
        std::abs(normal->model[1][2]) < 0.001f, "Cookie should lie flat in the arena");
    tile.phase = "blinking";
    const auto warning = tiles.Sample(tile, 299);
    const auto next = tiles.Sample(tile, 319);
    Require(warning && next && warning->tint && warning->tint->r > warning->tint->g &&
        warning->model != next->model && tile.position == glm::vec3(0), "Tile warning missing or moved collision");
    tile.phase = "gone";
    Require(!tiles.Sample(tile, 320), "Fallen tile still visible");

    auto snapshot = JellyCore::ReadSnapshot(recording.at("snapshots").front());
    snapshot.mode = "survival";
    snapshot.tiles.push_back(tile);
    auto& player = snapshot.players.front();
    player.status.level = 1;
    WorldView view;
    view.ReadSnapshot(snapshot, player.id, scene);
    VerifyPickupPlacement(content, scene, view);
    const auto camera = view.camera;
    Require(view.CameraSize() == 11.5f, "Incorrect survival zoom");
    player.position.y -= 15;
    player.status.level = 2;
    view.ReadSnapshot(snapshot, player.id, scene);
    Require(glm::length(view.camera - camera) < 0.001f && std::abs(view.CameraSize() - 12.6f) < 0.001f,
        "Survival camera followed a falling player or missed growth");
}

void VerifySessionView(
    const StageAsset::ContentSource& content,
    const StageAsset::ContentSource& fixtures)
{
    const auto scene = content.ReadJson("play.json");

    const auto config = JellyCore::ReadConfig(
        fixtures.ReadJson("protocol.json").at("config"));

    JellyCore::HostSession host;
    host.Initialize(content, config);

    Require(
        host.AddLocalPlayer("host", "Host") &&
        host.AddPlayer("guest", "Guest") &&
        host.StartMatch(),
        "Session setup failed");

    JellyCore::GuestSession guest(
        config.matchId, "guest");

    const auto snapshot = host.GetSnapshot();

    Require(
        guest.ReceiveSnapshot(snapshot),
        "Guest snapshot rejected");

    WorldView hostView;
    WorldView guestView;

    hostView.ReadSnapshot(
        snapshot, "host", scene);

    guestView.ReadSnapshot(
        *guest.GetSnapshot(),
        guest.GetLocalPlayerId(),
        scene);

    Require(
        hostView.player.id == "host",
        "Wrong host local player");

    Require(
        guestView.player.id == "guest",
        "Wrong guest local player");

    Require(
        hostView.others.size() == 1 &&
        hostView.others.front().id == "guest",
        "Wrong host remote player");

    Require(
        guestView.others.size() == 1 &&
        guestView.others.front().id == "host",
        "Wrong guest remote player");

    Require(
        hostView.tick == guestView.tick,
        "View tick mismatch");

    const auto frame = host.Step();

    Require(
        guest.ReceiveSnapshot(frame.snapshot),
        "Updated guest snapshot rejected");

    hostView.ReadSnapshot(
        frame.snapshot, "host", scene);

    guestView.ReadSnapshot(
        *guest.GetSnapshot(),
        guest.GetLocalPlayerId(),
        scene);

    Require(
        hostView.tick == frame.snapshot.tick &&
        guestView.tick == frame.snapshot.tick,
        "View did not advance");

    const auto result = host.EndMatch();
    const auto ended = host.GetSnapshot();

    Require(
        guest.ReceiveSnapshot(ended),
        "Terminal guest snapshot rejected");

    hostView.ReadSnapshot(
        ended, "host", scene);

    guestView.ReadSnapshot(
        *guest.GetSnapshot(),
        guest.GetLocalPlayerId(),
        scene);

    Require(
        hostView.result.has_value() &&
        guestView.result.has_value(),
        "View result missing");

    Require(
        JellyCore::Encode(*hostView.result) ==
        JellyCore::Encode(result) &&
        JellyCore::Encode(*guestView.result) ==
        JellyCore::Encode(result),
        "View result mismatch");
}
}

int main(int argc, char** argv)
{
    try {
        Require(argc == 3, "Expected map and fixture directories");
        const StageAsset::ContentSource content(std::filesystem::u8path(argv[1]));
        const StageAsset::ContentSource fixtures(std::filesystem::u8path(argv[2]));
        Verify(content.ReadJson("play.json"), fixtures.ReadJson("playback.json"));
        VerifySurvival(content, fixtures.ReadJson("playback.json"));
        VerifySessionView(content, fixtures);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
