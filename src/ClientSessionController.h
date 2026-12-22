#pragma once

#include "GameClientSession.h"
#include "HostSession.h"
#include "GuestSession.h"
#include "WorldView.h"

#include <memory>

namespace StageFive {

enum class SessionRole {
    Offline,
    Host,
    Guest
};

class ClientSessionController {
public:
    SessionRole GetRole() const;

    void StartOffline();

    void StartHost(
        const StageAsset::ContentSource& content,
        const JellyCore::MatchConfig& config,
        const std::string& playerId,
        const std::string& playerName);

    void StartGuest(
        const std::string& matchId,
        const std::string& playerId);

    void StopSession();

    void SampleInput(
        glm::vec2 axes,
        bool jumpHeld);

    bool ReceiveInput(
        const std::string& playerId,
        const JellyCore::PlayerInput& input);

    bool ReceiveSnapshot(
        const JellyCore::WorldSnapshot& snapshot);

    bool ReceiveEvent(
        const JellyCore::GameEvent& event);

    const WorldView& GetWorldView() const;

private:
    SessionRole role = SessionRole::Offline;

    std::unique_ptr<JellyCore::HostSession> hostSession;
    std::unique_ptr<JellyCore::GuestSession> guestSession;

    WorldView worldView;

    std::string localPlayerId;
};

}