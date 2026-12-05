#pragma once

#include "StageTenDraw.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>

namespace StageTen {
class TouchControls {
public:
    bool Press(std::uint64_t finger, glm::vec2 point)
    {
        if (moveFinger == finger || jumpFinger == finger) {
            return true;
        }
        if (Contains(point, moveCenter, moveRadius)) {
            if (!moveFinger) {
                moveFinger = finger;
                Move(finger, point);
            }
            return true;
        }
        if (Contains(point, jumpCenter, jumpRadius)) {
            if (!jumpFinger) {
                jumpFinger = finger;
                jumpPending = true;
            }
            return true;
        }
        return false;
    }

    void Move(std::uint64_t finger, glm::vec2 point)
    {
        if (moveFinger == finger) {
            constexpr float deadZone = 0.12f;
            const auto offset = (point - moveCenter) / moveRadius;
            const auto length = glm::length(offset);
            axes = length > deadZone ? offset / length *
                std::clamp((length - deadZone) / (1 - deadZone), 0.0f, 1.0f) : glm::vec2(0);
        }
    }

    void Release(std::uint64_t finger, bool cancelled = false)
    {
        if (moveFinger == finger) {
            moveFinger.reset();
            axes = {};
        }
        if (jumpFinger == finger) {
            jumpFinger.reset();
            if (cancelled) {
                jumpPending = false;
            }
        }
    }

    void Reset() { *this = TouchControls{}; }
    bool TakeJump() { return std::exchange(jumpPending, false); }
    bool JumpHeld() const { return jumpFinger.has_value(); }
    glm::vec2 Axes() const { return axes; }

private:
    static bool Contains(glm::vec2 point, glm::vec2 center, glm::vec2 radius)
    {
        const auto offset = (point - center) / radius;
        return glm::dot(offset, offset) <= 1;
    }

    std::optional<std::uint64_t> moveFinger, jumpFinger;
    glm::vec2 axes{};
    bool jumpPending = false;
};
}
