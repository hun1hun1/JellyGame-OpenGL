#include "FrameClock.h"
#include "UnitySpace.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void Require(bool value, const char* message)
{
    if (!value) {
        throw std::runtime_error(message);
    }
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
}

int main()
{
    try {
        CheckCoordinates();
        CheckClock();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
