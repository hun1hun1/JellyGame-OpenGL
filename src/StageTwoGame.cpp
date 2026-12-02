#include "StageTwoGame.h"

#include "UnitySpace.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace StageTwo {
namespace {
using namespace StageAsset;

glm::vec3 WorldVector(const Json& value)
{
    return UnitySpace::ConvertVector(Vec3(value));
}

glm::ivec3 Color32(const Json& color)
{
    return {color.at("r"), color.at("g"), color.at("b")};
}

Rules ReadRules(const Json& source)
{
    Rules rules;
    rules.scales = source.at("scales").get<std::vector<float>>();
    if (rules.scales.size() != 5 || std::any_of(rules.scales.begin(), rules.scales.end(), [](float scale) { return scale <= 0; })) {
        throw std::runtime_error("play.json: expected five positive original level scales.");
    }
    for (const auto& effect : source.at("effects")) {
        rules.effects.at(effect.at("type").get<std::size_t>()) = glm::ivec3(Vec3(effect.at("rgb")));
    }
    for (const auto& entry : source.at("colorRules")) {
        const auto type = entry.at("type").get<std::size_t>();
        rules.colors.at(type) = {entry.at("minPrimary"), entry.at("primaryDifference"), entry.at("minComposite")};
        rules.goalColors.at(type) = glm::ivec3(glm::round(glm::vec3(Color(entry.at("color"))) * 255.0f));
    }
    rules.initialView = Color32(source.at("initialView"));
    rules.initialJudged = Color32(source.at("initialJudged"));
    rules.maxImpurity = source.at("maxImpurity");
    rules.maxDifference = source.at("maxDifference");
    rules.darkness = source.at("darkness");
    rules.growthCount = source.at("growthCount");
    rules.scorePerJelly = source.at("scorePerJelly");
    rules.targetScore = source.at("targetScore");
    rules.spawnScale = source.at("playerScale");
    rules.baseMoveSpeed = source.at("moveSpeed");
    rules.baseJumpForce = source.at("jump");
    rules.jumpBonus = source.at("jumpBonus");
    rules.initialCameraSize = source.at("cameraSize");
    rules.baseCameraSize = source.at("baseSize");
    rules.cameraStep = source.at("cameraStep");
    rules.scaleDepth = source.at("scaleDepth");
    rules.scaleSpeed = source.at("scaleSpeed");
    rules.limitSeconds = source.at("limitSeconds");
    rules.starSeconds = source.at("starSeconds");
    rules.growthSeconds = source.at("growthSeconds");
    rules.shrinkSeconds = source.at("shrinkSeconds");
    rules.cameraGrowSeconds = source.at("cameraGrowSeconds");
    rules.cameraShrinkSeconds = source.at("cameraShrinkSeconds");
    const auto& fail = source.at("failure");
    if (fail.at("callback") != "OnFailAnimationFinished" || fail.at("frames").empty()) {
        throw std::runtime_error("play.json: missing original failure clip or callback.");
    }
    rules.failEventSeconds = fail.at("eventSeconds");
    return rules;
}

float StepAxis(float current, float requested, float delta)
{
    if (current * requested < 0) {
        current = 0;
    }
    const float distance = requested - current;
    return current + std::clamp(distance, -3.0f * delta, 3.0f * delta);
}

void Require(bool value, const char* message)
{
    if (!value) {
        throw std::runtime_error(message);
    }
}

void AddFixtureBox(Json& scene, const char* name, const glm::vec3& position, const glm::vec3& size,
    const glm::quat& rotation)
{
    const auto vector = [](const glm::vec3& value) {
        return Json{{"x", value.x}, {"y", value.y}, {"z", value.z}};
    };
    const auto matrix = UnitySpace::MakeTransform(position, rotation, glm::vec3(1));
    auto columns = Json::array();
    for (int index = 0; index < 4; ++index) {
        columns.push_back({{"x", matrix[index].x}, {"y", matrix[index].y}, {"z", matrix[index].z}, {"w", matrix[index].w}});
    }
    scene.at("colliders").push_back({{"name", name}, {"id", name}, {"type", "BoxCollider"}, {"bodyId", ""},
        {"localToWorld", columns}, {"worldScale", vector(glm::vec3(1))}, {"center", vector(glm::vec3(0))},
        {"size", vector(size)}, {"rotation", {{"x", rotation.x}, {"y", rotation.y}, {"z", rotation.z}, {"w", rotation.w}}},
        {"scale", false}});
}

void VerifyController(const std::filesystem::path& root, const Json& source)
{
    auto fixture = source;
    fixture["colliders"] = Json::array();
    fixture["jellies"] = Json::array();
    const glm::quat identity(1, 0, 0, 0);
    AddFixtureBox(fixture, "CCT-floor", {0, -0.5f, 0}, {50, 1, 20}, identity);
    AddFixtureBox(fixture, "CCT-step", {3.5f, 0.15f, 0}, {2, 0.3f, 10}, identity);
    AddFixtureBox(fixture, "CCT-ramp", {9.5f, 0.7f, 0}, {6, 0.5f, 10},
        glm::angleAxis(glm::radians(15.0f), glm::vec3(0, 0, 1)));
    AddFixtureBox(fixture, "CCT-pushable", {17, 0.8f, 0}, {1, 1, 1}, identity);
    auto& pushable = fixture.at("colliders").back();
    pushable["type"] = "SphereCollider";
    pushable["bodyId"] = "comparison-sphere";
    pushable["radius"] = 0.8;
    pushable["mass"] = 1;
    bool sphereHit = false;
    PhysicsWorld world(root, fixture, [&](std::string_view event, std::size_t) {
        sphereHit = sphereHit || event == "SpherePushed";
    });
    world.PlacePlayer({0, 2.5f, 0});
    for (int frame = 0; frame < 30; ++frame) {
        world.MovePlayer({0, -0.06f, 0}, 0.02f);
    }
    const float baseHeight = world.PlayerPosition().y;
    Require(baseHeight > 1.4f && baseHeight < 1.9f, "PhysX capsule did not settle on the comparison floor.");
    float peak = baseHeight;
    for (int frame = 0; frame < 100; ++frame) {
        const auto result = world.MovePlayer({0.1f, -0.04f, 0}, 0.02f);
        peak = std::max(peak, result.position.y);
    }
    Require(world.PlayerPosition().x > 9.3f && peak > baseHeight + 0.5f, "Capsule did not climb the comparison step and ramp.");
    world.PlacePlayer({14, baseHeight, 0});
    for (int frame = 0; frame < 45; ++frame) {
        world.MovePlayer({0.1f, -0.02f, 0}, 0.02f);
        world.Simulate(0.02f);
    }
    const auto displacement = world.BodyOffset("comparison-sphere");
    if (!sphereHit || displacement.x <= 0.4f) {
        const auto player = world.PlayerPosition();
        std::cerr << "Push fixture: contact=" << sphereHit << ", sphere dx=" << displacement.x
            << ", dy=" << displacement.y << ", player x=" << player.x << ", y=" << player.y << '\n';
        throw std::runtime_error("Controller push did not apply the sphere impulse.");
    }
    std::cout << "PhysX CCT floor, 0.30 m step, 15 degree ramp and sphere impulse verified\n";
}
}

