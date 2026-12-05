#include "FrameClock.h"
#include "PlatformFrame.h"
#include "RuntimeSession.h"
#include "StageTenTouch.h"
#include "UnitySpace.h"
#include "UserFiles.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace {
void CheckTouchControls();
void Require(bool value, const char* message)
{
    if (!value) {
        throw std::runtime_error(message);
    }
}

void CheckTouchControls()
{
    StageTen::TouchControls controls;
    Require(!controls.Press(1, {0.5f, 0.5f}), "A tap in the world claimed a virtual control.");
    Require(controls.Press(10, StageTen::moveCenter) && controls.Press(20, StageTen::jumpCenter),
        "Movement and jump did not independently claim both fingers.");
    controls.Move(10, StageTen::moveCenter + StageTen::moveRadius);
    const auto axes = controls.Axes();
    Require(axes.x > 0.7f && axes.y > 0.7f && glm::length(axes) <= 1.0001f,
        "The diagonal stick should produce a bounded forward/right axis.");
    controls.Release(20);
    Require(controls.TakeJump() && !controls.TakeJump() && !controls.JumpHeld() && controls.Axes() == axes,
        "A jump that starts and ends between frames must survive without releasing movement.");
    controls.Release(10);
    Require(controls.Axes() == glm::vec2(0), "Releasing the stick must clear the axis.");
    Require(controls.Press(30, StageTen::jumpCenter), "Jump button could not be pressed after release.");
    controls.Reset();
    Require(!controls.TakeJump() && !controls.JumpHeld() && controls.Axes() == glm::vec2(0),
        "Focus reset must clear queued and held controls.");
}

void CheckCoordinates()
{
    const glm::vec3 a(0.5f, 0.0f, 0.0f), b(2.0f, 1.0f, -1.0f), c(1.0f, 0.0f, 2.0f);
    const glm::vec3 normal = glm::cross(b - a, c - a);
    std::vector<unsigned int> indices{0, 1, 2};
    UnitySpace::ConvertTriangles(indices);
    const glm::vec3 vertices[]{UnitySpace::ConvertVector(a), UnitySpace::ConvertVector(b),
        UnitySpace::ConvertVector(c)};
    Require(glm::length(glm::cross(vertices[indices[1]] - vertices[0],
        vertices[indices[2]] - vertices[0]) - UnitySpace::ConvertVector(normal)) < 0.0001f,
        "Reflected asymmetric triangle faces the wrong way.");
    const glm::vec4 tangent = UnitySpace::ConvertTangent({1, 2, 3, -1});
    Require(tangent == glm::vec4(1, 2, -3, 1), "Tangent parity was lost.");

    const glm::quat parentRotation = glm::angleAxis(0.9f, glm::normalize(glm::vec3(1, 3, 2)));
    const glm::quat childRotation = glm::angleAxis(0.7f, glm::normalize(glm::vec3(-1, 1, 2)));
    const glm::vec3 parentPosition(3, -2, 8), childPosition(-2, 3, 2), childScale(-1, 2, 1.5f);
    const glm::mat4 parent = UnitySpace::MakeTransform(parentPosition, parentRotation, {1, 1, 1});
    const glm::mat4 child = UnitySpace::MakeTransform(childPosition, childRotation, childScale);
    const glm::mat4 converted = UnitySpace::MakeTransform(UnitySpace::ConvertVector(parentPosition),
        UnitySpace::ConvertRotation(parentRotation), {1, 1, 1}) *
        UnitySpace::MakeTransform(UnitySpace::ConvertVector(childPosition),
            UnitySpace::ConvertRotation(childRotation), childScale);
    Require(glm::length(glm::vec3(converted * glm::vec4(UnitySpace::ConvertVector(c), 1)) -
        UnitySpace::ConvertVector(glm::vec3(parent * child * glm::vec4(c, 1)))) < 0.0001f,
        "Reflected hierarchy does not preserve rotated negative-scale child position.");
    Require(UnitySpace::ReversesWinding(converted), "Negative scale does not flip front-face parity.");
    const glm::vec3 forward = UnitySpace::CameraInput(parentRotation, {0, 1});
    const glm::vec3 unityForward = parentRotation * glm::vec3(0, 0, 1);
    Require(glm::length(forward - glm::normalize(UnitySpace::ConvertVector(
        {unityForward.x, 0, unityForward.z}))) < 0.0001f, "Camera-relative forward was flipped.");
    const glm::vec3 right = UnitySpace::CameraInput(parentRotation, {1, 0});
    const glm::vec3 unityRight = parentRotation * glm::vec3(1, 0, 0);
    Require(glm::length(right - glm::normalize(UnitySpace::ConvertVector(
        {unityRight.x, 0, unityRight.z}))) < 0.0001f, "Rolled camera right axis differs from Unity.");
}

