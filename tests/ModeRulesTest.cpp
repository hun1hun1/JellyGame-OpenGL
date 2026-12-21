#include "GameCore.h"
#include "ModeRules.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace JellyCore;
using StageAsset::ContentSource;

void Require(bool ok, const char* reason)
{
    if (!ok) {
        throw std::runtime_error(reason);
    }
}

PlayerState MakePlayer(const std::string& id)
{
    PlayerState p;
    p.id = p.name = id;
    return p;
}

const auto ignore = [](const std::string&, std::string_view, Counter) {};

void Battle(MatchConfig config, const Json& test)
{
    config.mode = "eat_battle";
    auto a = MakePlayer("a"), b = MakePlayer("b");
    const float threshold = test.at("scale").get<float>() * test.at("ratio").get<float>();
    a.status.modelScale = std::nextafter(threshold, 0.0f);
    Require(!CanEat(a, b, 0), "Below 1.12 ratio");
    a.status.modelScale = threshold;
    b.position = {2.4f, 3.5f, 0};
    Require(CanEat(a, b, 0), "Inclusive contact boundary");
    b.position.x += 0.01f;
    Require(!CanEat(a, b, 0), "Outside radius");
    b.position = {0, 3.51f, 0};
    Require(!CanEat(a, b, 0), "Outside height");
    Require(BattleSpeed(1, 2) == 1 && std::abs(BattleSpeed(1, 10) - test.at("speedAt10").get<float>()) < 1e-6f,
        "Inverse speed");
    b.position = {};
    auto c = a;
    c.id = "c";
    ModeRules mode(config, ignore);
    mode.Start({{"a", a}, {"b", b}, {"c", c}});
    mode.Prepare(1);
    mode.Resolve({});
    const auto& victim = mode.Player("b");
    Require(mode.Player("a").status.score == test.at("kill") && !mode.Player("c").kills &&
        !victim.alive && !mode.Active("b") && victim.deaths == 1 &&
        victim.respawnAtMs == 20 + test.at("respawnMs").get<Counter>() &&
        victim.shieldUntilMs == victim.respawnAtMs + test.at("shieldMs").get<Counter>(), "Contested kill");
    mode.Prepare(150);
    mode.Resolve({});
    Require(!victim.alive && mode.Player("a").kills == 1, "Early revival");
    mode.Prepare(151);
    mode.Resolve({});
    Require(victim.alive && mode.Active("b") && !CanEat(a, victim, 6519), "Revival shield");
    mode.Prepare(326);
    mode.Resolve({});
    Require(!victim.alive && victim.deaths == 2 && mode.Player("a").kills == 2, "Shield expiry");
    mode.Prepare(7500);
    mode.Resolve({});
    Require(mode.Result(7500).winnerId == "a", "Kill ranking");
}

void Paint(MatchConfig config, const Json& test)
{
    config.mode = "color_paint";
    config.limitSeconds = 0.1;
    auto a = MakePlayer("a"), b = MakePlayer("b");
    a.name = "zulu";
    b.name = "Alpha";
    b.position = {10, 0, 0};
    StageTwo::Jelly jelly;
    jelly.id = "paint-1";
    jelly.position = {test.at("radius").get<float>(), test.at("height").get<float>(), 0};
    int changes = 0;
    ModeRules mode(config, [&](const auto&, auto kind, auto) {
        if (kind == "JellyPainted") {
            ++changes;
        }
    });
    mode.Start({{"a", a}, {"b", b}});
    for (int tick = 1; tick <= 2; ++tick) {
        mode.Prepare(tick);
        mode.Resolve({jelly});
    }
    Require(changes == 1 && mode.Player("a").status.score == test.at("points"), "Repeated paint");
    b.position = jelly.position;
    mode.Sync("b", b);
    mode.Prepare(3);
    mode.Resolve({jelly});
    WorldSnapshot view;
    view.jellies.emplace_back().id = jelly.id;
    mode.WriteSnapshot(view);
    Require(changes == 2 && mode.Player("a").status.score == 0 && mode.Player("b").paintCount == 1 &&
        mode.Player("b").status.level == 1 && mode.Player("b").status.modelScale == 2 &&
        view.jellies[0].ownerId == "b" && view.jellies[0].tint == mode.Player("b").status.renderedColor,
        "Paint transfer");
    mode.Leave("b");
    view.jellies.front() = {};
    view.jellies.front().id = jelly.id;
    mode.WriteSnapshot(view);
    Require(view.jellies.front().ownerId.empty(), "Leftover paint owner");
    ModeRules tie(config, ignore);
    tie.Start({{"a", a}, {"b", b}});
    tie.Prepare(5);
    tie.Resolve({});
    Require(tie.Result(5).winnerId == "b", "Name tie break");
}