std::string_view ColorName(ColorType type)
{
    constexpr std::array<std::string_view, 10> names{
        "RED", "GREEN", "BLUE", "CYAN", "MAGENTA", "YELLOW", "WHITE", "BLACK", "TEMP", "NONE"};
    return names.at(static_cast<std::size_t>(type));
}

Game::Game(const std::filesystem::path& root, const Json& scene, std::uint32_t seed, EventSink report)
    : root(root), scene(scene), report(std::move(report)), clock(scene.at("fixedSeconds"), scene.at("maximumSeconds")),
      session(ReadRules(scene), seed, this->report), world(std::make_unique<PhysicsWorld>(root, scene, this->report, seed)),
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
    // PhysX has one process-wide foundation. Release the old scene before constructing a new session.
    world.reset();
    world = std::make_unique<PhysicsWorld>(root, scene, report, seed);
    session.Restart(seed);
    clock = FrameClock(scene.at("fixedSeconds"), scene.at("maximumSeconds"));
    inputAxes = glm::vec2(0);
    paused = false;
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
    if (paused != value && session.GetState().outcome == Outcome::Playing) {
        paused = value;
        Emit(paused ? "Paused" : "Resumed");
    }
}

void Game::Advance(double seconds, const Input& input, bool suspendTimer)
{
    if (input.togglePause) {
        SetPaused(!paused);
    }
    const bool playing = !paused && session.GetState().outcome == Outcome::Playing;
    clock.Advance(seconds, playing ? 1.0 : 0.0, [&](const FrameEvent& frame) {
        const float delta = static_cast<float>(frame.deltaSeconds);
        switch (frame.phase) {
        case FramePhase::FixedUpdate:
            world->PreparePhysics(delta);
            break;
        case FramePhase::Physics:
            world->Simulate(delta);
            break;
        case FramePhase::PhysicsEvents:
            world->DispatchContacts(delta, motor.GetRotation(), session);
            break;
        case FramePhase::Update:
            if (playing) {
                world->AdvanceMap(delta);
                inputAxes = {StepAxis(inputAxes.x, input.axes.x, delta), StepAxis(inputAxes.y, input.axes.y, delta)};
                const auto before = motor.GetMode();
                motor.Update(delta, {inputAxes, input.jump}, cameraRotation, session.GetState().moveSpeed,
                    session.GetState().jumpForce, [&](glm::vec3 displacement) { return world->MovePlayer(displacement, delta); });
                if (before != motor.GetMode()) {
                    constexpr std::array<std::string_view, 3> events{"Idle", "Move", "Jump"};
                    Emit(events.at(static_cast<std::size_t>(motor.GetMode())));
                }
                session.Update(frame.deltaSeconds, input.commands, suspendTimer);
                world->SetPlayerScale(session.GetState().modelScale);
                world->SetScaleDepth(session.GetState().scaleDepth);
            }
            break;
        case FramePhase::LateUpdate:
            UpdateCamera(delta);
            break;
        case FramePhase::Ui:
            session.UpdateUnscaled(frame.deltaSeconds);
            break;
        case FramePhase::Input:
            break;
        }
    });
}