void CheckClock()
{
    FrameClock clock(0.02, 0.33333334);
    std::vector<FramePhase> phases;
    auto record = [&](const FrameEvent& event) { phases.push_back(event.phase); };
    clock.Advance(0.047, 1.0, record);
    Require(phases == std::vector<FramePhase>{FramePhase::Input,
        FramePhase::FixedUpdate, FramePhase::Physics, FramePhase::PhysicsEvents,
        FramePhase::FixedUpdate, FramePhase::Physics, FramePhase::PhysicsEvents,
        FramePhase::Update, FramePhase::LateUpdate, FramePhase::Ui},
        "The fixed, physics and frame event order differs.");
    phases.clear();
    clock.Advance(0.7, 0.0, [&](const FrameEvent& event) {
        record(event);
        Require(event.deltaSeconds == (event.phase == FramePhase::Ui || event.phase == FramePhase::Input
            ? 0.7 : 0.0), "Paused time advanced in the wrong clock.");
    });
    Require(phases == std::vector<FramePhase>{FramePhase::Input, FramePhase::Update,
        FramePhase::LateUpdate, FramePhase::Ui}, "Physics did not pause.");

    int physicsSteps = 0;
    clock.Advance(0.013, 1.0, [&](const FrameEvent& event) {
        physicsSteps += event.phase == FramePhase::Physics ? 1 : 0;
    });
    Require(physicsSteps == 1, "The fixed clock lost its pending remainder during pause.");
    physicsSteps = 0;
    clock.Advance(2.0, 1.0, [&](const FrameEvent& event) {
        physicsSteps += event.phase == FramePhase::Physics ? 1 : 0;
        if (event.phase == FramePhase::Update) {
            Require(std::abs(event.deltaSeconds - 0.33333334) < 0.0000001, "Missing simulation delta cap.");
        }
        if (event.phase == FramePhase::Ui) {
            Require(event.deltaSeconds == 2.0, "UI delta was capped.");
        }
    });
    Require(physicsSteps == 16, "The catch-up step count is wrong.");
}

void CheckPlatformFrame()
{
    PlatformFrame clock;
    clock.Reset(10.0);
    Require(std::abs(clock.Sample(10.025) - 0.025) < 1e-9, "Normal frame time was lost.");
    clock.Reset(90.0);
    Require(std::abs(clock.Sample(90.016) - 0.016) < 1e-9, "Background time leaked into the next frame.");
    const auto canvas = CanvasViewport::Fit({{100, 0}, {1800, 1000}});
    const auto center = canvas.ToCanvas({1000, 500});
    Require(glm::length(center - glm::vec2(0.5f)) < 0.0001f, "Safe-area letterboxing shifted the UI hit point.");
    Require(glm::length(canvas.ToSurface(center) - glm::vec2(1000, 500)) < 0.0001f,
        "Drawing and hit testing use different transforms.");
}

void CheckSharedSession()
{
    StageTwo::Rules rules;
    rules.scales = {2, 3, 4, 5, 6};
    StageTwo::RuntimeSession runtime(rules, 0.02, 0.33, 47);
    int steps = 0;
    const auto advance = [&](const FrameEvent& frame, bool) { steps += frame.phase == FramePhase::Physics; };
    const auto initial = runtime.RulesSession().GetState().remaining;
    runtime.Advance(0.04, {}, true, advance);
    Require(steps == 2 && runtime.RulesSession().GetState().remaining == initial,
        "Help must suspend the countdown while the world advances.");
    runtime.SetPaused(true);
    runtime.Advance(0.5, {}, false, advance);
    Require(steps == 2 && runtime.RulesSession().GetState().remaining == initial,
        "Settings pause must keep the world and countdown stopped.");
    runtime.SetPaused(false);
    runtime.Advance(0.04, {}, false, advance);
    Require(steps == 4 && runtime.RulesSession().GetState().remaining < initial,
        "The world and countdown did not resume.");
    runtime.Restart(48);
    Require(runtime.RulesSession().GetState().remaining == initial && !runtime.IsPaused(),
        "Restart did not recreate session time and pause state.");
}

void CheckContentAndUserFiles()
{
    const StageAsset::ContentSource content([](const auto& path) -> std::unique_ptr<std::istream> {
        return path == "play.json" ? std::make_unique<std::istringstream>("{\"fixedSeconds\":0.02}") : nullptr;
    });
    Require(content.ReadJson("play.json").at("fixedSeconds") == 0.02, "Bundled JSON was not read through the shared parser.");
    bool mentionedAsset = false;
    try {
        (void)content.LoadGeometry("models/absent.jgm", "mesh-7");
    } catch (const std::exception& error) {
        const std::string_view message(error.what());
        mentionedAsset = message.find("models") != std::string_view::npos && message.find("mesh-7") != std::string_view::npos;
    }
    Require(mentionedAsset, "Missing geometry must report the path and asset ID.");

    const auto directory = std::filesystem::temp_directory_path() /
        ("jellygame-runtime-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const UserFiles files(directory);
    Require(files.ReadVolumes() == Volumes{0.5f, 0.5f}, "First-run volume defaults changed.");
    Require(files.WriteVolumes({0.1f, 0.8f}) && files.WriteVolumes({0.2f, 0.7f}), "User volume settings could not be saved twice.");
    Require(UserFiles(directory).ReadVolumes() == Volumes{0.2f, 0.7f}, "Volume changes did not survive a restart.");
    std::filesystem::remove(directory / "volume.v1");
    std::filesystem::remove(directory);
}
}

int main()
{
    try {
        CheckTouchControls();
        CheckCoordinates();
        CheckClock();
        CheckPlatformFrame();
        CheckSharedSession();
        CheckContentAndUserFiles();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
