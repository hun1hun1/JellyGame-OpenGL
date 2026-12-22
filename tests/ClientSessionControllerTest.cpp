#include "ClientSessionController.h"

#include <chrono>
#include <iostream>
#include <stdexcept>

namespace {
using namespace StageFive;
using namespace JellyCore;
using namespace std::chrono_literals;
using StageAsset::ContentSource;

void Require(bool condition, const char* reason)
{
    if (!condition) {
        throw std::runtime_error(reason);
    }
}

void PlayOffline(ClientSessionController& sessions, const ContentSource& content)
{
    auto& offline = sessions.StartOffline(content, 47);
    Require(sessions.GetRole() == SessionRole::Offline && !sessions.Snapshot() &&
        !sessions.BuildInput() && sessions.ConsumeEvents().empty(), "Multiplayer state leaked into offline play");
    const auto initial = offline.game.GetSession().GetState().remaining;
    offline.client.Advance(Screen::Game, true, true, 0.04, {}, true);
    sessions.RefreshOfflineView();
    const auto& world = sessions.GetWorldView();
    Require(world.tick == 2 && world.player.status.remaining < initial && world.others.empty() &&
        !world.result && world.player.id.empty(), "Offline game did not advance independently");
    const auto remaining = world.player.status.remaining;
    offline.client.Advance(Screen::Help, false, true, 0.04, {});
    sessions.RefreshOfflineView();
    Require(world.tick == 4 && world.player.status.remaining == remaining, "Help should only suspend the timer");
    offline.client.Restart();
    sessions.RefreshOfflineView();
    Require(world.tick == 0 && world.player.status.remaining == initial && offline.client.Seed() == 48,
        "Offline restart left stale display data");
}

void PlayMatch(ClientSessionController& host, ClientSessionController& guest, const ContentSource& content,
    MatchConfig config, bool manualEnd)
{
    using Clock = std::chrono::steady_clock;
    const Clock::time_point start{};
    config.limitSeconds = 0.12;
    host.StartHost(content, config, "a", "Host");
    guest.StartGuest(config.matchId, "b");
    Require(host.GetRole() == SessionRole::Host && guest.GetRole() == SessionRole::Guest &&
        !host.GetOffline() && !guest.GetOffline() && !host.Snapshot() && !guest.Snapshot(),
        "Wrong session ownership before match");
    Require(!guest.BuildInput() && !guest.StartMatch() && !guest.AddPlayer("c", "Late") &&
        !host.BuildInput() && !host.EndMatch(), "Role or lifecycle guard missing");
    Require(host.AddPlayer("b", "Guest") && host.StartMatch() && !host.StartMatch(), "Cannot start one match");

    const auto first = *host.Snapshot();
    auto invalid = first;
    invalid.players.pop_back();
    Require(!guest.ReceiveSnapshot(invalid) && !guest.Snapshot(), "Missing local player accepted");
    invalid = first;
    invalid.jellies.front().id = "missing-map-jelly";
    Require(!guest.ReceiveSnapshot(invalid) && guest.ReceiveSnapshot(first), "Bad scene reference used up the tick");
    const auto& local = host.GetWorldView();
    const auto& remote = guest.GetWorldView();
    Require(local.player.id == "a" && remote.player.id == "b" &&
        local.others.at(0).id == "b" && remote.others.at(0).id == "a", "Wrong camera player");
    guest.Advance(start + 10s);
    Require(remote.tick == 0, "Guest ran a local simulation");

    host.SampleInput({0, 1}, true);
    host.Advance(start);
    guest.SampleFrame({0, -1}, true);
    const auto input = guest.BuildInput();
    Require(input && input->sequence == 1 && input->jumpId == 1 && input->jumpPressed,
        "Old input leaked into new match");
    Require(!host.ReceiveInput("a", *input) && !guest.ReceiveInput("a", *input) &&
        host.ReceiveInput("b", *input), "Input reached the wrong actor");
    host.Advance(start + 20ms);
    Require(local.tick == 1 && local.player.lastJumpId == 1 && guest.ReceiveSnapshot(*host.Snapshot()) &&
        remote.player.lastSequence == 1 && remote.player.lastJumpId == 1, "First input not acknowledged");
    const auto events = host.ConsumeEvents();
    Require(!events.empty() && host.ConsumeEvents().empty(), "Event delivery did not drain exactly once");
    for (const auto& event : events) {
        Require(guest.ReceiveEvent(event), "Direct event rejected");
    }
    Require(guest.ConsumeEvents().size() == events.size(), "Event count mismatch");

    // Change only the delivery adapter. The transport has no ownership of either session.
    Require(!host.ReceiveInput("b", ReadInput(Encode(*input))) &&
        !guest.ReceiveEvent(ReadEvent(Encode(events.front()))) &&
        !guest.ReceiveSnapshot(ReadSnapshot(Encode(first))), "Duplicate history lost on route change");
    guest.SampleFrame({1, 0}, true);
    const auto next = guest.BuildInput();
    Require(next && next->sequence == 2 && next->jumpId == 2 && next->jumpPressed &&
        host.ReceiveInput("b", ReadInput(Encode(*next))), "Input counters reset on route change");
    host.Advance(start + 40ms);
    Require(guest.ReceiveSnapshot(ReadSnapshot(Encode(*host.Snapshot()))) && remote.tick == 2 &&
        remote.player.lastJumpId == 2 && remote.player.lastSequence == 2 && local.player.lastJumpId == 1,
        "Player state or input history changed with transport");
    if (manualEnd) {
        Require(host.EndMatch() && !host.EndMatch() && local.tick == 2, "Same-tick end failed");
    } else {
        host.Advance(start + 200ms);
    }
    Require(local.result && local.result->reason == (manualEnd ? "aborted" : "timeout") &&
        guest.ReceiveSnapshot(ReadSnapshot(Encode(*host.Snapshot()))) && remote.result &&
        Encode(*remote.result) == Encode(*local.result), "Final standing mismatch");
    Require(!guest.BuildInput() && !host.ReceiveInput("b", *next) && !guest.ReceiveSnapshot(first),
        "Closed match accepted gameplay");
}
}

int main(int argc, char** argv)
{
    try {
        Require(argc == 3, "Expected content and fixture directories");
        const ContentSource content(std::filesystem::u8path(argv[1]));
        const ContentSource fixtures(std::filesystem::u8path(argv[2]));
        const auto scene = content.ReadJson("play.json");
        auto config = ReadConfig(fixtures.ReadJson("protocol.json").at("config"));
        ClientSessionController first(scene), second(scene);
        PlayOffline(first, content);
        PlayMatch(first, second, content, config, true);
        const auto oldResult = *first.Snapshot();
        config.matchId = "second";
        PlayMatch(second, first, content, config, false);
        Require(!first.ReceiveSnapshot(oldResult), "Old result accepted in new match");
        second.StopSession();
        Require(!second.Snapshot() && !second.GetWorldView().result && second.ConsumeEvents().empty(),
            "Stopped session retained its world");
        PlayOffline(first, content);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