void VerifyGrownScale(const std::filesystem::path& root, const Json& scene, EventSink report)
{
    constexpr double step = 1.0 / 60;
    const auto scaleCenter = WorldVector(scene.at("scaleTrigger").at("boundsCenter"));
    Game game(root, scene, 14, std::move(report));
    const auto tick = [&](int frames) {
        for (int frame = 0; frame < frames; ++frame) {
            game.Advance(step, {});
        }
    };
    for (const int level : {4, 5}) {
        if (level != 4) {
            game.Restart(14);
        }
        game.GetSession().Restart(14, Goal{ColorType::Red, level});
        Input grow;
        grow.commands.directLevel = level;
        game.Advance(step, grow);
        tick(static_cast<int>(std::ceil(game.GetSession().GetRules().growthSeconds / step)) + 2);
        const auto& state = game.GetSession().GetState();
        Require(state.level == level && std::abs(state.modelScale - game.GetSession().GetRules().scales.at(level - 1)) < 0.001f,
            "Grown scale verification did not reach the requested physical player size.");
        game.PlacePlayer(scaleCenter + glm::vec3(0, 30, 0));
        tick(180);
        const auto position = game.GetPlayer().GetPosition();
        Require(glm::distance(glm::vec2(position.x, position.z), glm::vec2(scaleCenter.x, scaleCenter.z)) < 0.1f &&
            position.y > scaleCenter.y, "The grown player did not land over the scale.");
        Input match;
        match.commands.setTarget = true;
        game.Advance(step, match);
        tick(120);
        if (state.outcome != Outcome::Success || state.stars != 3) {
            throw std::runtime_error("Lv." + std::to_string(level) + " pressed O above the scale at y=" +
                std::to_string(position.y) + "; pressed depth was " + std::to_string(state.scaleDepth) +
                ", judged color was " + std::string(ColorName(game.GetSession().Classify(state.judgedColor))) + ".");
        }
    }
    std::cout << "Lv.4 and Lv.5 land on the physical scale, press it and clear with O.\n";
}

