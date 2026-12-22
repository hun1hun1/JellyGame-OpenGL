#include "ClientSessionController.h"

#include <stdexcept>
#include <utility>

namespace StageFive {
using namespace JellyCore;

OfflineSession::OfflineSession(const StageAsset::ContentSource& content, const StageAsset::Json& scene,
    std::uint32_t seed, StageTwo::EventSink report)
    : game(content, scene, seed, std::move(report)), client(game, seed)
{
}

SessionRole ClientSessionController::GetRole() const
{
    if (hostSession) {
        return SessionRole::Host;
    }
    return guestSession ? SessionRole::Guest : SessionRole::Offline;
}

void ClientSessionController::StopSession()
{
    worldView = {};
    offline.reset();
    events.clear();
    hostSnapshot.reset();
    guestSession.reset();
    hostSession.reset();
    localPlayerId.clear();
}

OfflineSession& ClientSessionController::StartOffline(const StageAsset::ContentSource& content,
    std::uint32_t seed, StageTwo::EventSink report)
{
    StopSession();
    offline = std::make_unique<OfflineSession>(content, scene, seed, std::move(report));
    RefreshOfflineView();
    return *offline;
}

void ClientSessionController::RefreshOfflineView()
{
    if (offline) {
        worldView.ReadLocal(offline->game, offline->client.CameraPosition());
    }
}

void ClientSessionController::StartHost(const StageAsset::ContentSource& content, const MatchConfig& config,
    const std::string& playerId, const std::string& playerName)
{
    StopSession();
    auto host = std::make_unique<HostSession>();
    host->Initialize(content, config);
    if (!host->AddLocalPlayer(playerId, playerName)) {
        throw std::invalid_argument("Invalid local host");
    }
    localPlayerId = playerId;
    hostSession = std::move(host);
}

bool ClientSessionController::AddPlayer(const std::string& playerId, const std::string& name)
{
    return hostSession && hostSession->AddPlayer(playerId, name);
}

bool ClientSessionController::RemovePlayer(const std::string& playerId)
{
    if (!hostSession || playerId == localPlayerId || !hostSession->RemovePlayer(playerId)) {
        return false;
    }
    if (hostSnapshot) {
        RefreshHostView(hostSession->GetSnapshot());
    }
    return true;
}

bool ClientSessionController::StartMatch()
{
    if (!hostSession || !hostSession->StartMatch()) {
        return false;
    }
    RefreshHostView(hostSession->GetSnapshot());
    return true;
}

bool ClientSessionController::EndMatch()
{
    if (!hostSnapshot || hostSnapshot->result) {
        return false;
    }
    hostSession->EndMatch();
    RefreshHostView(hostSession->GetSnapshot());
    return true;
}

void ClientSessionController::StartGuest(const std::string& matchId, const std::string& playerId)
{
    StopSession();
    guestSession = std::make_unique<GuestSession>(matchId, playerId);
    localPlayerId = playerId;
}

void ClientSessionController::SampleInput(glm::vec2 axes, bool jumpHeld)
{
    if (hostSession) {
        hostSession->SampleLocalInput(axes, jumpHeld);
    } else if (guestSession) {
        guestSession->SampleInput(axes, jumpHeld);
    }
}

void ClientSessionController::SampleFrame(glm::vec2 axes, bool jumpPressed)
{
    SampleInput(axes, jumpPressed);
    if (jumpPressed) {
        SampleInput(axes, false);
    }
}

std::optional<PlayerInput> ClientSessionController::BuildInput()
{
    return guestSession ? guestSession->BuildInput() : std::nullopt;
}

bool ClientSessionController::ReceiveInput(const std::string& playerId, const PlayerInput& input)
{
    return hostSession && playerId != localPlayerId && hostSession->SubmitInput(playerId, input);
}

void ClientSessionController::ExpireMovement(const std::string& playerId)
{
    if (hostSession && playerId != localPlayerId) {
        hostSession->ExpireMovement(playerId);
    }
}

void ClientSessionController::RefreshHostView(WorldSnapshot snapshot)
{
    worldView.ReadSnapshot(snapshot, localPlayerId, scene);
    hostSnapshot = std::move(snapshot);
}

void ClientSessionController::Advance(std::chrono::steady_clock::time_point now)
{
    if (!hostSnapshot || hostSnapshot->result) {
        return;
    }
    hostSession->SubmitLocalInput();
    auto frame = hostSession->Advance(now);
    events.insert(events.end(), frame.events.begin(), frame.events.end());
    RefreshHostView(std::move(frame.snapshot));
}

bool ClientSessionController::ReceiveSnapshot(const WorldSnapshot& snapshot)
{
    if (!guestSession || snapshot.matchId != guestSession->GetMatchId()) {
        return false;
    }
    // Resolve scene references before committing the tick to ReceiveHistory.
    WorldView candidate;
    try {
        candidate.ReadSnapshot(snapshot, localPlayerId, scene);
    } catch (const std::logic_error&) {
        return false;
    } catch (const StageAsset::Json::exception&) {
        return false;
    }
    if (!guestSession->ReceiveSnapshot(snapshot)) {
        return false;
    }
    worldView = std::move(candidate);
    return true;
}

bool ClientSessionController::ReceiveEvent(const GameEvent& event)
{
    return guestSession && guestSession->ReceiveEvent(event);
}

std::vector<GameEvent> ClientSessionController::ConsumeEvents()
{
    return guestSession ? guestSession->ConsumeEvents() : std::exchange(events, {});
}

const WorldSnapshot* ClientSessionController::Snapshot() const
{
    const auto& snapshot = guestSession ? guestSession->GetSnapshot() : hostSnapshot;
    return snapshot ? &*snapshot : nullptr;
}
}
