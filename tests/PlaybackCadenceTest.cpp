#include "GameClientSession.h"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace {
using namespace StageFive;
using namespace StageTwo;

void Require(bool condition, const char* message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

struct Sample {
    Status status;
    glm::vec3 position;
    std::size_t fixedSteps;
};

std::vector<Sample> Replay(Game& game, std::uint32_t seed, bool fallback)
{
    GameClientSession session(game, seed);
    std::vector<Sample> samples;
    constexpr double frameSeconds = 1.0 / 60;
    for (int pair = 0; pair < 240; ++pair) {
        Input input;
        input.axes = pair < 75 ? glm::vec2(1, 0) : glm::vec2(0, -1);
        input.jump = pair == 30;
        input.commands.setTarget = pair == 60;
        const Screen screen = pair >= 100 && pair < 130 ? Screen::Help : Screen::Game;
        const bool acceptsInput = screen == Screen::Game;
        if (fallback) {
            session.Advance(screen, acceptsInput, true, frameSeconds * 2, input, true);
        } else {
            session.Advance(screen, acceptsInput, true, frameSeconds, input);
            input.jump = false;
            input.commands = {};
            session.Advance(screen, acceptsInput, true, frameSeconds, input);
        }
        samples.push_back({game.GetSession().GetState(), game.GetPlayer().GetPosition(), game.GetFixedSteps()});
    }
    return samples;
}
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    if (argc != 2) {
        std::cerr << "Pass the content directory containing play.json.\n";
        return 2;
    }
    try {
        const StageAsset::ContentSource content{std::filesystem::path(argv[1])};
        const auto scene = content.ReadJson("play.json");
        constexpr std::uint32_t seed = 47;
        using Event = std::pair<std::string, std::size_t>;
        std::vector<Event> events;
        Game game(content, scene, seed, [&](std::string_view event, std::size_t value) {
            events.emplace_back(std::string(event), value);
        });
        game.Restart(seed);
        events.clear();
        const auto reference = Replay(game, seed, false);
        const auto referenceEvents = std::exchange(events, {});
        game.Restart(seed);
        events.clear();
        const auto fallback = Replay(game, seed, true);
        Require(referenceEvents == events, "The fallback and a retry must preserve the game event sequence.");
        for (std::size_t index = 0; index < reference.size(); ++index) {
            const auto& left = reference[index];
            const auto& right = fallback[index];
            Require(left.fixedSteps == right.fixedSteps && glm::distance(left.position, right.position) < 1e-5f,
                "The fallback changed fixed steps or player motion.");
            Require(left.status.score == right.status.score && left.status.level == right.status.level &&
                left.status.outcome == right.status.outcome && left.status.stars == right.status.stars &&
                std::abs(left.status.remaining - right.status.remaining) < 1e-7,
                "The fallback changed time, scoring, growth, or the outcome.");
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