void Survival(MatchConfig config, const Json& test, const ContentSource& content)
{
    config.mode = "survival";
    for (int cycle = 0; cycle < 10; ++cycle) {
        const auto p = Pattern(cycle);
        Require(Json::array({p.safeMs, p.blinkMs, p.dropCount}) == test.at("tiers").at(cycle / 2), "Wave tier");
    }
    auto a = MakePlayer("a"), b = MakePlayer("b");
    ModeRules mode(config, ignore);
    mode.Start({{"a", a}, {"b", b}});
    Require(mode.Tiles().size() == 25 && mode.Pickups().size() == 16, "Survival layout");
    b.position = {0, 15, 0};
    mode.Sync("b", b);
    for (int i = 1; i <= test.at("pickupCount").get<int>(); ++i) {
        a.position = mode.Pickups().front().position;
        mode.Sync("a", a);
        mode.Prepare(i);
        mode.Resolve({});
    }
    Require(mode.Player("a").status.level == test.at("level") && mode.Player("a").status.score == test.at("points"),
        "Two pickups per level");
    a.position.y = test.at("fallY").get<float>();
    mode.Sync("a", a);
    mode.Prepare(125);
    mode.Resolve({});
    Require(mode.Player("a").status.level == 1 && mode.Player("a").alive &&
        mode.Player("a").position.y > 0 && mode.Relocations().count("a"), "Safe return");
    mode.Prepare(250);
    const auto& tiles = mode.Tiles();
    Require(std::count_if(tiles.begin(), tiles.end(), [](const auto& t) { return t.phase == "blinking"; }) == 6,
        "Wave count");
    const auto tile = *std::find_if(tiles.begin(), tiles.end(), [](const auto& t) { return t.phase == "blinking"; });
    auto scene = content.ReadJson("play.json");
    scene["wholeMap"] = false;
    scene["colliders"] = scene["jellies"] = Json::array();
    StageTwo::PhysicsWorld physics(content, scene);
    physics.AddPlayer("a");
    physics.SetTile(tile.id, tile.position, true);
    physics.PlacePlayer("a", tile.position + glm::vec3(0, 2, 0));
    for (int i = 0; i < 12; ++i) {
        physics.MovePlayer("a", {0, -0.1f, 0}, 0.02f);
    }
    mode.Prepare(329);
    const auto position = physics.PlayerPosition("a");
    const auto jump = physics.MovePlayer("a", {0, 0.2f, 0}, 0.02f);
    Require(jump.position.y > position.y && tiles[tile.id].phase == "blinking", "Jump before disappearance");
    mode.Prepare(330);
    physics.SetTile(tile.id, tile.position, tiles[tile.id].phase != "gone");
    const auto fall = physics.MovePlayer("a", {0, -4, 0}, 0.02f);
    Require(!physics.TileEnabled(tile.id) && !fall.grounded && fall.position.y < 0, "Removed tile still collides");
    mode.Prepare(480);
    physics.SetTile(tile.id, tile.position, tiles[tile.id].phase != "gone");
    Require(physics.TileEnabled(tile.id) && tiles[tile.id].phase == "normal", "Tile restore");
    mode.Prepare(730);
    mode.Prepare(810);
    mode.Prepare(960);
    mode.Prepare(1150);
    Require(std::count_if(tiles.begin(), tiles.end(), [](const auto& t) { return t.phase == "blinking"; }) == 8,
        "Cycle two timing");
    mode.Sync("a", a);
    mode.Resolve({});
    Require(!mode.Active("a") && mode.Result(1150).reason == "last_survivor" && mode.Result(1150).winnerId == "b",
        "Level one elimination");
}

void Transition(const ContentSource& content, MatchConfig config, const std::filesystem::path& output)
{
    GameCore core;
    int game = 0;
    for (const auto* name : {"eat_battle", "survival", "color_paint", "classic"}) {
        config.mode = name;
        for (int pass = 0; pass < 2; ++pass) {
            config.matchId = "game-" + std::to_string(++game);
            config.limitSeconds = config.mode == "survival" ? 7 : 1;
            core.Initialize(content, config);
            Require(core.AddPlayer("a", "Zulu") && core.AddPlayer("b", "Alpha") && core.StartMatch(), "Mode start");
            const auto first = ReadSnapshot(Encode(core.GetSnapshot()));
            const auto& player = first.players.front();
            Require(player.alive && !player.status.score && !player.clearRank && !player.shieldUntilMs &&
                !player.paintCount && !player.kills && !first.tick && first.tiles.empty() == (config.mode != "survival"),
                "Mode state leaked");
            auto record = Json::array();
            while (core.FixedUpdate()) {
                if (!output.empty() && !pass) {
                    const auto view = core.GetSnapshot();
                    if (view.tick % 10 == 0 || core.IsEnded()) {
                        record.push_back(Encode(view));
                    }
                }
            }
            const auto last = ReadSnapshot(Encode(core.GetSnapshot()));
            const auto outcome = ReadResult(Encode(core.EndMatch()));
            Require(outcome.reason != "aborted" && outcome.standings.size() == 2, "Missing final standings");
            if (config.mode == "color_paint") {
                Require(last.jellies.size() == first.jellies.size() &&
                    std::any_of(last.jellies.begin(), last.jellies.end(), [&](const auto& jelly) {
                        const auto i = static_cast<std::size_t>(&jelly - last.jellies.data());
                        return jelly.walking && jelly.position != first.jellies[i].position;
                    }), "Paint mode must retain moving agents");
            }
            if (!output.empty() && !pass) {
                std::ofstream file(output / (config.mode + ".json"));
                file << Json{{"version", 1}, {"matchId", config.matchId}, {"localPlayerId", "a"},
                    {"fixedSeconds", config.fixedSeconds}, {"snapshots", std::move(record)}};
                file.close();
                Require(file.good(), "Could not save replay");
            }
            std::cout << config.mode << " " << Encode(outcome).dump() << '\n';
        }
    }
}
}

int main(int argc, char** argv)
{
    try {
        Require(argc == 3 || argc == 4, "Expected content, fixtures and optional recording directory");
        const ContentSource content(std::filesystem::u8path(argv[1]));
        const ContentSource fixtures(std::filesystem::u8path(argv[2]));
        const auto cases = fixtures.ReadJson("mode-cases.json");
        const auto config = ReadConfig(fixtures.ReadJson("protocol.json").at("config"));
        Battle(config, cases.at("eat_battle"));
        Survival(config, cases.at("survival"), content);
        Paint(config, cases.at("color_paint"));
        Transition(content, config, argc == 4 ? std::filesystem::u8path(argv[3]) : std::filesystem::path{});
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