void VerifyPlay(const std::filesystem::path& root, const Json& scene, EventSink report)
{
    VerifyController(root, scene);
    std::vector<std::string> events;
    const auto sink = [&](std::string_view event, std::size_t value) {
        events.emplace_back(event);
        if (report) {
            report(event, value);
        }
    };
    constexpr double step = 1.0 / 60;
    Game game(root, scene, 14, sink);
    const auto tick = [&](int frames, const Input& input = {}) {
        for (int i = 0; i < frames; ++i) {
            game.Advance(step, input);
        }
    };
    tick(120);
    const auto start = game.GetPlayer().GetPosition();
    Require(start.y > -31 && start.y < -28.5f, "Player did not settle on the original spawn cookie.");
    tick(18, {{0, 1}});
    const auto walked = game.GetPlayer().GetPosition();
    Require(glm::distance(start, walked) > 2.0f && game.GetPlayer().GetMode() == MoveMode::Move,
        "Camera-relative movement did not move the original player.");
    game.Advance(step, {{0, 1}, {}, true});
    tick(16);
    Require(game.GetPlayer().GetMode() == MoveMode::Jump && game.GetPlayer().GetPosition().y > walked.y + 1,
        "Jump did not lift the original player.");
    tick(75);
    Require(game.GetPlayer().GetMode() == MoveMode::Idle, "The original player did not land.");
    std::cout << "Original spawn, movement, jump and landing verified\n";

    // Place immediately beside authored jellies to exercise CCT hits without relying on AI routes.
    const auto forward = glm::normalize(UnitySpace::CameraInput(game.GetCameraRotation(), {0, 1}));
    for (std::size_t index = 0; index < game.GetPhysics().GetJellies().size() && game.GetSession().GetState().score < 500; ++index) {
        const auto& jelly = game.GetPhysics().GetJellies()[index];
        if (jelly.IsConsumed() || jelly.position.y < -38 || jelly.position.y > 10) {
            continue;
        }
        const auto point = jelly.position;
        game.PlacePlayer(point - forward * 2.6f);
        tick(14, {{0, 1}});
        tick(48);
    }
    Require(game.GetSession().GetState().score == 500 && game.GetSession().GetState().level == 2,
        "Five CCT-triggered absorptions did not produce 500 points and Lv.2.");
    tick(100);
    Require(std::abs(game.GetSession().GetState().modelScale - game.GetSession().GetRules().scales.at(1)) < 0.001f,
        "The real-player growth queue did not reach the authored scale.");
    std::cout << "Five original jellies: contact, color, score and growth verified\n";

    game.Restart(15);
    game.Advance(step, {{}, {true}});
    tick(10);
    Require(game.GetSession().GetState().outcome == Outcome::Playing, "Outside the scale O must not show the result.");
    game.PlaceAtScale();
    tick(175);
    Require(game.GetSession().GetState().outcome == Outcome::Success && game.GetSession().GetState().stars == 3,
        "The physical scale did not sink and open the real success path.");
    std::cout << "Original scale trigger, pressed position and immediate three-star result verified\n";

    game.Restart(18);
    for (int frame = 0; frame < 481; ++frame) {
        game.Advance(0.25, {});
    }
    game.Advance(step, {{}, {true}});
    game.PlaceAtScale();
    tick(175);
    Require(game.GetSession().GetState().outcome == Outcome::Success && game.GetSession().GetState().stars == 2,
        "The physical scale outside the 120-second window did not give two stars.");
    std::cout << "Original scale after 120 seconds awards two stars\n";

    game.Restart(16);
    // Use ordinary elapsed frames all the way to 150 seconds, then use the unscaled failure animation.
    for (int i = 0; i < 600 && game.GetSession().GetState().outcome == Outcome::Playing; ++i) {
        game.Advance(0.25, {});
    }
    Require(game.GetSession().GetState().remaining == 0, "Timer did not reach zero in 150 elapsed seconds.");
    game.Advance(step, {});
    Require(game.GetSession().GetState().outcome == Outcome::Failing, "Zero did not start the failure animation.");
    tick(80);
    Require(game.GetSession().GetState().outcome == Outcome::Failing, "Result appeared before the animation callback.");
    tick(15);
    Require(game.GetSession().GetState().outcome == Outcome::Failure && game.GetSession().GetState().stars == 0,
        "Failure event did not show a zero-star result.");
    const auto callback = std::find(events.begin(), events.end(), "OnFailAnimationFinished");
    Require(callback != events.end() && std::next(callback) != events.end() && *std::next(callback) == "FailureResult",
        "Failure callback and result were recorded out of order.");
    game.Restart(17);
    Require(game.GetSession().GetState().score == 0 && game.GetSession().GetState().level == 1 &&
        game.GetSession().GetState().remaining == 150 && game.GetSession().GetState().scaleDepth == 0 &&
        std::none_of(game.GetPhysics().GetJellies().begin(), game.GetPhysics().GetJellies().end(),
            [](const Jelly& jelly) { return jelly.IsConsumed() || jelly.absorbing; }),
        "Restart did not reset timer, scale, score and trigger state.");
    std::cout << "150-second timeout, original fail event and full restart verified\n";
}
}
