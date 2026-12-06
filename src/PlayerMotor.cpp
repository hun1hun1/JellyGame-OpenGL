#include "PlayerMotor.h"

#include "UnitySpace.h"

#include <algorithm>

namespace StageTwo {
PlayerMotor::PlayerMotor(glm::vec3 position, glm::quat rotation, float gravity, float terminal, float rotateSpeed)
    : position(position), rotation(rotation), gravity(gravity), terminal(terminal), rotateSpeed(rotateSpeed)
{
}

void PlayerMotor::Update(float seconds, MotionInput input, const glm::quat& unityCameraRotation,
    float speed, float jumpForce, const std::function<MoveResult(glm::vec3)>& move)
{
    if (seconds <= 0) {
        return;
    }
    const bool moving = glm::dot(input.axes, input.axes) > 0.001f;
    if (mode == MoveMode::Move) {
        if (input.jump && grounded) {
            mode = MoveMode::Jump;
            verticalSpeed = jumpForce;
            return;
        }
        if (!moving) {
            mode = MoveMode::Idle;
            verticalSpeed = 0;
            return;
        }
    }
    if (grounded && verticalSpeed < 0) {
        verticalSpeed = -2;
    }
    verticalSpeed = std::max(terminal, verticalSpeed + gravity * seconds);
    auto direction = mode == MoveMode::Idle ? glm::vec3(0) : UnitySpace::CameraInput(unityCameraRotation, input.axes);
    if (glm::dot(direction, direction) > 1e-10f) {
        direction = glm::normalize(direction);
        const auto target = glm::quatLookAtRH(direction, glm::vec3(0, 1, 0));
        rotation = glm::slerp(rotation, target, std::min(1.0f, rotateSpeed * seconds));
    }
    const auto result = move((direction * speed + glm::vec3(0, verticalSpeed, 0)) * seconds);
    position = result.position;
    const bool wasGrounded = grounded;
    grounded = result.grounded;
    if (mode == MoveMode::Jump && verticalSpeed < 0 && grounded) {
        mode = MoveMode::Idle;
        verticalSpeed = 0;
    } else if (mode == MoveMode::Idle) {
        if (input.jump && wasGrounded) {
            mode = MoveMode::Jump;
            verticalSpeed = jumpForce;
        } else if (moving) {
            mode = MoveMode::Move;
        }
    }
}
}
